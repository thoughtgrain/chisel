#include "ui/speak.hpp"

#include <algorithm>
#include <cctype>

namespace magpie {

std::string in_words(const std::string& s) {
  static constexpr struct { const char* from; const char* to; } kWords[] = {
      {"PAGE −", "page back"}, {"PAGE +", "page on"}, {"OCT −", "octave down"}, {"OCT +", "octave up"}, {"+ ADD", "add"}, {"+ NEXT", "next"},
      {"SD CARD", "S D card"}, {"STRTCH", "stretch"}, {"TRANSNT", "transient"}, {"FORMNT", "formant"}, {"VIBRTO", "vibrato"}, {"NATURL", "natural"},
      {"PYTHAG", "pythagorean"}, {"SLNDRO", "slendro"}, {"HARM16", "harmonic 16"}, {"XFADE", "crossfade"}, {"APX", "A P X"}, {"RESO ", "resonance "}, {"COWBEL", "cowbell"}, {"KEYTRK", "key tracking"},
      {"△", " triangle "}, {"□", " square "}, {"⬡", " hexagon "}, {"○", " circle "}, {"−/+", " minus or plus "}, {"−", " minus "}, {" · ", ", "}, {"·", ", "}, {"→", " to "}, {"›", ", "}, {"—", " none "},
      {"×", " times "}, {"÷", " divided by "}, {"♯", " sharp "}, {"…", "..."}, {"S+", "shift and "},
      {"DSP ", "D S P "}, {"MIDI", "midi"}, {"FX", "F X"}, {"2ND", "second sound"}, {"EDO", "E D O"}, {"12-TET", "12 T E T"}, {"SMP REC", "sample record"}};
  // The drums, only as whole words: a value can be nothing but "BD".
  static constexpr struct { const char* from; const char* to; } kDrums[] = {{"BD", "kick"}, {"SD", "snare"}, {"HH C", "closed hat"}, {"HH O", "open hat"}, {"PERC", "percussion"}};
  const auto letter = [&](size_t i) { return i < s.size() && std::isalnum(static_cast<unsigned char>(s[i])); };
  std::string out;
  for (size_t i = 0; i < s.size();) {
    bool hit = false;
    if (s.compare(i, 7, "SD CARD") != 0 && !(i > 0 && letter(i - 1)))
      for (const auto& w : kDrums) if (const std::string_view f = w.from; s.compare(i, f.size(), f) == 0 && !letter(i + f.size())) { out += w.to; i += f.size(); hit = true; break; }
    if (hit) continue;
    for (const auto& w : kWords) {
      const std::string_view f = w.from;
      if (s.compare(i, f.size(), f) == 0) { out += w.to; i += f.size(); hit = true; break; }
    }
    if (hit) continue;
    const auto c = static_cast<unsigned char>(s[i]);
    if (c >= 32 && c < 127) out += static_cast<char>(c);
    ++i;  // anything else has no sound
  }
  // Capitals are for the screen: some voices spell them out. One letter on its own is its name.
  for (size_t i = 0; i < out.size();) {
    if (!std::isalpha(static_cast<unsigned char>(out[i]))) { ++i; continue; }
    size_t e = i;
    while (e < out.size() && std::isalpha(static_cast<unsigned char>(out[e]))) ++e;
    if (e - i > 1) for (size_t k = i; k < e; ++k) out[k] = static_cast<char>(std::tolower(static_cast<unsigned char>(out[k])));
    i = e;
  }
  std::string tidy;
  for (char ch : out) {
    if (ch == ' ' && (tidy.empty() || tidy.back() == ' ')) continue;
    if ((ch == ',' || ch == '.') && !tidy.empty() && tidy.back() == ' ') tidy.pop_back();
    if (ch == '.' && !tidy.empty() && tidy.back() == '.') continue;
    tidy += ch;
  }
  while (!tidy.empty() && (tidy.back() == ' ' || tidy.back() == ',')) tidy.pop_back();
  return tidy;
}

namespace {
bool nothing(const std::string& s) { return s.empty() || s == "—"; }
std::string cell_text(const screen::Cell& c) { return c.label.empty() ? "" : in_words(c.label) + " " + (nothing(c.value) ? "not used" : in_words(c.value)); }
bool list_like(const screen::Model& m) { return m.vis == screen::Model::Vis::List || m.vis == screen::Model::Vis::Song || m.vis == screen::Model::Vis::Name; }
std::string item_text(const screen::Model& m) {
  if (m.vis == screen::Model::Vis::Name) return (m.items.empty() ? "" : in_words(m.items[0]) + ", at ") + (m.notes.empty() ? "" : m.notes[0]);
  const auto i = static_cast<size_t>(std::clamp(m.index, 0, std::max(0, static_cast<int>(m.items.size()) - 1)));
  if (i >= m.items.size()) return "";
  std::string s = in_words(m.items[i]);
  if (i < m.notes.size() && !m.notes[i].empty()) s += ", " + in_words(m.notes[i]);
  if (i < m.flags.size() && (m.flags[i] & 2)) s += ", not enough D S P";
  return s + ", " + std::to_string(i + 1) + " of " + std::to_string(m.items.size());
}
std::string page_text(const std::string& p) {
  const auto slash = p.find('/');
  return slash == std::string::npos ? "" : "page " + p.substr(0, slash) + " of " + p.substr(slash + 1);
}
bool on_steps(const screen::Model& m) { return !list_like(m) && m.vis != screen::Model::Vis::Help && (m.view == "ALL STEPS" || m.view.rfind("STEP ", 0) == 0); }
std::string place(const screen::Model& m) {
  const bool list = m.vis == screen::Model::Vis::List || m.vis == screen::Model::Vis::Song || m.vis == screen::Model::Vis::Name;
  // Holding a step, or tapping one, retitles the screen without leaving it. It's still the steps.
  if (on_steps(m)) return std::to_string(m.track) + "|STEPS|" + m.page + "|" + std::to_string(m.b_on);
  return std::to_string(m.track) + "|" + m.view + "|" + m.device + "|" + (list ? "list" : m.page) + "|" + (m.vis == screen::Model::Vis::Help ? "help" : "");
}
}  // namespace

std::string Speaker::describe(const screen::Model& m, const std::string& extra) {
  std::string s;
  auto say = [&](const std::string& x) { if (!x.empty()) s += (s.empty() ? "" : " ") + x + (x.back() == '.' ? "" : "."); };
  if (m.track >= 0) say("Track " + std::to_string(m.track + 1));
  std::string head = in_words(m.view);
  if (!nothing(m.device) && m.device != m.view) head += ", " + in_words(m.device);
  if (m.b_on >= 0 && m.b_on < 3 && m.vis != screen::Model::Vis::List && (m.view.rfind("STEP ", 0) == 0 || m.view == "ALL STEPS")) head += ", " + in_words(m.b[static_cast<size_t>(m.b_on)]) + " tab";  // the title says what's on the step
  if (m.vis != screen::Model::Vis::List) if (const auto p = page_text(m.page); !p.empty()) head += ", " + p;
  say(head);
  if (list_like(m)) say(item_text(m));
  if (m.vis == screen::Model::Vis::Song) say(in_words(m.visual_big));
  if (m.vis == screen::Model::Vis::Help) for (const auto& i : m.items) say(in_words(i));
  if (m.vis == screen::Model::Vis::Text) { say(in_words(m.visual_big)); for (const auto& l : m.visual_lines) say(in_words(l)); }
  say(extra);
  for (int row = 0; row < 2; ++row) {
    std::string knobs;
    for (const auto& c : m.rows[static_cast<size_t>(row)]) if (const auto t = cell_text(c); !t.empty()) knobs += (knobs.empty() ? "" : ", ") + t;
    if (!knobs.empty()) say((row == 0 ? "Knobs: " : "With shift: ") + knobs);
  }
  std::string buttons;
  for (size_t i = 0; i < 3; ++i) if (!nothing(m.b[i])) buttons += (buttons.empty() ? "" : ", ") + std::to_string(i + 1) + " " + in_words(m.b[i]);
  if (!buttons.empty()) say("Buttons: " + buttons);
  if (m.rec) say("Recording");
  return s;
}

std::string Speaker::next(const screen::Model& m, const std::string& extra, bool playing, int64_t now, int64_t since_input) {
  std::vector<std::string> cells;
  for (const auto& row : m.rows) for (const auto& c : row) cells.push_back(cell_text(c));
  const std::string at = place(m), line = list_like(m) ? item_text(m) : m.vis == screen::Model::Vis::Help ? in_words((m.items.empty() ? "" : m.items.front()) + ". " + (m.items.size() > 1 ? m.items[1] : "")) : "";
  std::string say;
  bool wait = true;
  if (at != where_) {
    say = describe(m, extra);
    if (!m.overlay.empty() && m.overlay != overlay_) say = in_words(m.overlay) + ". " + say;
    wait = false;  // a new place: said at once, over whatever was being said
  } else if (playing != playing_) say = playing ? "playing" : "stopped";
  else if (line != line_) say = line;
  else if (extra != extra_) { say = extra; about_step_ = on_steps(m); }
  else if (about_step_ && !waiting_.empty()) {}  // "step 5, on" is what I did: the settings that came along with it aren't
  else if (!m.overlay.empty() && m.overlay != overlay_) say = in_words(m.overlay);
  else if (cells != cells_ && since_input < 1500) {
    for (size_t i = 0; i < cells.size() && i < cells_.size(); ++i) if (cells[i] != cells_[i] && !cells[i].empty()) say += (say.empty() ? "" : ", ") + cells[i];
  }
  playing_ = playing; where_ = at; line_ = line; extra_ = extra; overlay_ = m.overlay; cells_ = std::move(cells);
  if (!say.empty()) {
    waiting_ = say; since_ = now;
    if (!wait) { waiting_.clear(); about_step_ = false; return say; }
    return "";
  }
  if (!waiting_.empty() && now - since_ >= 220) { say.swap(waiting_); about_step_ = false; return say; }  // a knob or the encoder has come to rest
  return "";
}

}  // namespace magpie
