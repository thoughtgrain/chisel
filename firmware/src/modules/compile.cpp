// From text to operations: a line at a time, an expression at a time.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>

#include "modules/module.hpp"

namespace magpie::modules {

namespace {

std::string upper(std::string s) { for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); return s; }
std::string lower(std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
std::string trim(std::string s) {
  const auto a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

struct Function { const char* name; Op op; int least, most; const char* takes; };
constexpr Function kFunctions[] = {
    {"sine", Op::Sine, 1, 1, "SINE(HZ)"}, {"wheel", Op::Wheel, 1, 1, "WHEEL(HZ)"}, {"saw", Op::Saw, 1, 1, "SAW(HZ)"}, {"square", Op::Square, 1, 2, "SQUARE(HZ, WIDTH)"},
    {"triangle", Op::Triangle, 1, 1, "TRIANGLE(HZ)"}, {"ramp", Op::Ramp, 1, 1, "RAMP(HZ)"}, {"noise", Op::Noise, 0, 0, "NOISE()"}, {"random", Op::Random, 0, 0, "RANDOM()"},
    {"envelope", Op::Envelope, 4, 4, "ENVELOPE(ATTACK, DECAY, SUSTAIN, RELEASE)"},
    {"play", Op::Play, 2, 4, "PLAY(SAMPLE, HZ, START, LOOP)"}, {"play_left", Op::Play, 2, 4, "PLAY_LEFT(SAMPLE, HZ, START, LOOP)"}, {"play_right", Op::Play, 2, 4, "PLAY_RIGHT(SAMPLE, HZ, START, LOOP)"},
    {"read", Op::Read, 2, 2, "READ(SAMPLE, PLACE)"}, {"length", Op::Length, 1, 1, "LENGTH(SAMPLE)"},
    {"lowpass", Op::Lowpass, 2, 3, "LOWPASS(SOUND, HZ, RESONANCE)"}, {"highpass", Op::Highpass, 2, 3, "HIGHPASS(SOUND, HZ, RESONANCE)"}, {"bandpass", Op::Bandpass, 2, 3, "BANDPASS(SOUND, HZ, RESONANCE)"},
    {"delay", Op::Delay, 2, 3, "DELAY(SOUND, SECONDS, REPEATS)"}, {"smooth", Op::Smooth, 2, 2, "SMOOTH(VALUE, MS)"}, {"hold", Op::Hold, 2, 2, "HOLD(VALUE, HZ)"},
    {"soft", Op::Soft, 1, 1, "SOFT(SOUND)"}, {"hard", Op::Hard, 1, 1, "HARD(SOUND)"}, {"fold", Op::Fold, 1, 1, "FOLD(SOUND)"}, {"crush", Op::Crush, 2, 2, "CRUSH(SOUND, BITS)"},
    {"glitch", Op::Glitch, 2, 2, "GLITCH(SOUND, AMOUNT)"}, {"reverb", Op::Reverb, 2, 2, "REVERB(SOUND, SECONDS)"},
    {"mix", Op::Mix, 3, 3, "MIX(A, B, AMOUNT)"}, {"abs", Op::Abs, 1, 1, "ABS(X)"}, {"sqrt", Op::Sqrt, 1, 1, "SQRT(X)"}, {"floor", Op::Floor, 1, 1, "FLOOR(X)"}, {"round", Op::Round, 1, 1, "ROUND(X)"},
    {"min", Op::Min, 2, 2, "MIN(A, B)"}, {"max", Op::Max, 2, 2, "MAX(A, B)"}, {"limit", Op::Limit, 3, 3, "LIMIT(X, LOWEST, HIGHEST)"}, {"sin", Op::SinOf, 1, 1, "SIN(X)"},
    {"semitones", Op::Semitones, 1, 1, "SEMITONES(X)"}, {"decibels", Op::Decibels, 1, 1, "DECIBELS(X)"}, {"if", Op::If, 3, 3, "IF(QUESTION, YES, NO)"}, {"pick", Op::Pick, 3, 9, "PICK(CHOICE, FIRST, SECOND...)"},
};
constexpr float kNatural = 130.8128f;  // pad 1 with ROOT on C: the speed a sample was recorded at
constexpr const char* kSynthGiven[] = {"note", "hit", "press", "held", "age", "keys"};
constexpr const char* kDrumGiven[] = {"hit", "press", "held", "age", "tune", "decay", "tone", "snap"};  // the last four are the drum's own knobs
constexpr const char* kEffectGiven[] = {"in"};
constexpr const char* kGiven[] = {"time", "tempo", "beat", "left", "right"};

// how many letters would have to change
int distance(const std::string& a, const std::string& b) {
  std::vector<int> row(b.size() + 1);
  for (size_t j = 0; j <= b.size(); ++j) row[j] = static_cast<int>(j);
  for (size_t i = 1; i <= a.size(); ++i) {
    int diag = row[0];
    row[0] = static_cast<int>(i);
    for (size_t j = 1; j <= b.size(); ++j) {
      const int up = row[j];
      row[j] = std::min({row[j] + 1, row[j - 1] + 1, diag + (a[i - 1] == b[j - 1] ? 0 : 1)});
      diag = up;
    }
  }
  return row[b.size()];
}

class Compiler {
 public:
  Compiler(Module& m, Problem& p) : m_(m), problem_(p) {}

  bool line(const std::string& raw, int number) {
    line_ = number;
    std::string s = raw.substr(0, raw.find('#'));
    s = trim(s);
    if (s.empty()) return true;
    // an assignment, or a line that begins with one of the words below
    const auto eq = find_equals(s);
    const auto sp = s.find_first_of(" \t");
    const std::string first = lower(s.substr(0, sp)), rest = sp == std::string::npos ? "" : trim(s.substr(sp));
    if (eq == std::string::npos) {
      if (first == "name") { if (rest.empty()) return fail("NAME NEEDS A NAME AFTER IT"); name_ = upper(rest).substr(0, 12); return true; }
      if (first == "by") { m_.author = rest; return true; }
      if (first == "about") { m_.about = rest; return true; }
      if (m_.drum && (first == "voices" || first == "knob" || first == "choice" || first == "sample" || first == "picture"))
        return fail(first == "voices" ? "A DRUM IS ONE VOICE: LEAVE VOICES OUT" : first == "sample" ? "A DRUM CAN BE A SAMPLE ON ITS OWN: SAMPLE SELECT" : first == "picture" ? "A DRUM HAS STRIKE'S PICTURE" : "A DRUM'S KNOBS ARE TUNE, DECAY, TONE AND SNAP: USE THEM BY NAME");
      if (m_.drum && first == "set") {  // where its knobs begin
        const auto& st = *params::find("strike");
        const auto cut = rest.find_last_of(" \t");
        const std::string l = cut == std::string::npos ? "" : upper(trim(rest.substr(0, cut)));
        const int i = params::param_index(st, l);
        char* end = nullptr;
        const std::string num = cut == std::string::npos ? "" : trim(rest.substr(cut));
        const float v = std::strtof(num.c_str(), &end);
        if (i < 2 || i > 7 || num.empty() || *end) return fail("I EXPECTED SOMETHING LIKE: SET DECAY 120");
        m_.starts.push_back({l, v});
        return true;
      }
      if (first == "voices") {
        if (!m_.synth) return fail("VOICES IS FOR SYNTHS (.SYN)");
        m_.voices = std::atoi(rest.c_str());
        if (m_.voices < 1 || m_.voices > 8) return fail("VOICES GOES FROM 1 TO 8");
        return true;
      }
      if (first == "knob") return knob(rest);
      if (first == "choice") return choice(rest);
      if (first == "sample") return sample(rest);
      if (first == "picture") {  // read last, so it can draw anything in the file wherever it's written
        if (rest.empty()) return fail("A PICTURE NEEDS SOMETHING TO DRAW: PICTURE OUT");
        if (pictures_.size() >= 8) return fail("8 PICTURE LINES IS THE MOST THERE CAN BE");
        pictures_.push_back({number, lower(rest)});
        return true;
      }
      return fail("I EXPECTED SOMETHING LIKE: OUT = ..." + suggest(first, {"name", "by", "about", "voices", "knob", "choice", "sample", "picture"}));
    }
    const std::string to = lower(trim(s.substr(0, eq)));
    if (!is_name(to)) return fail("A NAME CAN ONLY HAVE LETTERS, NUMBERS AND _");
    if (knobs_.count(to)) return fail(upper(to) + " IS A KNOB: PICK ANOTHER NAME");
    if (samples_.count(to)) return fail(upper(to) + " IS A SAMPLE: PICK ANOTHER NAME");
    if (m_.drum && (to == "left" || to == "right")) return fail("A DRUM IS ONE SOUND: ADD A LINE THAT BEGINS OUT =");
    if (is_given(to) && to != "left" && to != "right") return fail(upper(to) + " IS GIVEN TO YOU: PICK ANOTHER NAME");
    text_ = s.substr(eq + 1); at_ = 0;
    if (trim(text_).empty()) return fail("THERE'S NOTHING AFTER THE =");
    const int v = expression();
    if (v < 0) return false;
    skip();
    if (at_ < text_.size()) return fail(std::string("I DIDN'T EXPECT ") + upper(text_.substr(at_, 8)) + " HERE");
    names_[to] = v;
    written_.push_back(to);
    return true;
  }

  // Names that are assigned somewhere, collected first, so using one early can be told from a slip.
  void expect(const std::string& raw) {
    std::string s = raw.substr(0, raw.find('#'));
    if (const auto eq = find_equals(s); eq != std::string::npos) later_.push_back(lower(trim(s.substr(0, eq))));
  }

  bool finish() {
    line_ = 0;
    auto wrote = [&](const char* n) { return std::find(written_.begin(), written_.end(), n) != written_.end(); };
    const bool out = wrote("out"), left = wrote("left"), right = wrote("right");
    if (!out && !left && !right) return fail("NOTHING COMES OUT: ADD A LINE THAT BEGINS OUT =");
    if (left != right && !out) return fail(left ? "THERE'S A LEFT BUT NO RIGHT" : "THERE'S A RIGHT BUT NO LEFT");
    m_.stereo = left || right || m_.given.left >= 0 || m_.given.right >= 0;
    if (out) m_.out = names_["out"];
    if (left && right) { m_.left = names_["left"]; m_.right = names_["right"]; }
    for (auto& [name, slot] : early_) m_.loops.push_back({slot, names_[name]});
    for (const auto& [n, text] : pictures_) { line_ = n; if (!picture(text)) return false; }
    line_ = 0;
    mark_steady();
    spec();
    return true;
  }

 private:
  Module& m_;
  Problem& problem_;
  int line_ = 0;
  std::string text_, name_;
  size_t at_ = 0;
  std::map<std::string, int> names_, knobs_, early_, samples_;
  std::map<float, int> numbers_;
  std::vector<std::string> written_, later_;
  std::vector<std::pair<int, std::string>> pictures_;
  int x_ = -1;  // while a picture is read: X, from 0 to 1 across the screen
  bool drawing_ = false;

  bool fail(std::string s) {
    if (problem_.text.empty()) { problem_.line = line_; problem_.text = std::move(s); }
    return false;
  }
  int bad(std::string s) { fail(std::move(s)); return -1; }

  static size_t find_equals(const std::string& s) {  // an = that isn't part of ==, <= or >=
    for (size_t i = 0; i < s.size(); ++i)
      if (s[i] == '=') {
        if (i + 1 < s.size() && s[i + 1] == '=') { ++i; continue; }
        if (i > 0 && (s[i - 1] == '<' || s[i - 1] == '>' || s[i - 1] == '!')) continue;
        return i;
      }
    return std::string::npos;
  }
  static bool is_name(const std::string& s) {
    if (s.empty() || !(std::isalpha(static_cast<unsigned char>(s[0])) || s[0] == '_')) return false;
    return std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; });
  }
  static bool is_function(const std::string& s) { for (const auto& f : kFunctions) if (s == f.name) return true; return false; }
  bool is_given(const std::string& s) const {
    for (const char* g : kGiven) if (s == g) return true;
    if (m_.drum) { for (const char* g : kDrumGiven) if (s == g) return true; }
    else if (m_.synth) { for (const char* g : kSynthGiven) if (s == g) return true; }
    else for (const char* g : kEffectGiven) if (s == g) return true;
    return s == "pi";
  }
  static std::string suggest(const std::string& word, const std::vector<std::string>& known) {
    std::string best;
    int d = 3;
    for (const auto& k : known) if (const int x = distance(word, k); x < d && x < static_cast<int>(k.size())) { d = x; best = k; }
    if (best.empty())
      for (const auto& k : known) if (k.size() >= 3 && (word.rfind(k, 0) == 0 || (word.size() >= 3 && k.rfind(word, 0) == 0))) { best = k; break; }
    return best.empty() ? "" : " · DID YOU MEAN " + upper(best) + "?";
  }

  /* knobs */

  const char* keep(std::string s) { m_.words.push_back(std::move(s)); return m_.words.back().c_str(); }

  bool label(const std::string& raw, std::string* out) {
    std::string l = upper(trim(raw));
    if (l.empty()) return fail("THIS KNOB NEEDS A NAME");
    if (l.size() > 8) return fail(l + " IS TOO LONG: 8 LETTERS AT MOST");
    std::string n = lower(l);
    std::replace(n.begin(), n.end(), ' ', '_');
    if (!is_name(n)) return fail("A KNOB'S NAME CAN ONLY HAVE LETTERS, NUMBERS AND SPACES");
    if (is_given(n) || n == "out") return fail(l + " MEANS SOMETHING ALREADY: PICK ANOTHER NAME");
    if (knobs_.count(n)) return fail("THERE ARE TWO KNOBS CALLED " + l);
    if (samples_.count(n)) return fail(l + " IS A SAMPLE: PICK ANOTHER NAME");
    if (static_cast<int>(m_.params.size()) >= kOwnKnobs) return fail(std::to_string(kOwnKnobs) + " KNOBS IS THE MOST THERE CAN BE");
    const int slot = m_.slots++;
    knobs_[n] = slot;
    names_[n] = slot;
    m_.knob_slot.push_back(slot);
    *out = l;
    return true;
  }

  // SAMPLE BODY: a place for a sound from the card. As many as you like.
  // SAMPLE BODY FROM KEYS/PIANO.WAV: the same, with that one in it to begin with.
  bool sample(const std::string& all) {
    std::string rest = all, from;
    if (const auto at = lower(all).find(" from "); at != std::string::npos) {
      rest = all.substr(0, at); from = trim(all.substr(at + 6));
      if (lower(from).size() < 5 || !lower(from).ends_with(".wav")) return fail("FROM NEEDS A .WAV IN MAGPIE/SAMPLES");
      if (from.find("..") != std::string::npos || from[0] == '/') return fail("FROM STARTS IN MAGPIE/SAMPLES: KEYS/PIANO.WAV");
    }
    const std::string l = upper(trim(rest));
    std::string n = lower(l);
    std::replace(n.begin(), n.end(), ' ', '_');
    if (l.empty()) return fail("A SAMPLE NEEDS A NAME: SAMPLE BODY");
    if (l.size() > 8) return fail(l + " IS TOO LONG: 8 LETTERS AT MOST");
    if (!is_name(n)) return fail("A SAMPLE'S NAME CAN ONLY HAVE LETTERS, NUMBERS AND SPACES");
    if (is_given(n) || is_function(n) || n == "out") return fail(l + " MEANS SOMETHING ALREADY: PICK ANOTHER NAME");
    if (samples_.count(n)) return fail("THERE ARE TWO SAMPLES CALLED " + l);
    if (names_.count(n)) return fail(l + " IS USED ALREADY: PICK ANOTHER NAME");
    samples_[n] = static_cast<int>(m_.samples.size());
    m_.samples.push_back(l);
    m_.samples_from.push_back(from);
    return true;
  }

  bool knob(const std::string& rest) {
    // LABEL  low to high  [start value]  [unit]
    std::vector<std::string> w;
    for (size_t i = 0; i < rest.size();) {
      const auto a = rest.find_first_not_of(" \t", i);
      if (a == std::string::npos) break;
      const auto b = std::min(rest.find_first_of(" \t", a), rest.size());
      w.push_back(lower(rest.substr(a, b - a)));
      i = b;
    }
    const char* how = "A KNOB LOOKS LIKE: KNOB TONE 0 TO 100 START 50";
    size_t k = 0;
    std::string l;
    auto number = [](const std::string& s, float* v) { char* end = nullptr; *v = std::strtof(s.c_str(), &end); return !s.empty() && end == s.c_str() + s.size() && std::isfinite(*v); };
    float lo = 0, hi = 0, start = 0;
    while (k < w.size() && !number(w[k], &lo)) l += (l.empty() ? "" : " ") + w[k++];
    if (k + 2 >= w.size() + 0 || k >= w.size() || w[k + 1] != "to" || !number(w[k + 2], &hi)) return fail(how);
    k += 3;
    if (hi <= lo) return fail("THE SECOND NUMBER HAS TO BE THE BIGGER ONE");
    start = lo;
    if (k + 1 < w.size() && w[k] == "start") { if (!number(w[k + 1], &start)) return fail(how); k += 2; }
    if (start < lo || start > hi) return fail("START ISN'T BETWEEN THE TWO NUMBERS");
    const std::string unit = k < w.size() ? w[k++] : "";
    if (k < w.size()) return fail(how);
    params::Unit u = hi - lo > 20 ? (lo < 0 ? params::Unit::Bip : params::Unit::Pct) : params::Unit::Dec2;
    if (unit == "hz") u = lo > 0 ? params::Unit::Hz : params::Unit::Dec1;
    else if (unit == "ms") u = params::Unit::Ms;
    else if (unit == "seconds" || unit == "s") u = params::Unit::Dec2;
    else if (unit == "semitones") u = params::Unit::Semi;
    else if (unit == "db") u = params::Unit::Db;
    else if (unit == "whole") u = params::Unit::Int;
    else if (!unit.empty() && unit != "%") return fail("I DON'T KNOW " + upper(unit) + ": HZ, MS, SECONDS, SEMITONES, DB, WHOLE OR %");
    if (u == params::Unit::Ms && lo < 0) return fail("MS CAN'T GO BELOW 0");
    std::string shown;
    if (!label(l, &shown)) return false;
    m_.params.push_back({keep(shown), u, lo, hi, start, nullptr, 0, static_cast<int>(m_.params.size())});
    return true;
  }

  bool choice(const std::string& all) {
    // LABEL one, two, three  [start two]
    std::string rest = all, first;
    if (const auto last = lower(all).rfind(" start "); last != std::string::npos && last > all.rfind(',')) { first = upper(trim(all.substr(last + 7))).substr(0, 6); rest = trim(all.substr(0, last)); }
    const auto comma = rest.find(',');
    if (comma == std::string::npos) return fail("A CHOICE LOOKS LIKE: CHOICE SHAPE SOFT, HARD, WILD");
    std::string head = trim(rest.substr(0, comma));
    const auto sp = head.find_last_of(" \t");
    if (sp == std::string::npos) return fail("A CHOICE LOOKS LIKE: CHOICE SHAPE SOFT, HARD, WILD");
    std::string shown;
    if (!label(head.substr(0, sp), &shown)) return false;
    std::vector<const char*> names = {keep(upper(trim(head.substr(sp))).substr(0, 6))};
    for (size_t i = comma + 1; i <= rest.size();) {
      const auto e = std::min(rest.find(',', i), rest.size());
      const std::string n = upper(trim(rest.substr(i, e - i))).substr(0, 6);
      if (n.empty()) return fail("THERE'S A COMMA WITH NOTHING AFTER IT");
      names.push_back(keep(n));
      i = e + 1;
    }
    m_.lists.push_back(names);
    const int n = static_cast<int>(names.size());
    int begin = 0;
    if (!first.empty()) {
      begin = -1;
      for (int k = 0; k < n; ++k) if (first == names[static_cast<size_t>(k)]) begin = k;
      if (begin < 0) return fail("START ISN'T ONE OF THE CHOICES: " + first);
    }
    m_.params.push_back({keep(shown), params::Unit::Enum, 0, static_cast<float>(n - 1), static_cast<float>(begin), m_.lists.back().data(), n, static_cast<int>(m_.params.size())});
    return true;
  }

  /* pictures */

  static bool a_number(const std::string& s, float* v) { char* end = nullptr; *v = std::strtof(s.c_str(), &end); return !s.empty() && end == s.c_str() + s.size() && std::isfinite(*v); }
  static std::vector<std::string> split(const std::string& s) {
    std::vector<std::string> w;
    for (size_t i = 0; (i = s.find_first_not_of(" \t", i)) != std::string::npos;) { const auto e = std::min(s.find_first_of(" \t", i), s.size()); w.push_back(s.substr(i, e - i)); i = e; }
    return w;
  }
  // Takes "WORD ..." off the end, when what follows it reads as it should; a name of your own that's the same word is left alone.
  static bool tail(std::string& s, const std::string& word, std::vector<std::string>& after, bool (*reads)(const std::vector<std::string>&)) {
    const std::string look = " " + word + " ";
    const auto p = s.rfind(look);
    if (p == std::string::npos || trim(s.substr(0, p)).empty()) return false;
    after = split(s.substr(p + look.size()));
    if (!reads(after)) return false;
    s = trim(s.substr(0, p));
    return true;
  }
  int drawn(const std::string& s) {  // a sum, on its own
    text_ = s; at_ = 0;
    const int v = expression();
    if (v < 0) return -1;
    skip();
    if (at_ < text_.size() && text_[at_] != ',') return bad(std::string("I DIDN'T EXPECT ") + upper(text_.substr(at_, 8)) + " HERE");
    return v;
  }

  bool picture(std::string s) {
    Picture p;
    for (;;) {  // LEFT, RIGHT and DIM, when there's more after them that isn't part of a sum
      const auto w = split(s);
      if (w.size() < 2 || !(std::isalpha(static_cast<unsigned char>(w[1][0])) || w[1][0] == '(' || w[1][0] == '_' || w[1][0] == '-')) break;
      if (w[1][0] == '-' && w[1].size() == 1) break;
      if (w[1] == "across" || w[1] == "over" || w[1] == "height" || w[1] == "and" || w[1] == "or") break;
      if (w[0] == "left") p.half = 1; else if (w[0] == "right") p.half = 2; else if (w[0] == "dim") p.dim = true; else break;
      s = trim(s.substr(w[0].size()));
    }
    const auto sp = s.find_first_of(" \t");
    const std::string kind = s.substr(0, sp), rest = sp == std::string::npos ? "" : trim(s.substr(sp));
    using K = Picture::Kind;
    if (!rest.empty() && !names_.count(kind)) {
      if (kind == "line") p.kind = K::Line; else if (kind == "stack") p.kind = K::Stack; else if (kind == "dot") p.kind = K::Dot; else if (kind == "bar") p.kind = K::Bar; else if (kind == "sample") p.kind = K::Sample;
      if (p.kind != K::Trace || kind == "trace") s = rest;
    }
    if (p.kind == K::Sample) {
      const auto it = samples_.find(s);
      if (it == samples_.end()) return fail("THERE'S NO SAMPLE CALLED " + upper(s).substr(0, 14));
      p.sample = it->second;
      m_.pictures.push_back(std::move(p));
      return true;
    }
    if (p.kind == K::Bar) { p.low = 0; }
    if (p.kind == K::Dot) { p.low = 0; }
    std::vector<std::string> w;
    if (tail(s, "height", w, [](const std::vector<std::string>& a) { float v; return a.size() == 3 && a[1] == "to" && a_number(a[0], &v) && a_number(a[2], &v); })) {
      a_number(w[0], &p.low); a_number(w[2], &p.high);
      if (p.high <= p.low) return fail("THE SECOND NUMBER HAS TO BE THE BIGGER ONE");
    }
    std::string over;
    if (p.kind == K::Trace && tail(s, "over", w, [](const std::vector<std::string>& a) { float v; return (a.size() == 1 || (a.size() == 2 && (a[1] == "seconds" || a[1] == "second" || a[1] == "ms"))) && a_number(a[0], &v); })) {
      a_number(w[0], &p.seconds);
      if (w.size() == 2 && w[1] == "ms") p.seconds /= 1000;
      if (p.seconds < 0.003f || p.seconds > 30) return fail("OVER GOES FROM 3 MS TO 30 SECONDS");
    }
    constexpr auto name_and_range = [](const std::vector<std::string>& a) { float v; return (a.size() == 1 && is_name(a[0])) || (a.size() == 4 && is_name(a[0]) && a[2] == "to" && a_number(a[1], &v) && a_number(a[3], &v)); };
    if (p.kind == K::Stack) {
      if (!tail(s, "through", w, name_and_range)) return fail("A STACK LOOKS LIKE: PICTURE STACK WAVE ACROSS A THROUGH MS 0 TO 900");
      const auto it = names_.find(w[0]);
      if (it == names_.end()) return fail("I DON'T KNOW " + upper(w[0]).substr(0, 14) + " TO GO THROUGH");
      p.through = it->second;
      if (w.size() == 4) { a_number(w[1], &p.front); a_number(w[3], &p.back); }
    }
    if ((p.kind == K::Line || p.kind == K::Stack) && tail(s, "across", w, name_and_range)) {
      over = w[0];
      if (w.size() == 4) { a_number(w[1], &p.from); a_number(w[3], &p.to); }
    }
    if (p.kind == K::Trace) {  // part of what the sound works out, so it can be followed as it goes
      p.value = drawn(s);
      if (p.value >= 0 && at_ < text_.size()) return fail("JUST ONE THING TO DRAW, OR: PICTURE DOT ACROSS, UP");
      if (p.value < 0) return false;
      m_.pictures.push_back(std::move(p));
      return true;
    }
    // The rest are worked out when they're drawn, so what they need is kept apart from the sound's own operations.
    if (!over.empty()) {
      const auto it = names_.find(over);
      if (it == names_.end()) return fail("I DON'T KNOW " + upper(over).substr(0, 14) + " TO GO ACROSS");
      p.across = it->second;
    } else p.across = x_ = m_.slots++;
    const size_t sound = m_.nodes.size();
    drawing_ = over.empty();
    p.value = drawn(s);
    if (p.value >= 0 && p.kind == K::Dot) {
      if (at_ >= text_.size()) { drawing_ = false; return fail("A DOT NEEDS TWO: PICTURE DOT ACROSS, UP"); }
      p.up = drawn(text_.substr(at_ + 1));
    }
    drawing_ = false;
    if (p.value < 0 || (p.kind == K::Dot && p.up < 0)) return false;
    if (at_ < text_.size()) return fail("THERE'S ONE THING TOO MANY HERE");
    // whatever comes from what we're going across, in the order the file does it
    std::vector<bool> moves(static_cast<size_t>(m_.slots), false), needs(static_cast<size_t>(m_.slots), false);
    moves[static_cast<size_t>(p.across)] = true;
    if (p.through >= 0) moves[static_cast<size_t>(p.through)] = true;
    for (const auto& n : m_.nodes) if (n.out != p.across && n.out != p.through) for (int i : n.in) if (moves[static_cast<size_t>(i)]) moves[static_cast<size_t>(n.out)] = true;
    needs[static_cast<size_t>(p.value)] = true;
    if (p.up >= 0) needs[static_cast<size_t>(p.up)] = true;
    for (size_t k = m_.nodes.size(); k-- > 0;) {
      const auto& n = m_.nodes[k];
      if (!needs[static_cast<size_t>(n.out)] || n.out == p.across || n.out == p.through || (k < sound && !moves[static_cast<size_t>(n.out)])) continue;
      if (n.state >= 0 || n.delay >= 0 || n.apx >= 0 || n.hall >= 0) {
        if (k >= sound) return fail("A PICTURE CAN'T HAVE ITS OWN SOUNDS OR FILTERS: DRAW A NAME, OR USE SIN(X)");
        return fail((over.empty() || p.through >= 0 ? std::string("CAN'T DRAW THIS") : "CAN'T GO ACROSS " + upper(over)) + ": LINE " + std::to_string(n.line) + " REMEMBERS WHAT CAME BEFORE");
      }
      for (int i : n.in) needs[static_cast<size_t>(i)] = true;
      p.nodes.push_back(n);
    }
    std::reverse(p.nodes.begin(), p.nodes.end());
    m_.nodes.resize(sound);
    m_.pictures.push_back(std::move(p));
    return true;
  }

  /* expressions, loosest first */

  void skip() { while (at_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[at_]))) ++at_; }
  bool eat(const char* t) {
    skip();
    const std::string s = t;
    if (lower(text_.substr(at_, s.size())) != s) return false;
    if (std::isalpha(static_cast<unsigned char>(s[0])) && at_ + s.size() < text_.size() && (std::isalnum(static_cast<unsigned char>(text_[at_ + s.size()])) || text_[at_ + s.size()] == '_')) return false;
    at_ += s.size();
    return true;
  }
  int node(Op op, std::vector<int> in) {
    for (int i : in) if (i < 0) return -1;
    if (static_cast<int>(m_.nodes.size()) >= kMaxOps) return bad("THIS FILE IS TOO LONG FOR THE UNIT TO PLAY");
    Node n;
    n.op = op; n.in = std::move(in); n.out = m_.slots++; n.line = line_;
    if (m_.drum && (op == Op::Delay || op == Op::Reverb || op == Op::Glitch)) return bad(op == Op::Glitch ? "A DRUM HAS GLITCHES ALREADY: IT'S APX" : "NOT IN A DRUM: ADD AN EFFECT TO THE TRACK");
    if (m_.drum && m_.nodes.size() >= 100) return bad("THIS IS TOO LONG FOR ONE DRUM");
    switch (op) {
      case Op::Sine: case Op::Wheel: case Op::Saw: case Op::Square: case Op::Triangle: case Op::Ramp: case Op::Play: case Op::Random: case Op::Envelope: case Op::Noise:
      case Op::Lowpass: case Op::Highpass: case Op::Bandpass: case Op::Smooth: case Op::Hold: n.state = m_.states++; break;
      case Op::Delay: n.delay = m_.delays++; if (m_.delays > 8) return bad("8 DELAYS IS THE MOST THERE CAN BE"); break;
      case Op::Glitch: n.apx = m_.apxs++; if (m_.apxs > 2) return bad("2 GLITCHES IS THE MOST THERE CAN BE"); break;
      case Op::Reverb:
        if (m_.synth) return bad("REVERB IS FOR EFFECTS: PUT A REVERB AFTER YOUR SYNTH");
        n.hall = m_.halls++;
        if (m_.halls > 2) return bad("2 REVERBS IS THE MOST THERE CAN BE");
        break;
      default: break;
    }
    if (op == Op::Envelope) { if (!m_.synth) return bad("ENVELOPE IS FOR SYNTHS: AN EFFECT HAS NO NOTES"); if (!m_.shaped) for (size_t k = 0; k < 4; ++k) m_.shape[k] = n.in[k]; m_.shaped = true; }
    m_.nodes.push_back(std::move(n));
    return m_.nodes.back().out;
  }
  int constant(float v) {
    if (auto it = numbers_.find(v); it != numbers_.end()) return it->second;
    const int s = m_.slots++;
    m_.constants.push_back({s, v});
    return numbers_[v] = s;
  }

  int expression() {
    int a = both();
    while (a >= 0 && eat("or")) a = node(Op::Or, {a, both()});
    return a;
  }
  int both() {
    int a = compare();
    while (a >= 0 && eat("and")) a = node(Op::And, {a, compare()});
    return a;
  }
  int compare() {
    int a = sum();
    if (a < 0) return a;
    if (eat("<=")) return node(Op::Not, {node(Op::More, {a, sum()})});
    if (eat(">=")) return node(Op::Not, {node(Op::Less, {a, sum()})});
    if (eat("==")) return node(Op::Same, {a, sum()});
    if (eat("!=")) return node(Op::Not, {node(Op::Same, {a, sum()})});
    if (eat("<")) return node(Op::Less, {a, sum()});
    if (eat(">")) return node(Op::More, {a, sum()});
    return a;
  }
  int sum() {
    int a = product();
    while (a >= 0) {
      if (eat("+")) a = node(Op::Add, {a, product()});
      else if (eat("-")) a = node(Op::Sub, {a, product()});
      else break;
    }
    return a;
  }
  int product() {
    int a = sign();
    while (a >= 0) {
      if (eat("*")) a = node(Op::Mul, {a, sign()});
      else if (eat("/")) a = node(Op::Div, {a, sign()});
      else break;
    }
    return a;
  }
  int sign() {
    if (eat("-")) return node(Op::Neg, {sign()});
    if (eat("+")) return sign();
    if (eat("not")) return node(Op::Not, {sign()});
    int a = atom();
    if (a >= 0 && eat("^")) return node(Op::Pow, {a, sign()});
    return a;
  }
  int atom() {
    skip();
    if (at_ >= text_.size()) return bad("THE LINE STOPS TOO SOON");
    const char c = text_[at_];
    if (c == '(') {
      ++at_;
      const int v = expression();
      if (v < 0) return v;
      if (!eat(")")) return bad("A ( HAS NO ) TO GO WITH IT");
      return v;
    }
    if (std::isdigit(static_cast<unsigned char>(c)) || c == '.') {
      char* end = nullptr;
      const float v = std::strtof(text_.c_str() + at_, &end);
      const auto stop = static_cast<size_t>(end - text_.c_str());
      if (stop == at_) return bad("THAT DOT ISN'T A NUMBER");
      at_ = stop;
      if (at_ < text_.size() && std::isalpha(static_cast<unsigned char>(text_[at_]))) return bad("PUT A * BETWEEN A NUMBER AND A NAME");
      return constant(v);
    }
    if (!(std::isalpha(static_cast<unsigned char>(c)) || c == '_')) return bad(std::string("I DON'T KNOW WHAT ") + c + " MEANS HERE");
    size_t e = at_;
    while (e < text_.size() && (std::isalnum(static_cast<unsigned char>(text_[e])) || text_[e] == '_')) ++e;
    const std::string word = lower(text_.substr(at_, e - at_));
    at_ = e;
    skip();
    if (at_ < text_.size() && text_[at_] == '(') return call(word);
    return named(word);
  }
  int call(const std::string& word) {
    const Function* f = nullptr;
    for (const auto& x : kFunctions) if (word == x.name) f = &x;
    if (!f) {
      std::vector<std::string> known;
      for (const auto& x : kFunctions) known.push_back(x.name);
      if (names_.count(word)) return bad("PUT A * BETWEEN " + upper(word) + " AND THE (");
      return bad("THERE'S NO FUNCTION CALLED " + upper(word) + suggest(word, known));
    }
    ++at_;
    std::vector<int> in;
    const bool sampled = f->op == Op::Play || f->op == Op::Read || f->op == Op::Length;
    int which = -1;
    if (sampled) {  // the first thing in the ( ) is a sample's name, not a sum
      skip();
      size_t e = at_;
      while (e < text_.size() && (std::isalnum(static_cast<unsigned char>(text_[e])) || text_[e] == '_')) ++e;
      const std::string n = lower(text_.substr(at_, e - at_));
      const auto it = samples_.find(n);
      if (it == samples_.end()) {
        std::vector<std::string> known;
        for (const auto& [k, i] : samples_) known.push_back(k);
        if (known.empty()) return bad("ADD A LINE FIRST, LIKE: SAMPLE " + (n.empty() ? "BODY" : upper(n).substr(0, 8)));
        return bad("THERE'S NO SAMPLE CALLED " + upper(n).substr(0, 14) + suggest(n, known));
      }
      which = it->second;
      at_ = e;
      if (f->most > 1 && !eat(",")) return bad("IT GOES LIKE THIS: " + std::string(f->takes));
    }
    if (!eat(")")) {
      do { const int v = expression(); if (v < 0) return v; in.push_back(v); } while (eat(","));
      if (!eat(")")) return bad(upper(word) + "( HAS NO ) TO GO WITH IT");
    }
    const int given = static_cast<int>(in.size()) + (sampled ? 1 : 0);
    if (given < f->least || given > f->most) return bad("IT GOES LIKE THIS: " + std::string(f->takes));
    // what's left out
    if (f->op == Op::Square && in.size() == 1) in.push_back(constant(50));
    if ((f->op == Op::Lowpass || f->op == Op::Highpass || f->op == Op::Bandpass) && in.size() == 2) in.push_back(constant(0));
    if (f->op == Op::Delay && in.size() == 2) in.push_back(constant(0));
    if (f->op == Op::Play) while (in.size() < 3) in.push_back(constant(0));
    const int v = node(f->op, std::move(in));
    if (v >= 0 && sampled) { m_.nodes.back().sample = which; m_.nodes.back().side = word == "play_left" ? 1 : word == "play_right" ? 2 : 0; }
    return v;
  }
  int named(const std::string& w) {
    if (auto it = names_.find(w); it != names_.end()) return it->second;
    if (drawing_ && w == "x") return x_;
    if (w == "pi") return constant(dsp::kPi);
    if (is_given(w)) {
      auto& g = m_.given;
      int* s = w == "note" ? &g.note : w == "hit" ? &g.hit : w == "press" ? &g.press : w == "held" ? &g.held : w == "age" ? &g.age : w == "keys" ? &g.keys : w == "time" ? &g.time
               : w == "tune" ? &g.tune : w == "decay" ? &g.decay : w == "tone" ? &g.tone : w == "snap" ? &g.snap : w == "tempo" ? &g.tempo : w == "beat" ? &g.beat : w == "in" ? &g.in : w == "left" ? &g.left : &g.right;
      if (m_.synth && (w == "left" || w == "right")) return bad(upper(w) + " ISN'T KNOWN YET: GIVE IT A VALUE FIRST");
      if (*s < 0) *s = m_.slots++;
      return names_[w] = *s;
    }
    if (std::find(later_.begin(), later_.end(), w) != later_.end()) {  // it's given a value further down: last sample's, then
      if (auto it = early_.find(w); it != early_.end()) return it->second;
      return early_[w] = m_.slots++;
    }
    if (samples_.count(w)) return bad(upper(w) + " IS A SAMPLE: PLAY(" + upper(w) + ", NOTE)");
    if (w == "natural") return constant(kNatural);  // last, so a file with a name of its own like it still works
    if (is_function(w)) return bad(upper(w) + " NEEDS ( ) AFTER IT");
    std::vector<std::string> known(later_);
    for (const auto& [n, s] : names_) known.push_back(n);
    for (const char* n : kGiven) known.push_back(n);
    if (m_.drum) for (const char* n : kDrumGiven) known.push_back(n); else if (m_.synth) for (const char* n : kSynthGiven) known.push_back(n); else known.push_back("in");
    std::string hint = suggest(w, known);
    if (w == "note" || w == "hit" || w == "press" || w == "held" || w == "age" || w == "keys") hint = " · AN EFFECT HAS NO NOTES";
    if (m_.drum && w == "note") hint = " · A DRUM HAS TUNE: 200 * TUNE";
    if (w == "in") hint = " · A SYNTH HAS NO INPUT";
    return bad("I DON'T KNOW " + upper(w).substr(0, 14) + hint);
  }

  // Anything made only of numbers and knobs stays the same for a period: do those once.
  void mark_steady() {
    std::vector<bool> steady(static_cast<size_t>(m_.slots), false);
    for (const auto& [s, v] : m_.constants) steady[static_cast<size_t>(s)] = true;
    for (int s : m_.knob_slot) steady[static_cast<size_t>(s)] = true;
    for (int s : {m_.given.tempo, m_.given.beat, m_.given.hit, m_.given.tune, m_.given.decay, m_.given.tone, m_.given.snap}) if (s >= 0) steady[static_cast<size_t>(s)] = true;
    for (auto& n : m_.nodes) {
      const bool pure = n.state < 0 && n.delay < 0 && n.apx < 0 && n.hall < 0;
      n.steady = pure && std::all_of(n.in.begin(), n.in.end(), [&](int i) { return steady[static_cast<size_t>(i)]; });
      steady[static_cast<size_t>(n.out)] = n.steady;
    }
  }

  static float weight(const Node& n) {
    if (n.steady) return 0.05f;
    switch (n.op) {
      case Op::Sine: case Op::Wheel: case Op::SinOf: case Op::Pow: case Op::Semitones: case Op::Decibels: return 5;
      case Op::Saw: case Op::Square: case Op::Triangle: case Op::Envelope: return 3;
      case Op::Play: return 5;
      case Op::Lowpass: case Op::Highpass: case Op::Bandpass: return 6;
      case Op::Delay: return 4;
      case Op::Glitch: return 10;
      case Op::Reverb: return 50;
      case Op::Smooth: case Op::Soft: case Op::Fold: case Op::Crush: case Op::Ramp: case Op::Read: return 2;
      default: return 1;
    }
  }

  static constexpr const char* kEnvelope[] = {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"};
  void spec() {
    auto has = [&](const char* l) { for (const auto& p : m_.params) if (std::string_view(p.label) == l) return true; return false; };
    auto add = [&](params::ParamSpec p) { p.slot = static_cast<int>(m_.params.size()); m_.params.push_back(p); return static_cast<int>(m_.params.size()) - 1; };
    if (m_.drum) {  // STRIKE has the knobs
    } else if (m_.synth) {
      const auto& l = *params::find("lattice");
      if (!has("TUNING")) { auto p = l.params[params::param_index(l, "TUNING")]; p.def = 0; m_.tuning = add(p); }
      if (!has("ROOT")) m_.root = add(l.params[params::param_index(l, "ROOT")]);
      if (!has("LEVEL")) m_.level = add(l.params[params::param_index(l, "LEVEL")]);
      // The envelope: a kind to pick, and the rest too if the file doesn't shape its own notes
      if (!has("ENVELOPE")) {
        const auto& e = l.params[params::param_index(l, "ENVELOPE")];
        bool any = m_.shaped;
        for (const char* k : kEnvelope) any |= has(k);
        if (any) { if (m_.shaped) m_.envelope = add(e); }
        else if (m_.params.size() + 5 <= 24) {
          static constexpr float kStart[] = {3, 400, 100, 60};
          for (size_t k = 0; k < 4; ++k) { auto p = l.params[params::param_index(l, kEnvelope[k])]; p.def = kStart[k]; m_.adsr[k] = add(p); }
          m_.envelope = add(e);
        }
      }
      if (m_.envelope >= 0) {  // they share the page every engine has for it
        m_.params[static_cast<size_t>(m_.envelope)].slot = params::kEnvelopePage;
        for (auto& p : m_.params) for (int k = 0; k < 4; ++k) if (std::string_view(p.label) == kEnvelope[k]) p.slot = params::kEnvelopePage + 1 + k;
      }
      if (!has("EQ LOW") && m_.params.size() + 6 <= static_cast<size_t>(params::kMaxParams)) {
        const int from = params::param_index(l, "EQ LOW");
        for (int k = 0; k < 6; ++k) m_.params[static_cast<size_t>(add(l.params[from + k]))].slot = l.params[from + k].slot;
      }
    } else if (!has("MIX")) {
      m_.mix = add({"MIX", params::Unit::Pct, 0, 100, 100, nullptr, 0, 0});
    }
    float w = 6;
    for (const auto& n : m_.nodes) w += weight(n);
    if (!m_.loops.empty()) w *= 2;             // a sample at a time
    w *= m_.synth ? static_cast<float>(m_.voices) : m_.stereo ? 1.0f : 2.0f;
    auto& s = m_.spec;
    std::string stem = m_.file.substr(0, m_.file.rfind('.'));
    s.id = keep(m_.file);
    s.name = keep(name_.empty() ? upper(stem) : name_);
    s.kind = m_.synth ? params::DeviceKind::Source : params::DeviceKind::Insert;
    s.cost = std::clamp(static_cast<int>(std::ceil(w / 90.0f)), 1, 30);
    s.pages = (static_cast<int>(m_.params.size()) + 5) / 6;
    s.params = m_.params.data();
    s.count = static_cast<int>(m_.params.size());
    for (auto& a : s.actions) a = "—";
    if (m_.synth) s.actions[3] = "TRIG";
    s.visual = "module";
  }
};

}  // namespace

std::shared_ptr<Module> compile(const std::string& file, const std::string& text, Problem* problem) {
  Problem p;
  auto m = std::make_shared<Module>();
  m->file = lower(file);
  m->text = text;
  m->params.reserve(static_cast<size_t>(params::kMaxParams));
  const auto dot = m->file.rfind('.');
  const std::string ext = dot == std::string::npos ? "" : m->file.substr(dot);
  m->drum = ext == ".drm";
  m->synth = ext == ".syn" || m->drum;
  if (m->drum) m->voices = 1;
  bool ok = true;
  auto stop = [&](std::string s) { p.text = std::move(s); ok = false; };
  if (ext != ".syn" && ext != ".efx" && ext != ".drm") stop("THE FILE'S NAME HAS TO END IN .SYN, .EFX OR .DRM");
  else if (m->file.size() > kIdLength) stop("THE FILE'S NAME IS TOO LONG: 11 LETTERS BEFORE THE DOT");
  else if (!std::all_of(m->file.begin(), m->file.end(), [](unsigned char c) { return std::isalnum(c) || c == '-' || c == '_' || c == '.'; })) stop("THE FILE'S NAME CAN ONLY HAVE LETTERS, NUMBERS, - AND _");
  else if (text.size() > 32768) stop("THE FILE IS TOO BIG");
  Compiler c(*m, p);
  std::vector<std::string> lines;
  for (size_t i = 0; ok && i <= text.size();) { const auto e = std::min(text.find('\n', i), text.size()); lines.push_back(text.substr(i, e - i)); i = e + 1; }
  if (ok) for (const auto& l : lines) c.expect(l);
  for (size_t i = 0; ok && i < lines.size(); ++i) ok = c.line(lines[i], static_cast<int>(i) + 1);
  if (ok) ok = c.finish();
  if (problem) *problem = p;
  return ok ? m : nullptr;
}

}  // namespace magpie::modules
