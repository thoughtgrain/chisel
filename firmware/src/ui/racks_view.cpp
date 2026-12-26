// CHAINS: two or three effects at once, set up to work together. SETS: what the twelve PAD FX pads do.
// The first line of CHAINS saves the effects you have as one of your own (preset_view.cpp writes the file).
// Both are lists to turn through and hear. A push keeps one, B1 goes back to what was there.
#include "engine/racks.hpp"

#include "ui/app.hpp"

namespace magpie {

void App::hear_list() {  // engine lock held: the list moved
  if (list_.mode == ListState::Mode::Main) hear_main();
  else if (list_.mode == ListState::Mode::Pads) hear_pads();
  else hear_preset();
}

/* ---------------------------------------------------------------- chains */

void App::open_chains() {  // engine lock held
  list_ = ListState{};
  list_.mode = ListState::Mode::Presets;
  list_.title = "CHAINS";
  auto line = [&](std::string name, std::string note, int flag) { list_.items.push_back(name); list_.ids.push_back(std::move(name)); list_.notes.push_back(std::move(note)); list_.flags.push_back(flag); };
  auto& tr = e_.track(t_);
  int own = 0;
  for (size_t i = 1; i < tr.lane.size(); ++i) if (!tr.bypass[i] && tr.lane[i]->spec().kind != params::DeviceKind::Source) own += tr.lane[i]->spec().cost;
  scan_chains();
  line(e_.fx_count(t_) ? "SAVE THIS CHAIN" : "NO EFFECTS", "", 0);
  if (e_.fx_count(t_)) list_.ids.back() = "+";
  for (const auto& c : own_chains_) {
    int cost = e_.project_cost() - own;
    for (const auto& d : c.fx) if (!d.bypass) cost += params::find(d.id)->cost;
    line(c.name, c.missing.empty() ? "YOURS" : "NEEDS " + c.missing, !c.missing.empty() || cost > params::kBudget ? 2 : 0);
  }
  for (int i = 0; i < engine::kChainCount; ++i) {
    int cost = e_.project_cost() - own, n = 0;
    for (const auto& fx : engine::kChains[i].fx) if (fx.id) { cost += params::find(fx.id)->cost; ++n; }
    line(engine::kChains[i].name, std::to_string(n) + " EFFECTS", cost > params::kBudget ? 2 : 0);
  }
  found_.clear();
  fx_add_ = false;
  preset_pos_ = 0;
  preset_was_ = std::make_shared<engine::SceneSound>(e_.sound_of(t_));
  preset_sends_ = tr.mix.send;
  chain_locks_ = std::make_shared<engine::Pattern>(tr.pattern);
  say("TURN TO HEAR THEM · PUSH KEEPS · B1 BACK", 1500);
}

void App::hear_chain() {  // engine lock held
  auto& tr = e_.track(t_);
  tr.pattern.locks = chain_locks_->locks;
  const auto i = static_cast<size_t>(list_.index);
  if (i == 0 || i >= list_.flags.size() || (list_.flags[i] & 2)) {
    e_.restore(*preset_was_);
    if (i && i < list_.flags.size()) { const bool gone = i <= own_chains_.size() && !own_chains_[i - 1].missing.empty(); say(gone ? own_chains_[i - 1].missing + " ISN'T ON THIS CARD" : "NOT ENOUGH DSP FOR THIS ONE", 1200); }
    return;
  }
  auto s = *preset_was_;
  const size_t first = tr.second() ? 2 : 1, had = s.devices.size();
  s.devices.resize(first);
  const size_t mine = own_chains_.size();
  if (i <= mine) for (const auto& d : own_chains_[i - 1].fx) if (s.devices.size() < static_cast<size_t>(params::kLaneMax)) s.devices.push_back(d);
  if (i > mine) for (const auto& fx : engine::kChains[i - 1 - mine].fx) {
    if (!fx.id) continue;
    engine::SceneDevice d;
    d.id = fx.id;
    engine::make_rack_fx(fx)->read(d.s);
    s.devices.push_back(std::move(d));
  }
  // What moved the effects that were here would only move something else in the new ones.
  for (auto& m : s.mods) for (auto& tg : m.targets) if (tg.pos >= static_cast<int>(first) && tg.pos != engine::kMixPos) tg = engine::ModTarget{};
  for (int k : {engine::kLeanEcho, engine::kLeanReverb, engine::kLeanDrive, engine::kLeanGrains}) s.lean[static_cast<size_t>(k)] = 0;
  for (size_t p = first; p < had; ++p) tr.pattern.replaced_pos(static_cast<int>(p));
  e_.restore(s);
  overlay_.clear();
  audition(700);
}

/* ---------------------------------------------------------------- what the PAD FX pads play */

void App::open_pads() {  // engine lock held
  list_ = ListState{};
  list_.mode = ListState::Mode::Pads;
  list_.title = "PAD FX SETS";
  for (int i = 0; i < engine::kPadSetCount; ++i) {
    list_.items.push_back(engine::kPadSets[i].name); list_.ids.push_back(engine::kPadSets[i].name); list_.notes.push_back(engine::kPadSets[i].note);
    list_.flags.push_back(i == e_.pad_set() ? 1 : 0);
  }
  list_.index = e_.pad_set();
  pads_was_ = std::make_shared<PadsWas>(PadsWas{e_.pad_set(), e_.macros()});
  say("TURN TO HEAR THEM · HOLD PADS TO PLAY · PUSH KEEPS", 1800);
}

void App::hear_pads() { pads_want_ = list_.index; pads_back_ = false; pads_demo_ = true; }

void App::end_pads(bool keep) {  // engine lock held
  if (!pads_was_) return;
  if (keep) { pads_was_.reset(); return; }
  pads_want_ = pads_was_->set; pads_back_ = true; pads_demo_ = false;
}

// A set's effects take longer to make than the audio can wait, so they're made here, before the lock.
void App::run_pads() {
  if (demo_ >= 0 && now_ >= demo_until_) {
    auto g = e_.lock();
    if (!perform_on_[static_cast<size_t>(demo_)]) e_.macros()[static_cast<size_t>(demo_)].value = 0;
    demo_ = -1;
  }
  if (pads_want_ < 0) return;
  engine::Engine::PadRack rack;
  if (pads_want_ != e_.pad_set()) rack = engine::Engine::make_pads(pads_want_);
  else rack.set = -1;
  pads_want_ = -1;
  auto g = e_.lock();
  if (rack.set >= 0) e_.swap_pads(rack);
  if (pads_back_ && pads_was_) {  // with the amounts they had
    for (size_t m = 0; m < pads_was_->macros.size(); ++m) for (size_t k = 0; k < 4; ++k) e_.macros()[m].targets[k].amount = pads_was_->macros[m].targets[k].amount;
    pads_was_.reset();
    pads_back_ = false;
  }
  if (!pads_demo_) return;
  pads_demo_ = false;
  for (const auto& m : e_.macros()) if (m.value > 0) return;  // I'm holding one: that's what I hear it on
  demo_ = macro_sel_;
  demo_until_ = now_ + 700;
  e_.macros()[static_cast<size_t>(demo_)].value = 0.85f;
  audition(500);
}

}  // namespace magpie
