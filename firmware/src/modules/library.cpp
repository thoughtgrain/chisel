// The files on the card, the presets, and how the rest of MAGPIE finds them.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <dirent.h>
#include <sstream>
#include <sys/stat.h>

#include "modules/module.hpp"

#include "../../gen/presets.inc"

namespace magpie::modules {

namespace {
std::string upper(std::string s) { for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); return s; }
std::string lower(std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
std::string trim(const std::string& s) {
  const auto a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
bool read(const std::string& path, std::string& out) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  char buf[2048];
  size_t n;
  out.clear();
  while (out.size() < 200000 && (n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
  std::fclose(f);
  if (out.rfind("\xEF\xBB\xBF", 0) == 0) out.erase(0, 3);  // Notepad's invisible first letters
  return true;
}
std::vector<std::string> names(const std::string& dir, const std::vector<std::string>& ends) {
  std::vector<std::string> out;
  DIR* d = ::opendir(dir.c_str());
  if (!d) return out;
  while (dirent* e = ::readdir(d)) {
    const std::string n = e->d_name, l = lower(n);
    if (n.empty() || n[0] == '.') continue;  // and the ._ files a Mac leaves
    for (const auto& x : ends) if (l.size() > x.size() && l.compare(l.size() - x.size(), x.size(), x) == 0) out.push_back(n);
  }
  ::closedir(d);
  std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) { return lower(a) < lower(b); });
  return out;
}
bool begins_from(const std::string& text) {
  std::istringstream in(text);
  std::string l;
  while (std::getline(in, l)) { l = lower(trim(l.substr(0, l.find('#')))); if (l.rfind("from ", 0) == 0) return true; if (l.find('=') != std::string::npos) return false; }
  return false;
}
}  // namespace

bool parse_presets(const std::string& file, const std::string& text, std::vector<Preset>& out, Problem* problem) {
  std::istringstream in(text);
  std::string raw, name;
  Preset p;
  p.file = file;
  int line = 0, part = 0;
  bool named = false;
  auto fail = [&](std::string s) { if (problem) *problem = {line, std::move(s)}; return false; };
  auto done = [&] { if (!p.engine.empty() && (named || !p.settings.empty())) out.push_back(p); };
  while (std::getline(in, raw)) {
    ++line;
    const std::string s = trim(raw.substr(0, raw.find('#')));
    if (s.empty()) continue;
    const auto sp = s.find_first_of(" \t");
    const std::string first = lower(s.substr(0, sp)), rest = sp == std::string::npos ? "" : trim(s.substr(sp));
    if (first == "name") { done(); const std::string engine = p.engine; p = Preset{}; p.file = file; p.engine = engine; p.name = upper(rest).substr(0, 20); part = 0; named = true; continue; }
    if (first == "by" || first == "about") continue;
    if (first == "is") { p.kind = upper(rest).substr(0, 8); continue; }  // BASS, LEAD, PAD: what it's for
    if (first == "from") {
      const auto* sp2 = params::find(lower(rest));
      if (!sp2 || lower(rest) == "empty") return fail("THERE'S NO ENGINE OR EFFECT CALLED " + upper(rest));
      p.engine = sp2->id;
      if (p.name.empty()) p.name = upper(file.substr(0, file.rfind('.')));
      continue;
    }
    if (p.engine.empty()) return fail("BEGIN WITH FROM AND AN ENGINE: FROM LATTICE");
    if (first == "drum") {
      part = std::atoi(rest.c_str());
      if (p.engine != "strike" || part < 1 || part > 8) return fail("DRUM GOES FROM 1 TO 8, FROM STRIKE");
      continue;
    }
    if (first == "kit") { part = 0; continue; }
    if (first == "second") { p.second = upper(rest); part = 10; continue; }
    const int to = first == "set" ? part : first == "touch" ? 9 : first == "lean" ? 11 : first == "join" ? 12 : -1;
    const auto cut = rest.find_last_of(" \t");
    if (to < 0 || cut == std::string::npos) return fail("I EXPECTED SOMETHING LIKE: SET DECAY 900");
    Setting x{to, upper(trim(rest.substr(0, cut))), upper(trim(rest.substr(cut))), line};
    if (to == 0 || (to >= 1 && to <= 8)) {  // check it now, while there's a line to point at
      const auto& spec = *params::find(p.engine);
      const int k = params::param_index(spec, x.label);
      if (k < 0) return fail(upper(p.engine).substr(0, 9) + " HAS NO " + x.label);
    }
    p.settings.push_back(std::move(x));
  }
  done();
  return true;
}

Library& Library::get() { static Library l; return l; }

Library::Library() {
  // Looking something up asks this library, which isn't finished until the end of this, so it's by its own address.
  static Library* self;
  self = this;
  params::find_more = [](std::string_view id) -> const params::DeviceSpec* { const auto* m = self->find(id); return m ? &m->spec : nullptr; };
  dsp::make_more = [](std::string_view id) { return self->make(id); };
  built_in();
  for (const char* text : kFactoryPresets) {
    Problem p;
    if (!parse_presets("factory", text, factory_, &p)) std::fprintf(stderr, "magpie: factory preset, line %d: %s\n", p.line, p.text.c_str());
  }
}

// The ones that come inside MAGPIE. A file of the same name on the card is used instead, so they can be changed.
void Library::built_in() {
  for (const auto& [file, text] : kBuiltIn) {
    if (std::any_of(entries_.begin(), entries_.end(), [&, f = std::string_view(file)](const Entry& e) { return e.file == f; })) continue;
    const auto& e = add(file, text);
    if (!e.module) std::fprintf(stderr, "magpie: %s, line %d: %s\n", file, e.problem.line, e.problem.text.c_str());
  }
}

const Entry& Library::add(const std::string& file, const std::string& text) {
  Entry e;
  e.file = lower(file);
  if (begins_from(text)) {
    std::vector<Preset> got;
    const auto* what = parse_presets(e.file, text, got, &e.problem) && !got.empty() ? params::find(got[0].engine) : nullptr;
    if (what && what->kind != params::DeviceKind::Source) e.problem = {1, "PRESETS FOR EFFECTS GO IN MAGPIE/PRESETS"};
    else if (what) e.preset = std::make_shared<Preset>(got[0]);
    else if (e.problem.text.empty()) e.problem.text = "THERE'S NOTHING IN IT";
  } else {
    for (const auto& k : kept_) if (k->file == e.file && k->text == text) e.module = k;  // no change: the one that's there
    if (!e.module) {
      e.module = compile(e.file, text, &e.problem);
      if (e.module) kept_.push_back(e.module);
    }
  }
  for (auto& x : entries_) if (x.file == e.file) { x = std::move(e); return x; }
  entries_.push_back(std::move(e));
  std::sort(entries_.begin(), entries_.end(), [](const Entry& a, const Entry& b) { return a.file < b.file; });
  for (auto& x : entries_) if (x.file == lower(file)) return x;
  return entries_.back();
}

void Library::scan(const std::string& dir) {
  std::vector<std::string> here;
  for (const auto& n : names(dir, {".syn", ".efx", ".drm"})) {
    std::string text;
    if (!read(dir + "/" + n, text)) continue;
    add(n, text);
    here.push_back(lower(n));
  }
  std::erase_if(entries_, [&](const Entry& e) { return std::find(here.begin(), here.end(), e.file) == here.end(); });
  built_in();
}

void Library::scan_presets(const std::string& dir) {
  yours_.clear();
  for (const auto& n : names(dir, {".preset"})) {
    std::string text;
    if (!read(dir + "/" + n, text)) continue;
    const size_t had = yours_.size();
    Problem p;
    parse_presets(n, text, yours_, &p);
    for (size_t i = had; i < yours_.size(); ++i) yours_[i].yours = true;
  }
}

const Module* Library::drum_module(std::string_view file) const {
  for (const auto& e : entries_) if (e.module && e.module->drum && file == e.module->file) return e.module.get();
  for (size_t i = kept_.size(); i-- > 0;) if (kept_[i]->drum && file == kept_[i]->file) return kept_[i].get();
  return nullptr;
}

const Module* Library::find(std::string_view id) const {
  if (id.ends_with(".drm")) return nullptr;  // not a device: it's part of STRIKE
  for (const auto& e : entries_) if (e.module && id == e.module->spec.id) return e.module.get();
  for (size_t i = kept_.size(); i-- > 0;) if (id == kept_[i]->spec.id) return kept_[i].get();  // gone from the card, still in use
  return nullptr;
}

std::vector<const Preset*> Library::of_kind(std::string_view kind) const {
  std::vector<const Preset*> out;
  for (const auto& p : yours_) if (const auto* s = params::find(p.engine); p.kind == kind || (kind == "YOURS" && s && s->kind == params::DeviceKind::Source)) out.push_back(&p);
  for (const auto& p : factory_) if (p.kind == kind) out.push_back(&p);
  return out;
}

std::vector<const Preset*> Library::presets(std::string_view engine) const {
  std::vector<const Preset*> out;
  for (const auto& p : yours_) if (p.engine == engine) out.push_back(&p);
  for (const auto& p : factory_) if (p.engine == engine) out.push_back(&p);
  return out;
}

}  // namespace magpie::modules
