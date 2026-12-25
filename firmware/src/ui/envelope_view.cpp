// ENVELOPE: the page every engine that plays notes has, in the same place on each.
//
//   ENVELOPE  ATTACK   DECAY      which kind, then its own times
//   SUSTAIN   RELEASE  (one more)
//
// Behind the line is the sound itself, faint, and inside it what the envelope leaves of it.
// SAMPLER's is its sample from START, on the envelope's own clock. A synth's is what the engine
// makes with these settings: a second copy of it plays a note into the picture, never into the
// speakers, and never while the audio thread waits.
#include <algorithm>
#include <cmath>

#include "ui/app.hpp"

namespace magpie {

int App::envelope_page(const dsp::Device* d) const {
  dsp::Device::Shape s;
  if (!d || !d->envelope(&s)) return -1;
  const auto l = plist(d);
  for (size_t i = 0; i < l.size(); ++i) if (l[i] >= 0 && d->spec().params[l[i]].slot == params::kEnvelopePage) return static_cast<int>(i) / kPerPage;
  return -1;
}
bool App::on_envelope(const dsp::Device* d) const { return d && std::min(page(d), dev_pages(d) - 1) == envelope_page(d); }
void App::open_envelope() {
  if (view_ != View::Sound) set_view(View::Sound);
  auto g = e_.lock();
  panel_ = Panel::None;
  auto* d = dev();
  const int p = envelope_page(d);
  if (p < 0) { say(d->id() == "empty" ? "ENVELOPE: PICK A SOUND FIRST" : std::string(d->spec().name) + (d->id() == "strike" ? ": EACH DRUM HAS ITS OWN DECAY" : " PLAYS A LOOP: NO ENVELOPE"), 1800); return; }
  page_[page_key(d)] = p;
  for (auto& k : knob_) k = Pickup{};
}
// Off the engine's lock except to copy the settings, and only when one of them changed.
void App::draw_wave() {
  if ((view_ != View::Sound && view_ != View::Effects) || list_.mode != ListState::Mode::None || panel_ != Panel::None) return;
  std::vector<float> key;
  std::string id;
  dsp::SamplePtr smp;
  dsp::BundlePtr set;
  float secs = 1, start = 0, length = 1, pitch = 0;
  bool loop = false;
  {
    auto g = e_.lock();
    auto* d = dev();
    if (!on_envelope(d)) return;
    id = d->id();
    set = d->bundle();
    const auto& sp = d->spec();
    for (int i = 0; i < sp.count; ++i) {
      const int at = sp.params[i].slot - params::kEnvelopePage;
      key.push_back(!d->uses_sample() && at >= 0 && at < 5 ? 0.0f : d->get(i));  // the envelope itself doesn't change a synth's wave
    }
    if (d->uses_sample()) {
      smp = d->sample();
      dsp::Visual v;
      d->envelope_visual(v);
      secs = v.mark[1];
      auto real = [&](const char* label, float other) { const int i = params::param_index(sp, label); return i < 0 ? other : params::to_real(sp.params[i], d->get(i)); };
      start = real("START", 0); length = real("LENGTH", 100) * 0.01f; pitch = real("PITCH", 0); loop = real("LOOP", 0) > 0.5f;
    }
  }
  if (id == behind_id_ && key == behind_key_ && (smp ? static_cast<const void*>(smp.get()) : set.get()) == behind_of_) return;
  behind_id_ = id; behind_key_ = key; behind_of_ = smp ? static_cast<const void*>(smp.get()) : set.get();
  behind_lo_.fill(0); behind_hi_.fill(0);
  const auto bins = behind_lo_.size();
  if (smp) {
    const double frames = static_cast<double>(smp->frames()), from = static_cast<double>(start) * frames;
    const double span = std::max(64.0, std::min(frames - from, frames * static_cast<double>(length)));
    const double each = static_cast<double>(secs) * dsp::kSr * std::exp2(static_cast<double>(pitch) / 12) / static_cast<double>(bins);
    for (size_t b = 0; b < bins; ++b) {
      constexpr int kLooks = 48;
      for (int k = 0; k < kLooks; ++k) {
        double at = (static_cast<double>(b) + static_cast<double>(k) / kLooks) * each;
        if (at >= span) { if (!loop) break; at = std::fmod(at, span); }
        const auto i = static_cast<size_t>(from + at);
        if (i >= smp->frames()) break;
        const float x = (smp->l[i] + smp->r[i]) * 0.5f;
        behind_lo_[b] = std::min(behind_lo_[b], x); behind_hi_[b] = std::max(behind_hi_[b], x);
      }
    }
  } else {
    auto copy = dsp::make_device(id);
    if (!copy || copy->uses_sample()) return;
    copy->touch = {};
    if (set) copy->set_bundle(set);
    const auto& sp = copy->spec();
    for (int i = 0; i < sp.count && i < static_cast<int>(key.size()); ++i) copy->set(i, key[static_cast<size_t>(i)]);
    auto put = [&](const char* label, float real) { const int i = params::param_index(sp, label); if (i >= 0) copy->set(i, params::to_norm(sp.params[i], real)); };
    put("ENVELOPE", dsp::Env::Asr); put("ATTACK", 0); put("DECAY", 2000); put("SUSTAIN", 100); put("RELEASE", 1000); put("LEVEL", 0);
    copy->note_on(0, 1.0f);
    dsp::Ctx c;
    std::array<float, dsp::kBlock> l{}, r{};
    constexpr size_t kPer = 16;
    size_t n = 0;
    for (int block = 0; block < 90 && n < bins * kPer; ++block) {
      l.fill(0); r.fill(0);
      copy->process(l.data(), r.data(), dsp::kBlock, c);
      if (block < 6) continue;  // past the first few milliseconds
      float loud = 0;
      for (float x : l) loud = std::max(loud, std::fabs(x));
      if (n == 0 && loud < 0.002f && block < 60) continue;  // a slow start of its own: wait for it
      for (float x : l) {
        if (n >= bins * kPer) break;
        const size_t b = n++ / kPer;
        behind_lo_[b] = std::min(behind_lo_[b], x); behind_hi_[b] = std::max(behind_hi_[b], x);
      }
    }
  }
  float top = 1e-4f;
  for (size_t b = 0; b < bins; ++b) top = std::max(top, std::max(behind_hi_[b], -behind_lo_[b]));
  for (size_t b = 0; b < bins; ++b) { behind_lo_[b] /= top; behind_hi_[b] /= top; }
}

void App::envelope_picture(screen::Model& m) {  // engine lock held
  auto* d = dev();
  m.dv = dsp::Visual{};
  d->envelope_visual(m.dv);
  if (behind_id_ == d->id()) { m.dv.wave = behind_hi_; m.dv.under = behind_lo_; }
}

}  // namespace magpie
