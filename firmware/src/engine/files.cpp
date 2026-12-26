#include "dsp/scales.hpp"
#include "engine/files.hpp"
#include "dsp/slicers.hpp"
#include "modules/module.hpp"

#include "engine/disk.hpp"
#include "dsp/sources.hpp"

#include <filesystem>
#include <memory>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <map>
#include <set>
#include <sstream>

namespace magpie::files {

namespace {
uint32_t u32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24); }
uint16_t u16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
void put32(std::vector<uint8_t>& v, uint32_t x) { for (int i = 0; i < 4; ++i) v.push_back(static_cast<uint8_t>(x >> (8 * i))); }
void put16(std::vector<uint8_t>& v, uint16_t x) { v.push_back(static_cast<uint8_t>(x)); v.push_back(static_cast<uint8_t>(x >> 8)); }
bool mkdirs(const std::string& path) {
  std::string cur;
  for (size_t i = 0; i < path.size(); ++i) {
    cur += path[i];
    if (path[i] == '/' && cur.size() > 1) ::mkdir(cur.c_str(), 0755);
  }
  ::mkdir(path.c_str(), 0755);
  struct stat st {};
  return ::stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
}  // namespace

// Whole files in and out with C stdio, which every libc has (the browser build's C++
// library has no file streams).
static bool read_all(const std::string& path, std::vector<uint8_t>& out) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  uint8_t chunk[65536];
  size_t n;
  while ((n = std::fread(chunk, 1, sizeof chunk, f)) > 0) out.insert(out.end(), chunk, chunk + n);
  std::fclose(f);
  return true;
}
static bool write_all(const std::string& path, const void* data, size_t len, bool now = false) {
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  bool ok = std::fwrite(data, 1, len, f) == len;
#ifndef __wasi__
  if (now) ok = std::fflush(f) == 0 && ::fsync(::fileno(f)) == 0 && ok;  // on the card, not on its way there
#else
  (void)now;
#endif
  return std::fclose(f) == 0 && ok;
}

static dsp::SamplePtr parse_wav(const std::vector<uint8_t>& d, std::string* error, double max_seconds, bool as_it_is);
dsp::SamplePtr load_wav(const std::string& path, std::string* error, double max_seconds) {
  std::vector<uint8_t> d;
  if (!read_all(path, d)) { if (error) *error = "can't open " + path; return nullptr; }
  auto s = parse_wav(d, error, max_seconds, false);
  if (s) std::const_pointer_cast<dsp::Sample>(s)->path = path;
  return s;
}
// as_it_is: every sample as written, whatever rate it says it is (a wavetable has no rate).
static dsp::SamplePtr parse_wav(const std::vector<uint8_t>& d, std::string* error, double max_seconds, bool as_it_is) {
  if (d.size() < 44 || std::memcmp(d.data(), "RIFF", 4) || std::memcmp(d.data() + 8, "WAVE", 4)) { if (error) *error = "not a WAV file"; return nullptr; }
  uint16_t fmt = 0, ch = 0, bits = 0;
  uint32_t rate = 0;
  const uint8_t* data = nullptr;
  size_t data_len = 0;
  for (size_t p = 12; p + 8 <= d.size();) {
    uint32_t len = u32(&d[p + 4]);
    if (p + 8 + len > d.size()) len = static_cast<uint32_t>(d.size() - p - 8);
    if (!std::memcmp(&d[p], "fmt ", 4) && len >= 16) {
      fmt = u16(&d[p + 8]); ch = u16(&d[p + 10]); rate = u32(&d[p + 12]); bits = u16(&d[p + 22]);
      if (fmt == 0xFFFE && len >= 26) fmt = u16(&d[p + 32]);  // WAVE_FORMAT_EXTENSIBLE: the sub-format
    } else if (!std::memcmp(&d[p], "data", 4)) { data = &d[p + 8]; data_len = len; }
    p += 8 + len + (len & 1);
  }
  if (!data || !ch || !rate) { if (error) *error = "WAV has no audio"; return nullptr; }
  if (!((fmt == 1 && (bits == 16 || bits == 24 || bits == 32)) || (fmt == 3 && bits == 32))) { if (error) *error = "unsupported WAV format"; return nullptr; }
  const size_t bps = bits / 8;
  size_t frames = data_len / (bps * ch);  // the memory budget decides what fits; LOOPER asks for its 30 s
  if (max_seconds > 0) frames = std::min(frames, static_cast<size_t>(max_seconds * rate));
  auto sample_at = [&](size_t i, size_t c) -> float {
    const uint8_t* q = data + (i * ch + c) * bps;
    if (fmt == 3) { float x; std::memcpy(&x, q, 4); return std::isfinite(x) ? x : 0.0f; }
    if (bits == 16) return static_cast<int16_t>(u16(q)) / 32768.0f;
    if (bits == 24) return static_cast<float>(static_cast<int32_t>((q[0] << 8) | (q[1] << 16) | (static_cast<uint32_t>(q[2]) << 24)) >> 8) / 8388608.0f;
    return static_cast<float>(static_cast<int32_t>(u32(q))) / 2147483648.0f;
  };
  auto s = std::make_shared<dsp::Sample>();
  if (as_it_is) rate = static_cast<uint32_t>(dsp::kSr);
  const double step = static_cast<double>(rate) / static_cast<double>(dsp::kSr);  // linear-interpolated rate conversion
  const auto out_frames = static_cast<size_t>(static_cast<double>(frames) / step);
  s->l.resize(out_frames); s->r.resize(out_frames);
  for (size_t i = 0; i < out_frames; ++i) {
    double src = static_cast<double>(i) * step;
    auto a = static_cast<size_t>(src);
    size_t b = std::min(a + 1, frames - 1);
    float t = static_cast<float>(src - static_cast<double>(a));
    s->l[i] = dsp::lerp(sample_at(a, 0), sample_at(b, 0), t);
    s->r[i] = ch > 1 ? dsp::lerp(sample_at(a, 1), sample_at(b, 1), t) : s->l[i];
  }
  return s;
}

size_t memory_in_use(const engine::Engine& e) {
  size_t bytes = 0;
  std::set<const dsp::Sample*> seen;
  auto tape = [&](const dsp::SamplePtr& p) { if (p && seen.insert(p.get()).second) bytes += p->frames() * 8; };
  auto device = [&](const dsp::Device& d) { if (auto s = d.held()) tape(s); else bytes += d.memory_bytes(); if (const auto b = d.bundle()) for (const auto& x : *b) tape(x); };
  for (int t = 0; t < engine::kTracks; ++t) {
    for (const auto& d : e.track(t).lane) device(*d);
    for (const auto& s : e.track(t).spare) device(*s.d);
    tape(e.track(t).tape.audio); tape(e.track(t).tape.was); for (const auto& u : e.track(t).under) { tape(u.top); tape(u.audio); }
  }
  for (int i = 0; i < engine::kScenes; ++i) if (e.scene_stored(i)) {
    for (const auto& tp : e.scene(i).tape) tape(tp.audio);
    for (const auto& lane : e.scene(i).devices) for (const auto& d : lane) { tape(d.sample); if (d.bundle) for (const auto& x : *d.bundle) tape(x); }
  }
  return bytes;
}

Loaded prepare_sample(const std::string& path, bool stream_engine, size_t free_bytes, double max_seconds) {
  Loaded out;
  WavInfo info;
  if (!probe_wav(path, &info, &out.error)) return out;
  if (stream_engine && info.seconds() > kCardSeconds) {  // long, on STREAM: play it from the card
    out.disk = DiskStream::open(path, &out.error);
    return out;
  }
  // in memory: the converted audio, plus the file itself while it's being read
  out.trimmed = max_seconds > 0 && info.seconds() > max_seconds;
  const double secs = out.trimmed ? max_seconds : info.seconds();
  const size_t need = static_cast<size_t>(secs * dsp::kSr) * 8;
  if (need > free_bytes) {
    out.error = "NEEDS " + std::to_string(need >> 20) + " MB, " + std::to_string(free_bytes >> 20) + " MB FREE" + (stream_engine ? "" : " · LONG FILES PLAY ON STREAM");
    return out;
  }
  out.sample = load_wav(path, &out.error, out.trimmed ? max_seconds : 0);
  return out;
}

std::string free_name(const std::string& dir, const std::string& prefix, const std::string& suffix) {
  for (int n = 1;; ++n) {
    const std::string name = prefix + std::to_string(n) + suffix;
    struct stat sb {};
    if (n > 99999 || ::stat((dir + "/" + name).c_str(), &sb) != 0) return name;
  }
}

bool save_wav(const std::string& path, const std::vector<float>& l, const std::vector<float>& r, std::string* error) {
  if (const auto slash = path.rfind('/'); slash != std::string::npos && slash > 0) mkdirs(path.substr(0, slash));  // a card without the folder yet
  std::vector<uint8_t> v;
  const auto frames = static_cast<uint32_t>(l.size());
  v.insert(v.end(), {'R', 'I', 'F', 'F'}); put32(v, 36 + frames * 4);
  v.insert(v.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '}); put32(v, 16);
  put16(v, 1); put16(v, 2); put32(v, 44100); put32(v, 44100 * 4); put16(v, 4); put16(v, 16);
  v.insert(v.end(), {'d', 'a', 't', 'a'}); put32(v, frames * 4);
  for (size_t i = 0; i < l.size(); ++i) {
    for (float x : {l[i], i < r.size() ? r[i] : l[i]}) put16(v, static_cast<uint16_t>(static_cast<int16_t>(std::lround(dsp::clampf(x, -1, 1) * 32767.0f))));
  }
  if (!write_all(path, v.data(), v.size())) { if (error) *error = "can't write " + path; return false; }
  return true;
}

std::vector<std::string> list_dir(const std::string& dir, const std::string& ext) {
  std::vector<std::string> folders, files_out;
  DIR* d = ::opendir(dir.c_str());
  if (!d) return {};
  while (dirent* e = ::readdir(d)) {
    std::string n = e->d_name;
    if (n.empty() || n[0] == '.') continue;
    struct stat st {};
    if (::stat((dir + "/" + n).c_str(), &st) != 0) continue;
    if (S_ISDIR(st.st_mode)) folders.push_back(n + "/");
    else if (n.size() > ext.size()) {
      std::string tail = n.substr(n.size() - ext.size());
      std::transform(tail.begin(), tail.end(), tail.begin(), ::tolower);
      if (tail == ext) files_out.push_back(n);
    }
  }
  ::closedir(d);
  std::sort(folders.begin(), folders.end());
  std::sort(files_out.begin(), files_out.end());
  folders.insert(folders.end(), files_out.begin(), files_out.end());
  return folders;
}

std::string sd_root() {
  if (const char* r = std::getenv("MAGPIE_ROOT")) return r;
  for (const char* p : {"/media/MPC SAMPLE", "/media/MPCSD"}) {  // the mount point differs between firmware versions
    struct stat st {};
    if (::stat(p, &st) == 0 && S_ISDIR(st.st_mode)) return p;
  }
  return "/tmp";
}
std::string projects_dir() { return sd_root() + "/MAGPIE/projects"; }
std::string modules_dir() { return sd_root() + "/MAGPIE/modules"; }
std::string presets_dir() { return sd_root() + "/MAGPIE/presets"; }
namespace {
// Where something is now that the folder has another name: in MAGPIE if it's been copied there.
std::string moved(std::string path) {
  const auto at = path.find("/CHISEL/");
  if (at == std::string::npos) return path;
  std::string now = path;
  now.replace(at, 8, "/MAGPIE/");
  struct stat st {};
  return ::stat(now.c_str(), &st) == 0 ? now : path;
}
bool is_there(const std::string& path) { struct stat st {}; return ::stat(path.c_str(), &st) == 0; }
bool in_projects(const std::string& path) { return path.find("/MAGPIE/projects/") != std::string::npos || path.find("/CHISEL/projects/") != std::string::npos; }
// A project keeps full paths, and they stop being true when its folder is renamed, or the card is
// mounted somewhere else or came from another unit. What it saved itself is in its own folder,
// whatever that's called now, and anything else is in the same place under this card's MAGPIE.
std::string found(const std::string& was_at, const std::string& project) {
  const std::string path = moved(was_at);
  if (in_projects(path))
    if (const auto own = projects_dir() + "/" + project + path.substr(path.rfind('/')); is_there(own)) return own;
  if (is_there(path)) return path;
  const auto at = path.find("/MAGPIE/");
  if (at != std::string::npos)
    if (const auto here = sd_root() + path.substr(at); is_there(here)) return here;
  return path;
}
}  // namespace

#ifdef __wasi__
Moved bring_from_chisel(const std::function<void(int, int)>&) { return {}; }  // a browser has no card
#else
Moved bring_from_chisel(const std::function<void(int, int)>& tell) {
  namespace fs = std::filesystem;
  Moved out;
  std::error_code ec;
  const fs::path from = sd_root() + "/CHISEL", to = sd_root() + "/MAGPIE", mark = to / "from-chisel.txt";
  if (!fs::is_directory(from, ec) || fs::exists(mark, ec)) return out;
  out.ran = true;
  std::vector<fs::path> all;
  uintmax_t bytes = 0;
  for (fs::recursive_directory_iterator it(from, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code e2;
    if (!it->is_regular_file(e2)) continue;
    const fs::path rel = it->path().lexically_relative(from);
    if (rel.filename().string().starts_with("._") || fs::exists(to / rel, e2)) continue;
    all.push_back(rel);
    if (const auto n = it->file_size(e2); !e2) bytes += n;
  }
  if (ec) { out.failed = 1; return out; }
  if (const auto room = fs::space(from, ec); !ec && room.available < bytes + (1u << 20)) { out.failed = static_cast<int>(all.size()); return out; }  // the originals still play from where they are
  for (const auto& rel : all) {
    if (tell) tell(out.copied + out.failed, static_cast<int>(all.size()));
    const fs::path there = to / rel, part = there.string() + ".part";  // whole or not at all, if the power goes
    fs::create_directories(there.parent_path(), ec);
    std::error_code e2;
    if (fs::copy_file(from / rel, part, fs::copy_options::overwrite_existing, e2) && !e2) fs::rename(part, there, e2);
    if (e2) { ++out.failed; fs::remove(part, ec); } else ++out.copied;
  }
  if (out.failed == 0) save_text(mark.string(), "Everything in the CHISEL folder was copied here when CHISEL became MAGPIE.\nThe CHISEL folder isn't used any more, and can be deleted. Delete this file to copy it again.\n");
  ::sync();  // on the card before anything else happens
  return out;
}
#endif

std::string load_text(const std::string& path) {
  std::string s;
  if (FILE* f = std::fopen(path.c_str(), "rb")) {
    char b[2048];
    for (size_t n; s.size() < (1u << 20) && (n = std::fread(b, 1, sizeof b, f)) > 0;) s.append(b, n);
    std::fclose(f);
  }
  return s;
}
bool save_text(const std::string& path, const std::string& text) {
  if (const auto slash = path.rfind('/'); slash != std::string::npos && slash > 0) mkdirs(path.substr(0, slash));
  return write_all(path, text.data(), text.size());
}
std::string tunings_dir() { return sd_root() + "/MAGPIE/tunings"; }
std::string wavetables_dir() { return sd_root() + "/MAGPIE/wavetables"; }

namespace {
UserFile g_tuning, g_table;  // USER's: the file itself, so a project can keep a copy
bool take_tuning(engine::Engine& e, const std::string& name, std::vector<uint8_t> bytes, bool locked, std::string* error) {
  std::vector<float> cents;
  if (!dsp::parse_scl(std::string(bytes.begin(), bytes.end()), &cents, error)) return false;
  auto g = locked ? std::unique_lock<std::mutex>() : e.lock();
  dsp::set_user_tuning(cents);
  if (g.owns_lock()) g.unlock();
  g_tuning = {name, std::move(bytes)};
  return true;
}
bool take_table(engine::Engine& e, const std::string& name, std::vector<uint8_t> bytes, bool locked, std::string* error) {
  auto s = parse_wav(bytes, error, 0, true);
  if (!s) return false;
  const size_t n = s->l.size();
  if (n < 16) { if (error) *error = "THERE'S NO WAVE IN IT"; return false; }
  std::vector<std::vector<float>> frames;
  const size_t one = n % 2048 == 0 ? 2048 : n % 1024 == 0 && n > 4096 ? 1024 : n % 256 == 0 && n > 4096 ? 256 : n <= 4096 ? n : 2048;  // 2048 is what most synths write
  for (size_t at = 0; at + one <= n && frames.size() < 256; at += one) frames.emplace_back(s->l.begin() + static_cast<std::ptrdiff_t>(at), s->l.begin() + static_cast<std::ptrdiff_t>(at + one));
  const auto table = dsp::make_user_table(frames);
  auto g = locked ? std::unique_lock<std::mutex>() : e.lock();
  dsp::set_user_table(table);
  if (g.owns_lock()) g.unlock();
  g_table = {name, std::move(bytes)};
  return true;
}
}  // namespace

const UserFile& user_tuning() { return g_tuning; }
const UserFile& user_table() { return g_table; }
bool load_tuning(engine::Engine& e, const std::string& path, std::string* error) {
  std::vector<uint8_t> bytes;
  if (!read_all(path, bytes)) { if (error) *error = "CAN'T OPEN IT"; return false; }
  return take_tuning(e, path.substr(path.rfind('/') + 1), std::move(bytes), false, error);
}
bool load_table(engine::Engine& e, const std::string& path, std::string* error) {
  std::vector<uint8_t> bytes;
  if (!read_all(path, bytes)) { if (error) *error = "CAN'T OPEN IT"; return false; }
  if (bytes.size() > (static_cast<size_t>(8) << 20)) { if (error) *error = "TOO LONG TO BE A WAVETABLE"; return false; }
  return take_table(e, path.substr(path.rfind('/') + 1), std::move(bytes), false, error);
}
std::string samples_dir() {
  std::string s = sd_root() + "/MAGPIE/samples";
  struct stat st {};
  return ::stat(s.c_str(), &st) == 0 ? s : sd_root();
}

/* ---------------------------------------------------------------- projects */

namespace {
void write_steps(std::ostream& o, const engine::Pattern& pat) {
  o << "pattern " << pat.length << " " << pat.speed << " " << pat.swing << "\n";
  for (int row = 0; row < 8; ++row)
    for (int s = 0; s < engine::kSteps; ++s) {
      const auto& st = pat.rows[static_cast<size_t>(row)][static_cast<size_t>(s)];
      if (!st.on) continue;
      o << "step " << row << " " << s << " " << st.note << " " << st.vel << " " << st.accent << " " << st.gate << " " << st.prob << " " << st.cond
        << " " << st.micro << " " << st.ratchet << " " << st.shape;
      for (int c : st.chord) o << " " << c;
      o << " " << st.span << "\n";
      if (st.lean > 0) { o << "lean " << row << " " << s << " " << st.lean << " " << st.lean_shape; if (st.lean_shape == 0) for (int c : st.curve) o << " " << c; o << "\n"; }
    }
  for (int s = 0; s < engine::kSteps; ++s)
    for (const auto& l : pat.locks[static_cast<size_t>(s)])
      if (l.pos >= 0) o << "lock " << s << " " << l.pos << " " << l.param << " " << l.voice << " " << l.value << "\n";
}
void write_gen(std::ostream& o, const engine::Gen& g) {
  o << "gen " << g.seed;
  for (int v : g.v) o << " " << v;
  o << "\n";
}
void write_arp(std::ostream& o, const engine::ArpSettings& a) {
  o << "arp " << a.on << " " << a.latch << " " << a.mode << " " << a.rate << " " << a.octaves << " " << a.gate << " " << a.chord << " " << a.repeat << " "
    << a.humanize << " " << a.hits << " " << a.steps << " " << a.rotate << " " << a.mutate << " " << a.prob << " " << a.random << " " << a.jump << " " << a.loop << "\n";
}
void write_mods(std::ostream& o, const std::array<engine::Modulator, engine::kMods>& mods) {
  for (int m = 0; m < engine::kMods; ++m) {
    const auto& md = mods[static_cast<size_t>(m)];
    o << "mod " << m << " " << md.type << " " << md.shape << " " << md.rate << " " << md.depth << " " << md.bipolar;
    for (const auto& tg : md.targets) o << " " << tg.pos << " " << tg.param << " " << tg.amount;
    o << " seq " << md.seq_len << " " << md.glide;
    for (float v : md.steps) o << " " << v;
    o << " curve " << md.curve << "\n";
  }
}
// Six of EQ for each of STRIKE's drums, as they start: projects from before it don't say.
void flat_drums(dsp::Settings& s) {
  const auto& sp = *params::find("strike");
  const int q = params::param_index(sp, "EQ LOW");
  for (size_t k = 64; k < s.drums.size(); ++k) s.drums[k] = params::default_norm(sp.params[q + static_cast<int>(k - 64) % 6]);
}
void write_leans(std::ostream& o, const engine::LeanSet& l) { o << "leans"; for (float x : l) o << " " << x; o << "\n"; }
// The settings a plain list of knobs doesn't hold: TOUCH, and STRIKE's eight drums.
void write_more(std::ostream& o, const params::DeviceSpec& spec, const dsp::Settings& s, bool second) {
  if (second) { o << "join"; for (float x : s.join) o << " " << x; o << "\n"; }
  const bool strike = std::string_view(spec.id) == "strike";
  if (strike || std::string_view(spec.id) == "lattice" || std::string_view(spec.id) == "wavetable" || std::string_view(spec.id) == "swarm") {
    o << "touch";
    for (float x : s.touch) o << " " << x;
    if (strike) for (float x : s.into) o << " " << x;
    o << "\n";
  }
  if (strike) { o << "drums"; for (float x : s.drums) o << " " << x; o << "\n"; }
}
}  // namespace

Packed pack(engine::Engine& e, const std::string& name, SavedAudio* once) {
  Packed p;
  const std::string& dir = p.dir = projects_dir() + "/" + name;
  p.tidy = once != nullptr;
  // Each piece is copied under the engine's lock and written without it, so the music never waits
  // for the card. Recordings that have just finished become samples first, the same way.
  for (;;) {
    dsp::SampleSource* rec;
    { auto g = e.lock(); rec = e.to_settle(); }
    if (!rec) break;
    auto s = rec->sample();  // nothing writes it once recording stops, and only this thread deletes devices
    std::pair<dsp::AudioBuf, dsp::AudioBuf> old;
    auto g = e.lock();
    if (rec->can_settle()) old = rec->settle(std::move(s));
  }
  int playing;
  { auto g = e.lock(); e.keep_scene(); playing = e.playing_scene(); }
  // One track at a time is copied under the lock, which takes microseconds, and put into words after
  // it's let go, which can take milliseconds. The big pieces are made beforehand, so nothing's allocated.
  auto steps = std::make_unique<engine::Pattern>();
  // Every recording and tape once, however many scenes play it. Audio loaded from the card and
  // untouched is only pointed at; anything made here, or that came from a project's own folder,
  // is written into this one. It's all in memory, so writing over the last save is safe.
  std::map<const dsp::Sample*, std::string> written;
  int n_tapes = 0, n_audio = 0;
  auto place = [&](const dsp::SamplePtr& a, const char* kind, int& n) -> std::string {
    auto& path = written[a.get()];
    if (!path.empty()) return path;
    path = a->path;
    if (once && (path.empty() || in_projects(path))) {  // under a name of its own that's never used again, so the save before stays whole
      auto& had = once->at[a.get()];
      if (had.first.lock() != a) { had = {a, dir + "/" + kind + "-" + std::to_string(++once->n) + ".wav"}; p.audio.push_back({a, had.second}); }
      path = had.second;
      p.keep.push_back(path.substr(path.rfind('/') + 1));
    } else if (path.empty() || in_projects(path)) {
      path = dir + "/" + kind + std::to_string(++n) + ".wav";
      p.audio.push_back({a, path});
    }
    return path;
  };
  auto tape_line = [&](std::ostream& out, const engine::Tape& tp) {
    if (tp.empty()) return true;
    const std::string path = place(tp.audio, "tape", n_tapes);
    out << "tape " << tp.beats << " " << tp.on << " " << tp.level << " " << tp.layers << " " << path << "\n";
    return true;
  };
  auto sample_line = [&](std::ostream& out, const dsp::SamplePtr& smp, const dsp::DiskPtr& disk) {
    if (disk) { out << "sample " << disk->path() << "\n"; return true; }  // from the card: just where it is
    if (!smp || smp->frames() == 0) return true;
    const std::string path = place(smp, "audio", n_audio);
    out << "sample " << path << "\n";
    return true;
  };
  std::set<std::string> drums;
  auto slot_lines = [&](std::ostream& out, const dsp::BundlePtr& b) {  // the ones a file asks for, by number
    for (size_t k = 0; b && k < b->size(); ++k) {
      const auto& smp = (*b)[k];
      if (smp && smp->drum) { out << "slot " << k << " " << smp->path << "\n"; drums.insert(smp->path); continue; }  // a drum from a file: just which
      if (!smp || smp->frames() == 0) continue;
      const std::string path = place(smp, "audio", n_audio);
      out << "slot " << k << " " << path << "\n";
    }
    return true;
  };
  std::ostringstream o;
  {
    float bpm, main_db, main_comp, main_limit;
    dsp::MainTone tone;
    std::string tone_name;
    { auto g = e.lock(); bpm = e.bpm(); main_db = e.main_db; main_comp = e.main_comp; main_limit = e.main_limit; tone = e.main_tone; tone_name = e.main_name; }
    o << "magpie 4\nbpm " << bpm << "\nmain " << main_db << " " << main_comp << " " << main_limit << "\ntone";
    for (float x : tone.eq) o << " " << x;
    o << " " << tone.amount << " " << tone.bass << " " << tone.width << " " << tone.warmth << " " << tone_name << "\nott " << tone.ott << " " << tone.ott_time << " " << tone.ott_color << "\n";
  o << "scales 2\n";
  }
  std::set<std::string> used;
  struct Now { const params::DeviceSpec* spec; bool off, second; std::array<float, params::kMaxParams> knobs; dsp::Settings all; dsp::SamplePtr held; dsp::DiskPtr disk; dsp::BundlePtr bundle; };
  std::vector<Now> lane;
  for (int t = 0; t < engine::kTracks; ++t) {
    lane.clear(); lane.reserve(16);
    auto g = e.lock();
    auto& tr = e.track(t);
    const int home = tr.home, from = tr.rec_from;
    const engine::Gen gen = tr.gen;
    const engine::ArpSettings arp = tr.arp;
    const auto mix = tr.mix;
    const auto mods = tr.mods;
    const auto leans = tr.lean;
    engine::Tape tape;
    tape.audio = tr.tape.audio; tape.beats = tr.tape.beats; tape.layers = tr.tape.layers; tape.level = tr.tape.level; tape.on = tr.tape.on;
    *steps = tr.pattern;
    const int scale = tr.scale;
    for (size_t i = 0; i < tr.lane.size() && i < 16; ++i) {
      auto& d = *tr.lane[i];
      Now n{&d.spec(), static_cast<bool>(tr.bypass[i]), i == 1 && tr.second() != nullptr, {}, {}, nullptr, d.disk(), d.bundle()};
      for (int k = 0; k < d.count(); ++k) n.knobs[static_cast<size_t>(k)] = d.get(k);
      d.read(n.all);
      if (!n.disk) n.held = d.held();
      if (!n.held && !n.disk) n.held = d.sample();  // a take still running: as it is now
      lane.push_back(std::move(n));
    }
    g.unlock();
    o << "track " << t << "\n";
    if (scale >= 0) o << "scale " << dsp::scale(scale).cell << "\n";
    if (home >= 0) o << "home " << home << "\n";
    if (from != engine::kFromInput) o << "recfrom " << from << "\n";
    if (gen.on() || gen.seed != 1) write_gen(o, gen);
    write_arp(o, arp);
    o << "mix " << mix.level_db << " " << mix.filter << " " << mix.pan << " " << mix.mute << " " << mix.monitor;
    for (float x : mix.send) o << " " << x;
    o << "\n";
    for (const auto& d : lane) {
      used.insert(d.spec->id);
      o << "device " << d.spec->id << " " << (d.off ? 1 : 0);
      for (int k = 0; k < d.spec->count; ++k) o << " " << d.knobs[static_cast<size_t>(k)];
      o << "\n";
      write_more(o, *d.spec, d.all, d.second);
      sample_line(o, d.held, d.disk); slot_lines(o, d.bundle);
    }
    tape_line(o, tape);
    write_steps(o, *steps);
    write_mods(o, mods);
    write_leans(o, leans);
  }
  if (!g_tuning.bytes.empty()) o << "usertuning " << g_tuning.name << "\n";
  if (!g_table.bytes.empty()) o << "usertable " << g_table.name << "\n";
  {
    auto g = e.lock();
    const auto macros = e.macros();
    const int pads = e.pad_set();
    g.unlock();
    if (pads) o << "pads " << engine::kPadSets[pads].name << "\n";  // before the macros: it puts their amounts back to the set's own
    for (size_t m = 0; m < macros.size(); ++m) {
      o << "macro " << m << " " << macros[m].value;
      for (const auto& tg : macros[m].targets) o << " " << tg.amount;
      o << "\n";
    }
  }
  std::vector<engine::SceneDevice> devices;
  for (int i = 0; i < engine::kScenes; ++i) {  // each scene: the sounds, mix, steps and tape of every track
    { auto g = e.lock(); if (!e.scene(i).stored) continue; }
    o << "scene " << i << "\n";
    for (size_t t = 0; t < static_cast<size_t>(engine::kTracks); ++t) {
      devices.clear(); devices.reserve(16);
      auto g = e.lock();
      const auto& sc = e.scene(i);
      devices = sc.devices[t];
      const auto mods = sc.mods[t];
      const auto leans = sc.lean[t];
      const auto arp = sc.arp[t];
      const auto m = sc.mix[t];
      const auto gen = sc.gen[t];
      const auto tape = sc.tape[t];
      const bool has = sc.steps[t] != nullptr;
      if (has) *steps = *sc.steps[t];
      g.unlock();
      o << "strack " << t << "\n";
      for (const auto& d : devices) {
        used.insert(d.id);
        const auto* spec = params::find(d.id);
        if (!spec) continue;
        o << "sdev " << d.id;
        for (float x : d.s.v) o << " " << x;
        o << " " << d.bypass << "\n";
        write_more(o, *spec, d.s, &d == &devices.front() + 1 && spec->kind == params::DeviceKind::Source);
        sample_line(o, d.sample, d.disk); slot_lines(o, d.bundle);
      }
      write_mods(o, mods);
      write_leans(o, leans);
      write_arp(o, arp);
      o << "mix " << m.level_db << " " << m.filter << " " << m.pan << " " << m.mute << " " << m.monitor;
      for (float x : m.send) o << " " << x;
      o << "\n";
      write_gen(o, gen);
      tape_line(o, tape);
      if (has) write_steps(o, *steps);
    }
  }
  o << "playing " << playing << "\n";
  if (e.key_root >= 0) o << "key " << e.key_root << "\n";  // only this thread changes it
  if (!e.song.empty()) { o << "song " << e.song_on; for (const auto& sp : e.song) o << " " << sp.scene << " " << sp.bars; o << "\n"; }  // only this thread changes the song
  // the synths and effects from files that it uses go with it, so it opens on another card
  for (const auto& id : used) if (const auto* m = modules::Library::get().find(id)) p.modules.push_back({dir + "/modules/" + m->file, m->text});
  for (const auto& f : drums) if (const auto* m = modules::Library::get().drum_module(f)) p.modules.push_back({dir + "/modules/" + m->file, m->text});
  for (const auto* u : {&g_tuning, &g_table}) if (!u->bytes.empty()) p.files.push_back({dir + "/" + u->name, u->bytes});
  p.text = o.str();
  if (once) std::erase_if(once->at, [](const auto& kv) { return kv.second.first.expired(); });
  return p;
}

bool write(const Packed& p, std::string* error) {
  if (!mkdirs(p.dir)) { if (error) *error = "can't create " + p.dir; return false; }
  for (const auto& [path, text] : p.modules) save_text(path, text);
  for (const auto& [a, path] : p.audio) if (!save_wav(path, a->l, a->r, error)) return false;
  for (const auto& [path, bytes] : p.files) if (!write_all(path, bytes.data(), bytes.size())) { if (error) *error = "can't write " + path.substr(path.rfind('/') + 1); return false; }
  const std::string to = p.dir + "/project.txt", half = p.dir + "/project.new";
  if (!write_all(half, p.text.data(), p.text.size(), true) || std::rename(half.c_str(), to.c_str()) != 0) { if (error) *error = "can't write the project"; return false; }
  if (p.tidy)
    for (const auto& n : list_dir(p.dir)) if (n.back() != '/' && std::find(p.keep.begin(), p.keep.end(), n) == p.keep.end() && std::none_of(p.files.begin(), p.files.end(), [&](const auto& f) { return f.first == p.dir + "/" + n; })) std::remove((p.dir + "/" + n).c_str());
  return true;
}

bool save_project(engine::Engine& e, const std::string& name, std::string* error) { return write(pack(e, name), error); }

bool load_project(engine::Engine& e, const std::string& name, std::string* error) {
  std::vector<uint8_t> raw;
  if (!read_all(projects_dir() + "/" + name + "/project.txt", raw)) { if (error) *error = "no project called " + name; return false; }
  {  // synths and effects that came with it and aren't on this card
    auto& lib = modules::Library::get();
    const std::string dir = projects_dir() + "/" + name + "/modules";
    for (const char* end : {".syn", ".efx", ".drm"})
      for (const auto& n : list_dir(dir, end)) {
        std::vector<uint8_t> text;
        if (n.back() == '/' || lib.find(n) || lib.drum_module(n) || !read_all(dir + "/" + n, text)) continue;
        lib.add(n, std::string(text.begin(), text.end()));
      }
  }
  std::string missing;
  std::istringstream f(std::string(raw.begin(), raw.end()));
  std::string line;
  std::getline(f, line);
  if (line.rfind("chisel ", 0) == 0) line = "magpie " + line.substr(7);  // saved before it changed its name
  if (line.rfind("magpie ", 0) != 0) { if (error) *error = "not a MAGPIE project"; return false; }
  const size_t scene_params = line == "magpie 1" || line == "magpie 2" ? 16 : line == "magpie 3" ? 24 : static_cast<size_t>(params::kMaxParams);  // devices used to stop at 16 settings, then 24
  const bool own_sounds = line != "magpie 1";  // since 2, each scene has engines and effects of its own
  int t = -1, playing = 0;
  bool new_scales = false;  // RESONATOR had eight scales once, and a choice is saved as how far along the list it is
  bool lane_reset = false, scenes_saved = false;
  bool scene_skip = false;
  engine::Scene* sc = nullptr;  // the scene being read, once the tracks are done
  std::map<std::string, dsp::SamplePtr> tapes;  // one copy, however many scenes play it
  struct Audio { dsp::SamplePtr sample; dsp::DiskPtr disk; };
  std::map<std::string, Audio> audio;
  auto fetch = [&](const std::string& was_at, std::string_view id, double max_s) -> Audio& {
    if (was_at.ends_with(".drm")) {
      auto& a = audio[was_at];
      if (!a.sample) a.sample = modules::Library::get().drum(was_at);
      if (!a.sample) missing = was_at;
      return a;
    }
    const std::string path = found(was_at, name);
    auto& a = audio[path + (id == "stream" ? "|stream" : id == "looper" ? "|" + std::to_string(max_s) : "")];
    if (a.sample || a.disk) return a;
    if (path == "(init)" || path == "(loop)") { a.sample = path == "(loop)" ? dsp::make_init_loop() : engine::make_init_sample(); return a; }
    const size_t used = memory_in_use(e);
    auto got = prepare_sample(path, id == "stream", kMemoryBudget > used ? kMemoryBudget - used : 0, max_s);
    a.sample = got.sample; a.disk = got.disk;
    return a;
  };
  e.main_tone = {}; e.main_name = "FLAT";
  { auto pads = engine::Engine::make_pads(0); e.swap_pads(pads); }  // what they all played before there was a choice
  e.song.clear(); e.song_on = false; e.key_root = -1;
  for (int k = 0; k < engine::kTracks; ++k) { e.track(k).pattern = engine::Pattern{}; e.track(k).scale = -1; e.track(k).rec_from = engine::kFromInput; e.track(k).open = false; e.track(k).home = -1; e.track(k).lean.fill(0); e.track(k).mods[engine::kLeanMod] = engine::fresh_mods()[engine::kLeanMod]; e.track(k).arp = engine::Arp{}; e.track(k).gen = engine::Gen{}; e.clear_tape(k); e.track(k).tape.was = nullptr; e.track(k).under.clear(); }
  while (std::getline(f, line)) {
    std::istringstream in(line);
    std::string key;
    in >> key;
    if (key == "bpm") { float b; in >> b; e.set_bpm(b); }
    else if (key == "main") { in >> e.main_db >> e.main_comp; float x; e.main_limit = in >> x && std::isfinite(x) ? std::clamp(x, 0.0f, 1.0f) : 1.0f; }  // from before there was a LIMIT: it was always rounding, so it opens sounding the same
    else if (key == "ott") {
      float a, time, c;
      if (in >> a >> time >> c) { e.main_tone.ott = std::clamp(a, 0.0f, 1.0f); e.main_tone.ott_time = std::clamp(time, 0.1f, 10.0f); e.main_tone.ott_color = std::clamp(c, -1.0f, 1.0f); }
    }
    else if (key == "tone") {
      dsp::MainTone m;
      for (float& x : m.eq) { in >> x; x = std::clamp(x, -12.0f, 12.0f); }
      in >> m.amount >> m.bass >> m.width >> m.warmth;
      if (in) { m.amount = std::clamp(m.amount, 0.0f, 1.0f); m.bass = std::clamp(m.bass, 0.0f, 1.0f); m.width = std::clamp(m.width, 0.0f, 2.0f); m.warmth = std::clamp(m.warmth, 0.0f, 1.0f); e.main_tone = m; std::getline(in >> std::ws, e.main_name); }
    }
    else if (key == "track") { in >> t; lane_reset = false; }
    else if (key == "scales") new_scales = true;
    else if (key == "key") { in >> e.key_root; e.key_root = std::clamp(e.key_root, -1, 11); }
    else if (key == "scale" && t >= 0 && t < engine::kTracks && !sc) { std::string cell; in >> cell; for (int k = 0; k < dsp::kScaleCount; ++k) if (cell == dsp::scale(k).cell) e.track(t).scale = k; }
    else if (key == "pads") { std::string set; std::getline(in >> std::ws, set); auto pads = engine::Engine::make_pads(engine::pad_set_named(set)); e.swap_pads(pads); }
    else if (key == "macro") { size_t m = 99; in >> m; if (m < e.macros().size()) { in >> e.macros()[m].value; for (auto& tg : e.macros()[m].targets) in >> tg.amount; } }
    else if (key == "scene") {
      int i = -1; in >> i;
      if (!scenes_saved) for (int k = 0; k < engine::kScenes; ++k) e.clear_scene(k);
      scenes_saved = true;
      t = -1;
      sc = i >= 0 && i < engine::kScenes ? &e.scene(i) : nullptr;
      if (sc) { sc->stored = true; for (size_t k = 0; k < static_cast<size_t>(engine::kTracks); ++k) { sc->steps[k] = std::make_shared<engine::Pattern>(); sc->devices[k].reserve(static_cast<size_t>(params::kLaneMax) + 1); } }
    }
    else if (key == "strack") { in >> t; if (!sc) t = -1; }
    else if (key == "usertuning" || key == "usertable") {  // it came with the project
      std::string file, why;
      std::getline(in >> std::ws, file);
      file = file.substr(file.rfind('/') + 1);
      std::vector<uint8_t> bytes;
      const bool ok = read_all(projects_dir() + "/" + name + "/" + file, bytes) && (key == "usertuning" ? take_tuning(e, file, std::move(bytes), true, &why) : take_table(e, file, std::move(bytes), true, &why));
      if (!ok && error) *error = "WITHOUT " + file;
    }
    else if (key == "playing") { in >> playing; playing = std::clamp(playing, 0, engine::kScenes - 1); }
    else if (key == "song") { in >> e.song_on; engine::SongPart sp; while (e.song.size() < static_cast<size_t>(engine::kSongMax) && in >> sp.scene >> sp.bars) { sp.scene = std::clamp(sp.scene, 0, engine::kScenes - 1); sp.bars = std::clamp(sp.bars, 1, 64); e.song.push_back(sp); } }
    else if (t < 0 || t >= engine::kTracks) continue;
    else if (key == "arp") {
      engine::Arp a;
      if (in >> a.on >> a.latch >> a.mode >> a.rate >> a.octaves >> a.gate >> a.chord >> a.repeat >> a.humanize >> a.hits >> a.steps >> a.rotate >> a.mutate >> a.prob >> a.random >> a.jump >> a.loop) {
        engine::ArpSettings& d = sc ? sc->arp[static_cast<size_t>(t)] : e.track(t).arp;
        d.on = a.on; d.latch = a.latch;
        d.mode = std::clamp(a.mode, 0, engine::kArpModeCount - 1); d.rate = std::clamp(a.rate, 0, engine::kArpRateCount - 1);
        d.octaves = std::clamp(a.octaves, 1, 4); d.gate = std::clamp(a.gate, 5, 200); d.chord = std::clamp(a.chord, 0, engine::kChordShapeCount - 1);
        d.repeat = std::clamp(a.repeat, 1, 8); d.humanize = std::clamp(a.humanize, 0, 100); d.steps = std::clamp(a.steps, 1, 32);
        d.hits = std::clamp(a.hits, 0, d.steps); d.rotate = std::clamp(a.rotate, 0, 31); d.mutate = std::clamp(a.mutate, 0, 100);
        d.prob = std::clamp(a.prob, 0, 100); d.random = std::clamp(a.random, 0, 100); d.jump = std::clamp(a.jump, 0, 100); d.loop = std::clamp(a.loop, 0, engine::kArpLoopCount - 1);
      }
    }
    else if (key == "sdev" && sc) {
      engine::SceneDevice d;
      in >> d.id;
      if (!params::find(d.id)) {  // a device this firmware or this card doesn't have
        missing = d.id;
        scene_skip = true;
        if (sc->devices[static_cast<size_t>(t)].empty()) { d.id = "empty"; sc->devices[static_cast<size_t>(t)].push_back(std::move(d)); }
        continue;
      }
      scene_skip = false;
      const auto& spec = *params::find(d.id);
      for (int k = 0; k < spec.count; ++k) d.s.v[static_cast<size_t>(k)] = params::default_norm(spec.params[k]);
      for (size_t k = 0; k < scene_params; ++k) in >> d.s.v[k];
      if (scene_params == 16) {  // settings that came later start as they were when they couldn't be changed
        for (int k = 16; k < spec.count; ++k) d.s.v[static_cast<size_t>(k)] = params::default_norm(spec.params[k]);
        if (d.id == "sampler") d.s.v[13] = d.s.v[7];
      }
      if (const int q = scene_params < static_cast<size_t>(params::kMaxParams) ? params::param_index(spec, "EQ LOW") : -1; q >= 0)  // from before sounds had an EQ
        for (int k = q; k < q + 6; ++k) d.s.v[static_cast<size_t>(k)] = params::default_norm(spec.params[k]);
      flat_drums(d.s);
      in >> d.bypass;
      if (sc->devices[static_cast<size_t>(t)].size() < static_cast<size_t>(params::kLaneMax) + 1) sc->devices[static_cast<size_t>(t)].push_back(std::move(d));
    }
    else if (key == "gen") {
      auto& g = sc ? sc->gen[static_cast<size_t>(t)] : e.track(t).gen;
      in >> g.seed;
      for (int i = 0; i < engine::kGenParams; ++i) {
        int x = engine::kGenSpec[i].def;
        in >> x;
        g.v[static_cast<size_t>(i)] = std::clamp(x, engine::kGenSpec[i].lo, engine::kGenSpec[i].hi);
      }
    }
    else if (key == "home") { int h = -1; in >> h; e.track(t).home = std::clamp(h, -1, engine::kScenes - 1); }
    else if (key == "recfrom") { int from = 0; in >> from; e.track(t).rec_from = std::clamp(from, 0, engine::kFromMain); }
    else if (key == "mix") {
      auto& m = sc ? sc->mix[static_cast<size_t>(t)] : e.track(t).mix;
      in >> m.level_db >> m.filter >> m.pan >> m.mute >> m.monitor;
      for (float& s : m.send) in >> s;
    } else if (key == "device") {
      std::string id; int bypass;
      in >> id >> bypass;
      auto dev = dsp::make_device(id);
      if (!dev) {  // a device this firmware or this card doesn't have: go on without it rather than fail the project
        missing = id;
        if (lane_reset) continue;
        dev = dsp::make_device("empty");
      }
      for (int k = 0; k < dev->count(); ++k) { float v; if (in >> v) dev->set(k, v); else if (id == "sampler" && k == 13) dev->set(k, dev->get(7)); }  // its RELEASE was its DECAY, before it had one
      dev->touch.fill(0);  // projects from before TOUCH sound as they did; newer ones say on the next line
      auto& tr = e.track(t);
      if (!lane_reset) { for (auto& d : tr.lane) d->all_off(); tr.lane.clear(); tr.bypass.clear(); lane_reset = true; }
      tr.lane.push_back(std::move(dev));
      tr.bypass.push_back(bypass != 0);
    } else if (sc && (key == "touch" || key == "drums" || key == "join" || key == "sample" || key == "slot")) {  // more about the scene's last device
      auto& devs = sc->devices[static_cast<size_t>(t)];
      if (devs.empty() || scene_skip) continue;
      auto& d = devs.back();
      auto fill = [&](float* m, size_t n) { for (size_t k = 0; k < n; ++k) { float v = 0; if (in >> v) m[k] = std::clamp(v, 0.0f, 1.0f); } };
      if (key == "touch") { fill(d.s.touch.data(), d.s.touch.size()); fill(d.s.into.data(), d.s.into.size()); }
      else if (key == "join") fill(d.s.join.data(), d.s.join.size());
      else if (key == "drums") fill(d.s.drums.data(), d.s.drums.size());
      else if (key == "slot") {
        const auto* m = modules::Library::get().find(d.id);
        int k = -1; in >> k;
        std::string path;
        std::getline(in >> std::ws, path);
        const size_t places = m ? m->samples.size() : d.id == "strike" ? 8 : 0;
        if (k < 0 || k >= static_cast<int>(places)) continue;
        auto b = d.bundle ? std::make_shared<dsp::Bundle>(*d.bundle) : std::make_shared<dsp::Bundle>();
        b->resize(places);
        (*b)[static_cast<size_t>(k)] = fetch(path, d.id, 0).sample;
        d.bundle = std::move(b);
      } else {
        std::string path;
        std::getline(in >> std::ws, path);
        const auto& spec = *params::find(d.id);
        const int tape = d.id == "looper" ? params::param_index(spec, "TAPE") : -1;
        const auto& a = fetch(path, d.id, tape >= 0 ? static_cast<double>(params::to_real(spec.params[tape], d.s.v[static_cast<size_t>(tape)])) : 0);
        d.sample = a.sample; d.disk = a.disk;
      }
    } else if (key == "join") {
      if (!e.track(t).lane.empty()) for (float& x : e.track(t).lane.back()->join) { float v = 0; if (in >> v) x = std::clamp(v, 0.0f, 1.0f); }
    } else if (key == "drums") {
      auto& tr = e.track(t);
      int n = 0;
      if (float* m = tr.lane.empty() ? nullptr : tr.lane.back()->drums(&n)) for (int k = 0; k < n; ++k) { float v = 0; if (in >> v) m[k] = std::clamp(v, 0.0f, 1.0f); }
    } else if (key == "touch") {
      auto& tr = e.track(t);
      if (tr.lane.empty()) continue;
      auto& d = *tr.lane.back();
      for (float& x : d.touch) { float v = 0; if (in >> v) x = std::clamp(v, 0.0f, 1.0f); }
      int more = 0;
      float* m = d.touch_more(&more);
      for (int k = 0; k < more; ++k) { float v = 0; if (in >> v) m[k] = std::clamp(v, 0.0f, 1.0f); }
    } else if (key == "tape") {
      double beats = 0; bool on = true; float level = 1; int layers = 1;
      std::string path, terr;
      if (!(in >> beats >> on >> level >> layers) || beats < 1) continue;
      std::getline(in >> std::ws, path);
      path = found(path, name);
      auto& smp = tapes[path];
      if (!smp) {
        const size_t used = memory_in_use(e);
        smp = prepare_sample(path, false, kMemoryBudget > used ? kMemoryBudget - used : 0, 0).sample;
      }
      if (!smp) continue;
      if (!sc) e.load_tape(t, smp, 1);
      auto& tp = sc ? sc->tape[static_cast<size_t>(t)] : e.track(t).tape;
      tp.audio = smp;
      tp.beats = beats; tp.on = on; tp.level = std::clamp(level, 0.0f, 1.0f); tp.layers = std::max(1, layers);
    } else if (key == "slot") {
      int k = -1; in >> k;
      std::string path;
      std::getline(in >> std::ws, path);
      if (!e.track(t).lane.empty() && k >= 0 && k < e.track(t).lane.back()->slots()) e.track(t).lane.back()->put_slot(k, fetch(path, e.track(t).lane.back()->id(), 0).sample);
    } else if (key == "sample") {
      std::string path;
      std::getline(in >> std::ws, path);
      auto& tr = e.track(t);
      if (tr.lane.empty() || !tr.lane.back()->uses_sample()) continue;
      auto* d = tr.lane.back().get();
      const auto& a = fetch(path, d->id(), d->id() == "looper" ? static_cast<dsp::Looper*>(d)->tape_seconds() : 0);
      if (a.disk) d->set_disk(a.disk);
      else if (a.sample) d->set_sample(a.sample);
    } else if (key == "pattern") {
      auto& p = sc ? *sc->steps[static_cast<size_t>(t)] : e.track(t).pattern;
      in >> p.length;
      if (!(in >> p.speed >> p.swing)) { p.speed = 3; p.swing = 50; }  // projects from before 0.6
      p.length = std::clamp(p.length, 1, engine::kSteps); p.speed = std::clamp(p.speed, 0, engine::kSpeedCount - 1);
    } else if (key == "step") {
      int row, s; engine::Step st; st.on = true;
      in >> row >> s >> st.note >> st.vel >> st.accent;
      if (in >> st.gate >> st.prob >> st.cond >> st.micro >> st.ratchet >> st.shape) { for (int& c : st.chord) in >> c; if (!(in >> st.span)) st.span = 0; }  // projects from before spans have none
      else st = engine::Step{true, st.accent, st.note, {engine::kNoNote, engine::kNoNote, engine::kNoNote}, 0, st.vel};
      st.gate = std::clamp(st.gate, 0, engine::kGateCount - 1); st.cond = std::clamp(st.cond, 0, engine::kCondCount - 1);
      st.span = std::clamp(st.span, 0, engine::kSteps); st.prob = std::clamp(st.prob, 0, 100); st.micro = std::clamp(st.micro, -12, 12); st.ratchet = std::clamp(st.ratchet, 1, 8);
      if (row >= 0 && row < 8 && s >= 0 && s < engine::kSteps) (sc ? *sc->steps[static_cast<size_t>(t)] : e.track(t).pattern).rows[static_cast<size_t>(row)][static_cast<size_t>(s)] = st;
    } else if (key == "lean") {
      int row, s, amount, shape;
      if (!(in >> row >> s >> amount >> shape) || row < 0 || row >= 8 || s < 0 || s >= engine::kSteps) continue;
      auto& st = (sc ? *sc->steps[static_cast<size_t>(t)] : e.track(t).pattern).rows[static_cast<size_t>(row)][static_cast<size_t>(s)];
      st.lean = std::clamp(amount, 0, 100); st.lean_shape = std::clamp(shape, 0, engine::kLeanCount - 1);
      if (st.lean_shape == 0) for (auto& c : st.curve) { int v = 0; if (in >> v) c = static_cast<uint8_t>(std::clamp(v, 0, 255)); }
    } else if (key == "lock") {
      int s; engine::Lock l;
      if (in >> s >> l.pos >> l.param >> l.voice >> l.value && s >= 0 && s < engine::kSteps)
        (sc ? *sc->steps[static_cast<size_t>(t)] : e.track(t).pattern).set_lock(s, l.pos, l.param, l.voice, std::clamp(l.value, 0.0f, 1.0f));
    } else if (key == "leans") {
      for (float& x : sc ? sc->lean[static_cast<size_t>(t)] : e.track(t).lean) { float v = 0; if (in >> v) x = std::clamp(v, -1.0f, 1.0f); }
    } else if (key == "mod") {
      int m, type;
      in >> m;
      if (m < 0 || m >= engine::kMods) continue;
      auto& md = (sc ? sc->mods[static_cast<size_t>(t)] : e.track(t).mods)[static_cast<size_t>(m)];
      in >> type >> md.shape >> md.rate >> md.depth >> md.bipolar;
      md.type = static_cast<engine::Modulator::Type>(m == engine::kLeanMod ? static_cast<int>(engine::Modulator::Lean) : std::clamp(type, 0, engine::Modulator::kTypes - 1));
      for (auto& tg : md.targets) in >> tg.pos >> tg.param >> tg.amount;
      std::string tag;
      if (in >> tag && tag == "seq") {
        in >> md.seq_len >> md.glide;
        for (float& v : md.steps) in >> v;
        md.seq_len = std::clamp(md.seq_len, 1, engine::kSeqSteps);
        if (in >> tag >> md.curve) md.curve = std::clamp(md.curve, 0, 2); else md.curve = 1;
      }
    }
  }
  for (int k = 0; k < engine::kTracks; ++k)
    if (e.track(k).lane.empty()) { if (error) *error = "track " + std::to_string(k + 1) + " has no devices"; return false; }
  if (scenes_saved && !own_sounds) {  // scenes used to share each track's engine and effects: give each its own copy of them
    for (int i = 0; i < engine::kScenes; ++i) {
      if (!e.scene_stored(i)) continue;
      for (int k = 0; k < engine::kTracks; ++k) {
        auto& tr = e.track(k);
        const auto old = e.scene(i).devices[static_cast<size_t>(k)];
        auto& devs = e.scene(i).devices[static_cast<size_t>(k)];
        devs.clear();
        for (size_t p = 0; p < tr.lane.size(); ++p) {
          auto& d = *tr.lane[p];
          engine::SceneDevice sd;
          sd.id = d.id(); sd.bypass = tr.bypass[p];
          d.read(sd.s);
          sd.sample = d.held(); sd.disk = d.disk(); sd.bundle = d.bundle();
          for (const auto& o : old) {
            if (o.id != sd.id) continue;
            sd.s.v = o.s.v;
            if (sd.id == "strike") {  // it only knew the selected drum
              const auto sel = static_cast<size_t>(std::clamp(std::lround(o.s.v[0] * 7), 0L, 7L));
              for (size_t q = 1; q < 8; ++q) sd.s.drums[sel * 8 + q] = o.s.v[q];
            }
          }
          devs.push_back(std::move(sd));
        }
        e.scene(i).mods[static_cast<size_t>(k)] = tr.mods;
        e.scene(i).lean[static_cast<size_t>(k)] = tr.lean;
        e.scene(i).arp[static_cast<size_t>(k)] = tr.arp;
      }
    }
  }
  for (int k = 0; k < engine::kTracks; ++k) {  // STRIKE had a second sound for a while: it plays alone now, here and in every scene
    auto& tr = e.track(k);
    if (tr.source() && tr.source()->id() == "strike" && tr.second()) e.remove(k, 1);
    for (int i = 0; i < engine::kScenes; ++i) {
      if (!e.scene_stored(i)) continue;
      auto& scene = e.scene(i);
      const auto q = static_cast<size_t>(k);
      auto& devs = scene.devices[q];
      const auto* spec = devs.size() > 1 && devs[0].id == "strike" ? params::find(devs[1].id) : nullptr;
      if (!spec || spec->kind != params::DeviceKind::Source) continue;
      devs.erase(devs.begin() + 1);
      for (auto& m : scene.mods[q]) for (auto& tg : m.targets) { if (tg.pos == 1) tg = engine::ModTarget{}; else if (tg.pos > 1 && tg.pos != engine::kMixPos) --tg.pos; }
      if (scene.steps[q]) scene.steps[q]->removed_pos(1);
    }
  }
  if (!new_scales) {
    const int si = params::param_index(*params::find("resonator"), "SCALE");
    auto locks = [&](engine::Pattern& p, int pos) { for (auto& step : p.locks) for (auto& l : step) if (l.pos == pos && l.param == si) l.value *= 0.5f; };  // 0-7 of 7 is 0-7 of 14
    for (int k = 0; k < engine::kTracks; ++k) {
      auto& tr = e.track(k);
      for (size_t d = 0; d < tr.lane.size(); ++d) if (tr.lane[d]->id() == "resonator") { tr.lane[d]->set(si, tr.lane[d]->get(si) * 0.5f); locks(tr.pattern, static_cast<int>(d)); }
      for (int i = 0; i < engine::kScenes; ++i) if (e.scene_stored(i)) {
        auto& scene = e.scene(i);
        auto& devs = scene.devices[static_cast<size_t>(k)];
        for (size_t d = 0; d < devs.size(); ++d) if (devs[d].id == "resonator") { devs[d].s.v[static_cast<size_t>(si)] *= 0.5f; if (auto& p = scene.steps[static_cast<size_t>(k)]) locks(*p, static_cast<int>(d)); }
      }
    }
  }
  if (scenes_saved) e.set_playing_scene(playing);
  else { for (int k = 0; k < engine::kScenes; ++k) e.clear_scene(k); e.set_playing_scene(0); e.store_scene(0); }  // projects from before scenes were saved
  e.stock();
  if (!missing.empty() && error) *error = "WITHOUT " + missing + ": IT ISN'T ON THE CARD";
  return true;
}

}  // namespace magpie::files
