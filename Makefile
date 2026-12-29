app=build/Auralis.app
resources=$(app)/Contents/Resources
rates=44100 48000 88200 96000 176400 192000
banks=$(foreach model,8030A XM6 Warm Space Depth Focus Room Center,$(foreach rate,$(rates),build/$(model)-$(rate).fir))
ears=$(foreach rate,$(rates),build/Ear-$(rate).fir)
turns=$(foreach model,8030A Space Depth Focus Room Center,$(foreach rate,$(rates),build/Turn$(model)-$(rate).fir))
all: $(app)/Contents/MacOS/Auralis

$(app)/Contents/MacOS/Auralis: Auralis.mm Info.plist Music.h Quality.h Names.h Wordmark.h Artwork.h Head.h EffectiveIR.hpp Menu.h Scope.hpp Space.h Stage.h Options.h build/Auralis.icns Calypso.hpp Level.hpp AWeights.inc Mimo.hpp Focus.hpp Ear.hpp ATTRIBUTION.md $(banks) $(turns) $(ears) Makefile
	mkdir -p $(@D) $(resources)
	clang++ -std=c++17 -O3 -Wall -fobjc-arc -mmacosx-version-min=14.2 -framework AppKit -framework CoreText -framework Metal -framework QuartzCore -framework AVFoundation -framework CoreMedia -framework CoreVideo -framework Vision -framework OSLog -framework CoreAudio -framework Accelerate Auralis.mm -o $@
	cp Info.plist $(app)/Contents/
	cp build/Auralis.icns $(banks) $(turns) $(ears) ATTRIBUTION.md $(resources)/
	codesign -fs - $(app)
	codesign --verify --strict $(app)

build/status: status.mm
	mkdir -p build
	clang++ -std=c++17 -O2 -Wall -fobjc-arc -framework Foundation -framework CoreAudio status.mm -o $@

build/render: render.cpp Mimo.hpp Focus.hpp
	mkdir -p build
	clang++ -std=c++17 -Wall -O3 -framework Accelerate render.cpp -o $@

.PHONY: prepare check
prepare:
	uv venv --allow-existing --python 3.11 build/env
	uv pip install --python build/env/bin/python h5py==3.16.0 numpy==2.4.6 scipy==1.17.1
	build/env/bin/python extract.py --download
	build/env/bin/python xm6.py --download
	build/env/bin/python tune.py
	build/env/bin/python bass.py
	build/env/bin/python focus.py
	build/env/bin/python turns.py
	build/env/bin/python room.py
	build/env/bin/python center.py
	build/env/bin/python ear.py

check: build/check_turn build/check_level build/check_ir build/check_profiles build/render $(banks)
	build/env/bin/python check_mimo.py build/8030A-44100.fir build/Warm-*.fir build/Space-44100.fir build/Depth-44100.fir build/Focus-*.fir build/Room-44100.fir build/Center-44100.fir
	build/env/bin/python check_profiles.py
	build/check_ir
	build/check_level
	build/check_turn

build/check_profiles: check_profiles.cpp Calypso.hpp Level.hpp AWeights.inc Mimo.hpp Focus.hpp Ear.hpp
	mkdir -p build
	clang++ -std=c++17 -Wall -O3 -framework Accelerate check_profiles.cpp -o $@

build/Auralis.icns: Icon.mm
	mkdir -p build/Auralis.iconset
	clang++ -std=c++17 -fobjc-arc -framework AppKit Icon.mm -o build/icon
	build/icon
	iconutil -c icns build/Auralis.iconset -o $@

build/check_ir: check_ir.cpp EffectiveIR.hpp Calypso.hpp Level.hpp AWeights.inc Mimo.hpp Focus.hpp Ear.hpp
	mkdir -p build
	clang++ -std=c++17 -Wall -O3 -framework Accelerate check_ir.cpp -o $@

build/check_level: check_level.cpp Calypso.hpp Level.hpp AWeights.inc Mimo.hpp Focus.hpp Ear.hpp
	mkdir -p build
	clang++ -std=c++17 -Wall -O3 -framework Accelerate check_level.cpp -o $@

build/check_turn: check_turn.cpp EffectiveIR.hpp Calypso.hpp Level.hpp AWeights.inc Mimo.hpp Focus.hpp Ear.hpp
	mkdir -p build
	clang++ -std=c++17 -Wall -O3 -framework Accelerate check_turn.cpp -o $@
