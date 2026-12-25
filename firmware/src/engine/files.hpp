// Files on the SD card: WAV samples in and out, and MAGPIE projects.
//
// A project is a folder: project.txt (plain text, one setting per line, so it
// survives firmware changes and can be read by hand) plus any recorded audio
// saved next to it as WAV.
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "dsp/device.hpp"
#include "engine/engine.hpp"

namespace magpie::files {

// Loading samples. Everything plays from memory except long files on STREAM, which
// play from the card (engine/disk.hpp). Memory for samples has one budget shared by
// every track, so a load can never run the unit (2 GB, no swap) out of memory.
inline constexpr double kCardSeconds = 60.0;                       // STREAM: longer than this plays from the card
inline constexpr size_t kMemoryBudget = static_cast<size_t>(1024) << 20;  // bytes, all samples together
size_t memory_in_use(const engine::Engine& e);                     // what the tracks hold now (call with the engine locked)
struct Loaded { dsp::SamplePtr sample; dsp::DiskPtr disk; std::string error; bool trimmed = false; };
// Reads the card, so call it without the engine lock. free_bytes: what the budget leaves.
Loaded prepare_sample(const std::string& path, bool stream_engine, size_t free_bytes, double max_seconds = 0);  // LOOPER: its 30 s

// 16/24/32-bit PCM or 32-bit float, mono or stereo, any rate (converted to 44.1 kHz).
dsp::SamplePtr load_wav(const std::string& path, std::string* error, double max_seconds = 0);  // 0: the whole file
// dir/prefixN + suffix, the first N that isn't there yet: nothing ever writes over an earlier take.
std::string free_name(const std::string& dir, const std::string& prefix, const std::string& suffix);
bool save_wav(const std::string& path, const std::vector<float>& l, const std::vector<float>& r, std::string* error);

// Lists .wav files (and folders) in a directory, sorted, folders first with a trailing '/'.
std::vector<std::string> list_dir(const std::string& dir, const std::string& ext = ".wav");

// The SD card's mount point. MAGPIE_ROOT overrides it (the simulator uses a temp folder).
std::string sd_root();
std::string projects_dir();   // <sd>/MAGPIE/projects
std::string samples_dir();
std::string modules_dir();   // .syn and .efx files
std::string presets_dir();
// USER: a tuning (.scl) and a wavetable (.wav) of my own. One of each at a time, saved with the project.
std::string tunings_dir();
std::string wavetables_dir();
struct UserFile { std::string name; std::vector<uint8_t> bytes; };
const UserFile& user_tuning();
const UserFile& user_table();
bool load_tuning(engine::Engine& e, const std::string& path, std::string* error);  // without the engine locked
bool load_table(engine::Engine& e, const std::string& path, std::string* error);
// This was called CHISEL until December 2026. Copies what's in the card's CHISEL folder into
// MAGPIE, once, without replacing anything there or touching the originals. tell(done, all) as it goes.
struct Moved { int copied = 0, failed = 0; bool ran = false; };
Moved bring_from_chisel(const std::function<void(int, int)>& tell = {});
std::string load_text(const std::string& path);  // empty if it can't
bool save_text(const std::string& path, const std::string& text);  // makes the folder if it has to    // <sd>/MAGPIE/samples, falling back to the card's root

// Saving in two halves. pack() takes everything out of the engine (this thread, without the engine
// locked) and write() puts it on the card (any thread: it only touches what's in the box).
// The project itself is written last and swapped in whole, so losing power halfway leaves the one before.
struct Packed {
  std::string dir, text;
  std::vector<std::pair<std::string, std::string>> modules;                   // path, text
  std::vector<std::pair<dsp::SamplePtr, std::string>> audio;                  // what to write, and where
  std::vector<std::pair<std::string, std::vector<uint8_t>>> files;            // the tuning and the wavetable
  std::vector<std::string> keep;                                              // audio this one plays, by name
  bool tidy = false;                                                          // delete audio nothing plays any more
};
// What an autosave has written already, so a tape goes to the card once however often it's saved.
struct SavedAudio { std::map<const dsp::Sample*, std::pair<std::weak_ptr<const dsp::Sample>, std::string>> at; int n = 0; };
Packed pack(engine::Engine& e, const std::string& name, SavedAudio* once = nullptr);
bool write(const Packed& p, std::string* error);
bool save_project(engine::Engine& e, const std::string& name, std::string* error);  // call WITHOUT the engine locked: it takes it a piece at a time
bool load_project(engine::Engine& e, const std::string& name, std::string* error);  // call with the engine locked

}  // namespace magpie::files
