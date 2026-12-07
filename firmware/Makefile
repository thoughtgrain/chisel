# CHISEL firmware
#
#   make test     host build with ASan/UBSan, runs the tests
#   make sim      host simulator: renders a scripted session to build/sim/*.png
#   make device   static AArch64 binary for the MPC Sample (needs zig: pip install ziglang)
#   make fonts    regenerate gen/font_*.inc from JetBrains Mono (needs Pillow + site/node_modules)
#
# The device build uses zig as a cross-compiler only: the code is plain C++20.

CXX       ?= g++
ZIG       ?= python3 -m ziglang
SRC       := src/hal/midi.cpp src/hal/surface.cpp src/hal/display.cpp src/ui/text.cpp src/ui/screen.cpp src/core/app.cpp
WARN      := -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion
CXXFLAGS  := -std=c++20 -Isrc $(WARN)
HOST_DBG  := -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer

.PHONY: test sim device fonts clean

build/host/chisel-tests: $(SRC) tests/test_main.cpp $(wildcard src/*/*.hpp) gen/font_label.inc gen/font_value.inc
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(HOST_DBG) $(SRC) tests/test_main.cpp -o $@

build/host/chisel-sim: $(SRC) sim/sim_main.cpp $(wildcard src/*/*.hpp) $(wildcard gen/*.inc)
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -O2 $(SRC) sim/sim_main.cpp -o $@

test: build/host/chisel-tests
	./build/host/chisel-tests

sim: build/host/chisel-sim
	./build/host/chisel-sim build/sim

build/device/chisel: $(SRC) src/main.cpp $(wildcard src/*/*.hpp) $(wildcard gen/*.inc)
	@mkdir -p $(@D)
	$(ZIG) c++ -target aarch64-linux-musl -static -O2 -s $(CXXFLAGS) -Werror $(SRC) src/main.cpp -o $@
	@file $@ 2>/dev/null || true

device: build/device/chisel

fonts:
	python3 ../tools/gen_font.py

clean:
	rm -rf build
