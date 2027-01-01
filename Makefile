app=build/Auralis.app
resources=$(app)/Contents/Resources
rates=44100 48000 88200 96000 176400 192000
surfaces=Hard Soft
speakers=$(foreach s,$(surfaces),Pair$(s) Center$(s) Room$(s))
banks=$(foreach model,$(speakers) $(addprefix Turn,$(speakers)) Sub EQ0 EQ1 EQ2 EQ3 EQ4 EQ5,$(foreach rate,$(rates),build/$(model)-$(rate).fir))
earbanks=$(foreach model,EarPair EarCenter,$(foreach rate,$(rates),build/$(model)-$(rate).fir))
engine=Ear.hpp Calypso.hpp Level.hpp AWeights.inc Mimo.hpp Turn.hpp
cxx=clang++ -std=c++17 -Wall -O3 -framework Accelerate
py=build/env/bin/python
all: $(app)/Contents/MacOS/Auralis

.PHONY: ears
ears:
	$(py) ears.py

$(app)/Contents/MacOS/Auralis: Auralis.mm Info.plist Music.h Quality.h Names.h Wordmark.h Artwork.h Head.h EffectiveIR.hpp Menu.h Scope.hpp Space.h Stage.h Options.h build/Auralis.icns $(engine) ATTRIBUTION.md $(banks) $(earbanks) $(wildcard fonts/*) Makefile
	mkdir -p $(@D) $(resources)
	clang++ -std=c++17 -O3 -Wall -fobjc-arc -mmacosx-version-min=14.2 -framework AppKit -framework CoreText -framework Metal -framework QuartzCore -framework AVFoundation -framework CoreMedia -framework CoreVideo -framework Vision -framework OSLog -framework CoreAudio -framework Accelerate Auralis.mm -o $@
	cp Info.plist $(app)/Contents/
	rm -f $(resources)/*.fir
	cp build/Auralis.icns $(banks) $(earbanks) ATTRIBUTION.md $(resources)/
	rm -rf $(resources)/Fonts
	cp -R fonts $(resources)/Fonts
	codesign -fs - $(app)
	codesign --verify --strict $(app)

build/status: status.mm
	mkdir -p build
	clang++ -std=c++17 -O2 -Wall -fobjc-arc -framework Foundation -framework CoreAudio status.mm -o $@

build/render: render.cpp Mimo.hpp
	mkdir -p build
	clang++ -std=c++17 -Wall -O3 -framework Accelerate render.cpp -o $@

.PHONY: prepare check
prepare:
	uv venv --allow-existing --python 3.11 build/env
	uv pip install --python build/env/bin/python h5py==3.16.0 numpy==2.4.6 scipy==1.17.1
	$(py) extract.py --download
	$(py) xm6.py --download
	$(py) placement.py
	$(py) pair.py
	$(MAKE) -j3 bank-turns bank-center bank-room
	$(MAKE) ears
bank-%:
	$(py) $*.py

# Independent parts, so make -j4 check runs them side by side.
parts=mimo profiles ir weights start guard turn128 turn512
.PHONY: $(addprefix check-,$(parts))
check: $(addprefix check-,$(parts)) check-ears
.PHONY: check-ears
check-ears: build/check_ears $(banks) $(earbanks)
	$(py) check_ears.py
	build/check_ears
check-mimo: build/render $(banks)
	$(py) check_mimo.py $(foreach model,$(speakers) Sub EQ5,build/$(model)-44100.fir) build/PairHard-192000.fir
check-profiles: build/check_profiles $(banks)
	$(py) check_profiles.py
check-ir: build/check_ir $(banks)
	build/check_ir
check-weights: build/check_level $(banks)
	build/check_level weights
check-start: build/check_level $(banks)
	build/check_level start
check-guard: build/check_level $(banks)
	build/check_level guard
check-turn128 check-turn512: check-turn%: build/check_turn $(banks)
	build/check_turn $*

build/check_%: check_%.cpp EffectiveIR.hpp $(engine)
	mkdir -p build
	$(cxx) $< -o $@

build/Auralis.icns: Icon.mm
	mkdir -p build/Auralis.iconset
	clang++ -std=c++17 -fobjc-arc -framework AppKit Icon.mm -o build/icon
	build/icon
	iconutil -c icns build/Auralis.iconset -o $@
