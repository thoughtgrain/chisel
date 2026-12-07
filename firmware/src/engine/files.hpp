// Files on the SD card: WAV samples in and out, and CHISEL projects.
//
// A project is a folder: project.txt (plain text, one setting per line, so it
// survives firmware changes and can be read by hand) plus any recorded audio
// saved next to it as WAV.
#pragma once
#include <string>
#include <vector>

#include "dsp/device.hpp"
#include "engine/engine.hpp"

namespace chisel::files {

// 16/24/32-bit PCM or 32-bit float, mono or stereo, any rate (converted to 44.1 kHz).
dsp::SamplePtr load_wav(const std::string& path, std::string* error);
bool save_wav(const std::string& path, const std::vector<float>& l, const std::vector<float>& r, std::string* error);

// Lists .wav files (and folders) in a directory, sorted, folders first with a trailing '/'.
std::vector<std::string> list_dir(const std::string& dir, const std::string& ext = ".wav");

// The SD card's mount point. CHISEL_ROOT overrides it (the simulator uses a temp folder).
std::string sd_root();
std::string projects_dir();   // <sd>/CHISEL/projects
std::string samples_dir();    // <sd>/CHISEL/samples, falling back to the card's root

bool save_project(engine::Engine& e, const std::string& name, std::string* error);  // call with the engine locked
bool load_project(engine::Engine& e, const std::string& name, std::string* error);  // call with the engine locked

}  // namespace chisel::files
