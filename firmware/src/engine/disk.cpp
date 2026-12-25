#include "engine/disk.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace magpie::files {

namespace {
uint32_t u32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24); }
uint16_t u16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
}  // namespace

bool probe_wav(const std::string& path, WavInfo* info, std::string* error) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) { if (error) *error = "can't open " + path; return false; }
  uint8_t h[12];
  bool ok = std::fread(h, 1, 12, f) == 12 && !std::memcmp(h, "RIFF", 4) && !std::memcmp(h + 8, "WAVE", 4);
  WavInfo w;
  int64_t data_len = 0;
  while (ok) {  // walk the chunks by seeking, so big metadata chunks cost nothing
    uint8_t c[8];
    if (std::fread(c, 1, 8, f) != 8) break;
    const uint32_t len = u32(c + 4);
    const long here = std::ftell(f);
    if (!std::memcmp(c, "fmt ", 4) && len >= 16) {
      uint8_t fm[40] = {};
      if (std::fread(fm, 1, std::min<size_t>(len, sizeof fm), f) < 16) { ok = false; break; }
      w.format = u16(fm); w.channels = u16(fm + 2); w.rate = static_cast<int>(u32(fm + 4)); w.bits = u16(fm + 14);
      if (w.format == 0xFFFE && len >= 26) w.format = u16(fm + 24);
    } else if (!std::memcmp(c, "data", 4)) {
      w.data_offset = here;
      data_len = len;
      break;
    }
    if (std::fseek(f, here + static_cast<long>(len + (len & 1)), SEEK_SET) != 0) break;
  }
  std::fseek(f, 0, SEEK_END);
  const long size = std::ftell(f);
  std::fclose(f);
  if (!ok || !w.channels || !w.rate || !w.data_offset) { if (error) *error = "not a WAV file with audio"; return false; }
  if (!((w.format == 1 && (w.bits == 16 || w.bits == 24 || w.bits == 32)) || (w.format == 3 && w.bits == 32))) { if (error) *error = "unsupported WAV format"; return false; }
  data_len = std::min<int64_t>(data_len, size - w.data_offset);  // a truncated file plays what's there
  w.src_frames = data_len / (w.bits / 8 * w.channels);
  *info = w;
  return true;
}

std::shared_ptr<DiskStream> DiskStream::open(const std::string& path, std::string* error) {
  std::shared_ptr<DiskStream> d(new DiskStream());
  if (!probe_wav(path, &d->info_, error)) return nullptr;
  d->f_ = std::fopen(path.c_str(), "rb");
  if (!d->f_) { if (error) *error = "can't open " + path; return nullptr; }
  d->path_ = path;
  d->frames_ = d->info_.frames_44k();
  d->end_ = d->frames_;
  d->ring_.assign(kRing * 2, 0.0f);
  // the overview: peaks from 64 short reads spread over the file (fast, even for an hour)
  std::vector<float> buf;
  for (int i = 0; i < 64; ++i) {
    const int64_t at = d->info_.src_frames * i / 64;
    const size_t got = d->decode(at, 2048, buf);
    float peak = 0;
    for (size_t k = 0; k < got * 2; ++k) peak = std::max(peak, std::fabs(buf[k]));
    d->overview_[static_cast<size_t>(i)] = std::min(1.0f, peak);
  }
  d->thread_ = std::thread([p = d.get()] { p->run(); });
  return d;
}

DiskStream::~DiskStream() {
  stop_ = true;
  if (thread_.joinable()) thread_.join();
  if (f_) std::fclose(f_);
}

size_t DiskStream::decode(int64_t src_frame, size_t count, std::vector<float>& out) {
  const int ch = info_.channels, bps = info_.bits / 8;
  count = static_cast<size_t>(std::clamp<int64_t>(info_.src_frames - src_frame, 0, static_cast<int64_t>(count)));
  out.resize(count * 2);
  if (count == 0) return 0;
  std::vector<uint8_t> raw(count * static_cast<size_t>(ch * bps));
  std::fseek(f_, static_cast<long>(info_.data_offset + src_frame * ch * bps), SEEK_SET);
  count = std::fread(raw.data(), static_cast<size_t>(ch * bps), count, f_);
  auto at = [&](size_t i, int c) -> float {
    const uint8_t* q = raw.data() + (i * static_cast<size_t>(ch) + static_cast<size_t>(c)) * static_cast<size_t>(bps);
    if (info_.format == 3) { float x; std::memcpy(&x, q, 4); return std::isfinite(x) ? x : 0.0f; }
    if (bps == 2) return static_cast<int16_t>(u16(q)) / 32768.0f;
    if (bps == 3) return static_cast<float>(static_cast<int32_t>((q[0] << 8) | (q[1] << 16) | (static_cast<uint32_t>(q[2]) << 24)) >> 8) / 8388608.0f;
    return static_cast<float>(static_cast<int32_t>(u32(q))) / 2147483648.0f;
  };
  for (size_t i = 0; i < count; ++i) {
    out[i * 2] = at(i, 0);
    out[i * 2 + 1] = ch > 1 ? at(i, 1) : out[i * 2];
  }
  return count;
}

// The reader: decode chunks at the file's rate, convert to 44.1 kHz, and keep
// the ring topped up. It wraps at the region's end itself; a new start (from the
// audio thread) makes it jump and mark what's already buffered as stale.
void DiskStream::run() {
  const double step = static_cast<double>(info_.rate) / 44100.0;  // source frames per output frame
  std::vector<float> src;
  uint32_t gen = jump_gen_.load();
  double pos = static_cast<double>(start_.load()) * step;  // in source frames
  while (!stop_) {
    if (jump_gen_.load() != gen) {
      gen = jump_gen_.load();
      pos = static_cast<double>(start_.load()) * step;
      discard_to_ = write_.load();  // everything before this was read for the old position
      jumped_ = gen;
    }
    // how far ahead of the audio thread the ring already is; leave room for a whole chunk
    const uint64_t ahead = write_.load() - std::min(write_.load(), std::max(discard_to_.load(), read_.load()));
    if (ahead > kRing - 8192) { std::this_thread::sleep_for(std::chrono::milliseconds(5)); continue; }
    const auto first = static_cast<int64_t>(pos);
    const size_t want = 4096;
    const size_t got = decode(first, want + 2, src);
    if (got < 2) {  // past the end of the file: wrap to the region's start
      pos = static_cast<double>(start_.load()) * step;
      continue;
    }
    const double end_src = static_cast<double>(std::max<int64_t>(end_.load(), start_.load() + 64)) * step;
    uint64_t w = write_.load();
    double frac = pos - static_cast<double>(first);
    size_t made = 0;
    while (frac + 1.0 < static_cast<double>(got) && made < want && pos < end_src) {
      const auto i = static_cast<size_t>(frac);
      const float t = static_cast<float>(frac - static_cast<double>(i));
      const size_t slot = static_cast<size_t>(w % kRing) * 2;
      ring_[slot] = src[i * 2] + (src[i * 2 + 2] - src[i * 2]) * t;
      ring_[slot + 1] = src[i * 2 + 1] + (src[i * 2 + 3] - src[i * 2 + 1]) * t;
      ++w; ++made;
      frac += step; pos += step;
    }
    write_.store(w);
    if (pos >= end_src) pos = static_cast<double>(start_.load()) * step;  // the loop: seamless, the next chunk starts the region again
  }
}

size_t DiskStream::pull(float* l, float* r, size_t n) {
  for (int k = 0; patient_ && k < 2000; ++k) {  // two seconds at most: a card that's gone shouldn't hang it
    if (jumped_.load() == jump_gen_.load() && write_.load() >= std::max(read_.load(), discard_to_.load()) + n) break;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  uint64_t rd = std::max(read_.load(std::memory_order_relaxed), discard_to_.load());
  const uint64_t avail = write_.load() - std::min(write_.load(), rd);
  const size_t got = static_cast<size_t>(std::min<uint64_t>(avail, n));
  for (size_t i = 0; i < got; ++i) {
    const size_t slot = static_cast<size_t>((rd + i) % kRing) * 2;
    l[i] = ring_[slot]; r[i] = ring_[slot + 1];
  }
  read_.store(rd + got);
  if (got < n) underruns_.fetch_add(1);
  return got;
}

void DiskStream::set_region(int64_t start, int64_t end) {
  start = std::clamp<int64_t>(start, 0, std::max<int64_t>(0, frames_ - 64));
  end = std::clamp<int64_t>(end, start + 64, frames_);
  end_.store(end);
  if (last_start_ < 0 || std::llabs(start - last_start_) > 64) {  // a real move of START: jump there
    start_.store(start);
    last_start_ = start;
    jump_gen_.fetch_add(1);
  }
}

/* ---------------------------------------------------------------- recording */

namespace {
void le(uint8_t* p, uint32_t v, int n) { for (int i = 0; i < n; ++i) p[i] = static_cast<uint8_t>(v >> (8 * i)); }
void header(uint8_t* h, uint32_t data_bytes, bool floats) {  // stereo at 44.1 kHz: 24-bit PCM, or 32-bit float
  const uint32_t frame = floats ? 8 : 6;
  std::memcpy(h, "RIFF", 4); le(h + 4, 36 + data_bytes, 4); std::memcpy(h + 8, "WAVEfmt ", 8);
  le(h + 16, 16, 4); le(h + 20, floats ? 3 : 1, 2); le(h + 22, 2, 2); le(h + 24, 44100, 4); le(h + 28, 44100 * frame, 4); le(h + 32, frame, 2); le(h + 34, frame * 4, 2);
  std::memcpy(h + 36, "data", 4); le(h + 40, data_bytes, 4);
}
constexpr uint64_t kWavMax = 0xFFFFFFFFull - 64;  // a WAV can't describe more than 4 GB
}  // namespace

std::shared_ptr<DiskRecorder> DiskRecorder::open(const std::string& path, std::string* error, bool floats) {
  std::shared_ptr<DiskRecorder> d(new DiskRecorder());
  d->floats_ = floats;
  d->f_ = std::fopen(path.c_str(), "wb");
  if (!d->f_) { if (error) *error = "can't write " + path; return nullptr; }
  uint8_t h[44];
  header(h, 0, floats);
  if (std::fwrite(h, 1, 44, d->f_) != 44) { std::fclose(d->f_); if (error) *error = "the card refused the file"; return nullptr; }
  d->path_ = path;
  d->ring_.assign(kRing * 2, 0.0f);
  d->thread_ = std::thread([p = d.get()] { p->run(); });
  return d;
}

DiskRecorder::~DiskRecorder() {
  stop_ = true;
  if (thread_.joinable()) thread_.join();
  if (f_) std::fclose(f_);
}

void DiskRecorder::push(const float* l, const float* r, size_t n) {
  const uint64_t w = write_.load(std::memory_order_relaxed);
  const uint64_t room = kRing - (w - read_.load());
  const size_t take = static_cast<size_t>(std::min<uint64_t>(room, n));
  for (size_t i = 0; i < take; ++i) {
    const size_t slot = static_cast<size_t>((w + i) % kRing) * 2;
    ring_[slot] = l ? l[i] : 0.0f; ring_[slot + 1] = r ? r[i] : 0.0f;
  }
  write_.store(w + take);
  pushed_.fetch_add(take);
  if (take < n) dropped_.fetch_add(n - take);
}

void DiskRecorder::drain() {
  std::vector<uint8_t> out;
  uint64_t rd = read_.load();
  const uint64_t w = write_.load();
  out.reserve(static_cast<size_t>(w - rd) * 8);
  for (; rd < w; ++rd) {
    const size_t slot = static_cast<size_t>(rd % kRing) * 2;
    for (int c = 0; c < 2; ++c) {
      if (floats_) {
        uint8_t b[4];
        std::memcpy(b, &ring_[slot + static_cast<size_t>(c)], 4);
        out.insert(out.end(), b, b + 4);
        continue;
      }
      const float x = std::clamp(ring_[slot + static_cast<size_t>(c)], -1.0f, 1.0f);
      const auto v = static_cast<int32_t>(std::lround(static_cast<double>(x) * 8388607.0));
      out.push_back(static_cast<uint8_t>(v)); out.push_back(static_cast<uint8_t>(v >> 8)); out.push_back(static_cast<uint8_t>(v >> 16));
    }
  }
  read_.store(rd);
  if (out.empty() || failed_) return;
  if (bytes_ + out.size() > kWavMax) { failed_ = true; return; }  // the 4 GB WAV limit: the take ends there
  if (std::fwrite(out.data(), 1, out.size(), f_) != out.size()) { failed_ = true; return; }
  bytes_ += out.size();
}

void DiskRecorder::run() {
  while (!stop_) {
    if (write_.load() - read_.load() < 4096) { std::this_thread::sleep_for(std::chrono::milliseconds(20)); continue; }
    drain();
  }
}

bool DiskRecorder::finish(std::string* error) {
  if (!f_) return false;  // finished already
  stop_ = true;
  if (thread_.joinable()) thread_.join();
  drain();  // what's left in the ring
  uint8_t h[44];
  header(h, static_cast<uint32_t>(bytes_), floats_);
  bool ok = std::fseek(f_, 0, SEEK_SET) == 0 && std::fwrite(h, 1, 44, f_) == 44;
  ok = std::fclose(f_) == 0 && ok;
  f_ = nullptr;
  if (!ok && error) *error = "couldn't finish " + path_;
  return ok && bytes_ > 0;
}

}  // namespace magpie::files
