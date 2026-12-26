# MAGPIE firmware
#
#   make test     host build with ASan/UBSan, runs the tests
#   make ready    all of what GitHub checks before a release
#   make sim      host simulator: renders a scripted session to build/sim/*.png
#   make device   static AArch64 binary for the MPC Sample (needs zig: pip install ziglang)
#   make package  the SampleBoot folder and zip in build/package
#   make fonts    regenerate gen/font_*.inc from JetBrains Mono (needs Pillow + site/node_modules)
#   make params   regenerate gen/devices.inc from docs/data/magpie-map.json
#
# The device build uses zig as a cross-compiler only: the code is plain C++20.

VERSION   := 0.7.4-cores
CXX       ?= g++
ZIG       ?= python3 -m ziglang
SRC       := src/hal/midi.cpp src/hal/surface.cpp src/hal/display.cpp src/hal/audio.cpp src/ui/text.cpp src/ui/screen.cpp src/ui/pictures.cpp \
             src/ui/app.cpp src/ui/views.cpp src/ui/step_view.cpp src/ui/values_view.cpp src/ui/erase_view.cpp src/ui/arp_view.cpp src/ui/gen_view.cpp src/ui/settings_view.cpp src/ui/tape_view.cpp src/ui/second_view.cpp src/ui/lean_view.cpp src/ui/preset_view.cpp src/ui/main_view.cpp src/ui/splash.cpp src/ui/envelope_view.cpp src/ui/measure.cpp src/ui/speak.cpp src/ui/keep_view.cpp src/ui/bounce_view.cpp src/ui/export_view.cpp src/ui/song_view.cpp src/ui/name_view.cpp src/ui/racks_view.cpp src/core/params.cpp src/dsp/device.cpp src/dsp/tuning.cpp src/dsp/sources.cpp src/dsp/slicers.cpp \
             src/dsp/core_fx.cpp src/dsp/inserts.cpp src/engine/engine.cpp src/engine/arp.cpp src/engine/gen.cpp src/engine/gen_print.cpp src/engine/files.cpp src/engine/disk.cpp \
             src/engine/midi_router.cpp src/engine/tape.cpp src/engine/bounce.cpp src/engine/export.cpp src/engine/racks.cpp src/hal/midi_ports.cpp src/modules/compile.cpp src/modules/run.cpp src/modules/library.cpp
HDRS      := $(wildcard src/*/*.hpp) $(wildcard gen/*.inc)
WARN      := -Wall -Wextra -Wshadow
CXXFLAGS  := -std=c++20 -Isrc $(WARN)
HOST_DBG  := -O1 -g1 -fsanitize=address,undefined -fno-omit-frame-pointer

.PHONY: test check ready walk sim guide journey touch tour device package fonts params clean web web-check

# a file at a time, so `make -j` can build them side by side
build/host/dbg/%.o: %.cpp $(HDRS)
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(HOST_DBG) -c $< -o $@

build/host/magpie-tests: $(SRC:%.cpp=build/host/dbg/%.o) build/host/dbg/tests/test_main.o
	$(CXX) $(HOST_DBG) $^ -o $@ -lpthread

build/host/opt/%.o: %.cpp $(HDRS)
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -O2 -c $< -o $@

build/host/magpie-sim: $(SRC) sim/sim_main.cpp $(HDRS)
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -O2 $(SRC) sim/sim_main.cpp -o $@ -lpthread

# only what a change touches (tests/changed.py knows which files belong to which screen):
#   make check                what's different from the last commit
#   make check SINCE=main~3   or from any other
#   make check ONLY="steps screens:steps"   or just these
#   make check PART=2/3       the second third of the tests, or PART=walk for the random sessions: GitHub runs each on its own machine
SINCE ?= HEAD
PART  ?=
check: $(if $(filter walk,$(PART)),,build/host/magpie-tests) $(if $(filter-out walk,$(PART)),,build/host/magpie-walk)
	@set -e; plan="$(if $(ONLY),$(ONLY) |,$$(python3 tests/changed.py --since $(SINCE)))"; t="$${plan%%|*}"; w="$${plan#*|}"; \
	echo "tests: $${t:-none}"; echo "random sessions: $${w:-none}"; \
	if [ "$(PART)" != walk ]; then case "$$t" in *[a-z]*) python3 tests/run.py $(if $(PART),--part $(PART)) build/host/magpie-tests $$t ;; esac; fi; \
	if [ "$(PART)" = walk ] || [ -z "$(PART)" ]; then case "$$w" in *[a-z]*) python3 tests/run.py --walk build/host/magpie-walk $$w ;; esac; fi

# everything
test: build/host/magpie-tests
	python3 tests/run.py $(if $(PART),--part $(PART)) build/host/magpie-tests

# long random sessions on every engine: the screen may only move for a reason, and nothing may crash
build/host/magpie-walk: $(SRC:%.cpp=build/host/opt/%.o) build/host/opt/tests/walk.o
	$(CXX) $^ -o $@ -lpthread

# what a push gets on GitHub: the tests for what's changed since the last one, and both builds. `make test walk` is all of them
ready: check package web-check
	python3 ../tools/release_notes.py v$(VERSION) build/package/magpie-$(VERSION)-sd.zip > build/notes.md
	@echo "v$(VERSION) is ready"

walk: build/host/magpie-walk
	python3 tests/run.py --walk build/host/magpie-walk

sim: build/host/magpie-sim
	./build/host/magpie-sim build/sim

# the screens for docs/00-getting-started.md, at twice the size, into docs/img
guide: build/host/magpie-sim
	rm -rf build/guide && ./build/host/magpie-sim --guide build/guide
	python3 ../tools/guide_images.py build/guide ../docs/img

# a whole song, played through the panel: the screens and audio in docs/16-a-whole-track.md (needs ffmpeg)
build/host/magpie-journey: $(SRC) sim/journey.cpp sim/journey_hands.inc sim/journey_script.inc sim/files_script.inc sim/blues_script.inc $(HDRS)
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -I. -Isim -O2 $(SRC) sim/journey.cpp -o $@ -lpthread

# Only the ones whose script has changed since the last commit, or the ones I name:
#   make journey ONLY="blues"    track files kit slicers techno blues, or all
# Nothing else runs it: a release has the projects that are saved in projects/, and the docs have the recordings in docs/audio
journey: build/host/magpie-journey
	@set -e; which="$(if $(ONLY),$(ONLY:all=track files kit slicers techno blues),$$(python3 tests/changed.py --songs))"; \
	[ -n "$$which" ] || { echo "no song has changed. To do one anyway: make journey ONLY=blues"; exit 0; }; \
	for s in $$which; do echo "== $$s"; rm -rf build/journey/$$s; ./build/host/magpie-journey build/journey/$$s $$s; done; \
	python3 ../tools/journey_media.py build/journey ../docs $$which

# TOUCH and TAPE to hear and see: WAVs, screens, and where each example starts
touch: build/host/magpie-sim
	rm -rf build/touch && ./build/host/magpie-sim --touch build/touch

tour: build/host/magpie-sim
	./build/host/magpie-sim --tour build/tour
	./build/host/magpie-sim --seq build/seq

build/device/magpie: $(SRC) src/main.cpp src/hal/power.cpp $(HDRS)
	@mkdir -p $(@D)
	$(ZIG) c++ -target aarch64-linux-musl -static -O2 -s -mcpu=cortex_a55 $(CXXFLAGS) $(SRC) src/main.cpp src/hal/power.cpp -o $@
	@file $@ 2>/dev/null || true

device: build/device/magpie

# The SD-card folder for SampleBoot: copy build/package/MAGPIE into autorun/mods/
package: build/device/magpie build/host/magpie-sim
	rm -rf build/package && mkdir -p build/package
	./build/host/magpie-sim --title build/package/title.png
	sh -n packaging/autorun.sh && sh -n packaging/card-autorun.sh
	python3 ../tools/make_package.py build/device/magpie packaging build/package/title.png build/package $(VERSION)

# The browser prototype: the same engine, UI and screen code as WebAssembly (WASI),
# single-threaded. web/index.html draws the panel around it.
WEB_SRC := $(filter-out src/hal/audio.cpp,$(SRC)) web/web_main.cpp
web: build/web/magpie.wasm
build/web/magpie.wasm: $(WEB_SRC) $(HDRS) web/wasi_threads.hpp web/index.html web/wasi.js
	mkdir -p build/web
	$(ZIG) c++ -target wasm32-wasi -mexec-model=reactor -O2 -std=c++20 -Isrc -fno-exceptions -include web/wasi_threads.hpp -D_WASI_EMULATED_MMAN $(WEB_SRC) -o $@ -s
	cp web/index.html web/wasi.js build/web/

# it has to start, draw and play too: that it builds says nothing about whether a browser will open it (needs node)
web-check: web
	node web/check.js build/web

fonts:
	python3 ../tools/gen_font.py

params:
	python3 ../tools/gen_params.py

clean:
	rm -rf build
