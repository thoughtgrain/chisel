# CHISEL firmware
#
#   make test     host build with ASan/UBSan, runs the tests
#   make sim      host simulator: renders a scripted session to build/sim/*.png
#   make device   static AArch64 binary for the MPC Sample (needs zig: pip install ziglang)
#   make package  the SampleBoot folder and zip in build/package
#   make fonts    regenerate gen/font_*.inc from JetBrains Mono (needs Pillow + site/node_modules)
#   make params   regenerate gen/devices.inc from docs/data/chisel-map.json
#
# The device build uses zig as a cross-compiler only: the code is plain C++20.

CXX       ?= g++
ZIG       ?= python3 -m ziglang
SRC       := src/hal/midi.cpp src/hal/surface.cpp src/hal/display.cpp src/hal/audio.cpp src/ui/text.cpp src/ui/screen.cpp src/ui/pictures.cpp \
             src/ui/app.cpp src/ui/views.cpp src/ui/step_view.cpp src/ui/arp_view.cpp src/ui/gen_view.cpp src/core/params.cpp src/dsp/device.cpp src/dsp/tuning.cpp src/dsp/sources.cpp \
             src/dsp/core_fx.cpp src/dsp/inserts.cpp src/engine/engine.cpp src/engine/arp.cpp src/engine/gen.cpp src/engine/gen_print.cpp src/engine/files.cpp src/engine/disk.cpp
HDRS      := $(wildcard src/*/*.hpp) $(wildcard gen/*.inc)
WARN      := -Wall -Wextra -Wshadow
CXXFLAGS  := -std=c++20 -Isrc $(WARN)
HOST_DBG  := -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer

.PHONY: test sim tour device package fonts params clean

build/host/chisel-tests: $(SRC) tests/test_main.cpp $(HDRS)
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(HOST_DBG) $(SRC) tests/test_main.cpp -o $@ -lpthread

build/host/chisel-sim: $(SRC) sim/sim_main.cpp $(HDRS)
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -O2 $(SRC) sim/sim_main.cpp -o $@ -lpthread

test: build/host/chisel-tests
	./build/host/chisel-tests

sim: build/host/chisel-sim
	./build/host/chisel-sim build/sim

tour: build/host/chisel-sim
	./build/host/chisel-sim --tour build/tour
	./build/host/chisel-sim --seq build/seq

build/device/chisel: $(SRC) src/main.cpp $(HDRS)
	@mkdir -p $(@D)
	$(ZIG) c++ -target aarch64-linux-musl -static -O2 -s -mcpu=cortex_a55 $(CXXFLAGS) $(SRC) src/main.cpp -o $@
	@file $@ 2>/dev/null || true

device: build/device/chisel

# The SD-card folder for SampleBoot: copy build/package/CHISEL into autorun/mods/
package: build/device/chisel build/host/chisel-sim
	rm -rf build/package && mkdir -p build/package/CHISEL/autorun
	cp build/device/chisel packaging/autorun.sh build/package/CHISEL/autorun/
	chmod 755 build/package/CHISEL/autorun/chisel build/package/CHISEL/autorun/autorun.sh
	cp packaging/README.txt build/package/CHISEL/
	echo "CHISEL 0.5" > build/package/CHISEL/sampleboot.txt
	./build/host/chisel-sim --title build/package/CHISEL/sampleboot.png
	cd build/package && rm -f chisel-sampleboot.zip && python3 -c "import shutil; shutil.make_archive('chisel-sampleboot', 'zip', '.', 'CHISEL')"
	@echo "build/package/chisel-sampleboot.zip"

fonts:
	python3 ../tools/gen_font.py

params:
	python3 ../tools/gen_params.py

clean:
	rm -rf build
