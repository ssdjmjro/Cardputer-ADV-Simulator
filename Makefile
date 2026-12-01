# WAVE OS simulator - builds the real firmware sources for Linux (SDL2 window + audio)
#   make            build ./waveos-sim
#   make run        build and start
LIBS_DIR ?= $(HOME)/Arduino/libraries
GFX      := $(LIBS_DIR)/M5GFX/src
AUD      := $(LIBS_DIR)/ESP8266Audio/src
# the WaveOS firmware sketch folder (the one with WaveOS.ino)
FW       ?= ../WaveOS
OUT      := build

SDL_LIB  := $(firstword $(wildcard /usr/lib/x86_64-linux-gnu/libSDL2-2.0.so.0 /usr/lib/libSDL2-2.0.so.0 /usr/lib64/libSDL2-2.0.so.0))

CC       := gcc
CXX      := g++
OPT      ?= -O2 -g
DEFS     := -DSIM_BUILD -DLGFX_SDL -DM5GFX_BOARD=board_unknown
INC      := -Ishim -Ithird_party -Ithird_party/SDL2 -I$(GFX) -I$(AUD)
SDLINC   := -include SDL2/SDL.h
CFLAGS   := $(OPT) $(DEFS) $(INC) -w -fno-strict-aliasing
CXXFLAGS := $(CFLAGS) -std=gnu++17 $(SDLINC) -fpermissive

GFX_SRC  := $(GFX)/M5GFX.cpp $(wildcard $(GFX)/lgfx/v1/*.cpp)
GFX_CSRC := $(wildcard $(GFX)/lgfx/utility/*.c) $(wildcard $(GFX)/lgfx/Fonts/efont/*.c) $(wildcard $(GFX)/lgfx/Fonts/IPA/*.c)
FW_SRC   := $(wildcard $(FW)/*.cpp)
SIM_SRC  := $(wildcard src/*.cpp)
AUD_SRC  := $(AUD)/AudioGeneratorMP3.cpp $(AUD)/AudioGeneratorFLAC.cpp $(AUD)/AudioGeneratorAAC.cpp \
            $(AUD)/AudioFileSourceID3.cpp $(AUD)/AudioLogger.cpp $(AUD)/AudioFileSourceSD.cpp
AUD_CSRC := $(wildcard $(AUD)/libmad/*.c) $(wildcard $(AUD)/libhelix-aac/*.c) $(wildcard $(AUD)/libflac/*.c)

obj = $(addprefix $(OUT)/$(1)/,$(addsuffix .o,$(basename $(notdir $(2)))))
GFX_OBJ  := $(call obj,gfx,$(GFX_SRC) $(GFX_CSRC))
AUD_OBJ  := $(call obj,aud,$(AUD_SRC)) $(call obj,mad,$(wildcard $(AUD)/libmad/*.c)) \
            $(call obj,aac,$(wildcard $(AUD)/libhelix-aac/*.c)) $(call obj,flac,$(wildcard $(AUD)/libflac/*.c))
FW_OBJ   := $(call obj,fw,$(FW_SRC)) $(OUT)/fw/WaveOS.ino.o
SIM_OBJ  := $(call obj,sim,$(SIM_SRC))

all: check-fw waveos-sim

check-fw:
	@test -f $(FW)/WaveOS.ino || { echo "WaveOS firmware not found at $(FW) - clone this repo into WaveOS/sim, or run make FW=/path/to/WaveOS/WaveOS"; exit 1; }

waveos-sim: $(GFX_OBJ) $(AUD_OBJ) $(FW_OBJ) $(SIM_OBJ)
	$(CXX) -o $@ $^ $(SDL_LIB) -lpthread -lm -Wl,-rpath,$(dir $(SDL_LIB))

$(OUT)/gfx/%.o: $(GFX)/%.cpp ; @mkdir -p $(@D); $(CXX) $(CXXFLAGS) -c $< -o $@
$(OUT)/gfx/%.o: $(GFX)/lgfx/v1/%.cpp ; @mkdir -p $(@D); $(CXX) $(CXXFLAGS) -c $< -o $@
$(OUT)/gfx/%.o: $(GFX)/lgfx/utility/%.c ; @mkdir -p $(@D); $(CC) $(CFLAGS) -c $< -o $@
$(OUT)/gfx/%.o: $(GFX)/lgfx/Fonts/efont/%.c ; @mkdir -p $(@D); $(CC) $(CFLAGS) -c $< -o $@
$(OUT)/gfx/%.o: $(GFX)/lgfx/Fonts/IPA/%.c ; @mkdir -p $(@D); $(CC) $(CFLAGS) -c $< -o $@
$(OUT)/aud/%.o: $(AUD)/%.cpp ; @mkdir -p $(@D); $(CXX) $(CXXFLAGS) -include Arduino.h -include shim/pgmspace.h -c $< -o $@
$(OUT)/mad/%.o: $(AUD)/libmad/%.c ; @mkdir -p $(@D); $(CC) $(CFLAGS) -include shim/sim_c.h -c $< -o $@
$(OUT)/aac/%.o: $(AUD)/libhelix-aac/%.c ; @mkdir -p $(@D); $(CC) $(CFLAGS) -include shim/sim_c.h -c $< -o $@
$(OUT)/flac/%.o: $(AUD)/libflac/%.c ; @mkdir -p $(@D); $(CC) $(CFLAGS) -include shim/sim_c.h -I$(AUD)/libflac -c $< -o $@
$(OUT)/fw/%.o: $(FW)/%.cpp $(wildcard $(FW)/*.h) $(wildcard shim/*.h) ; @mkdir -p $(@D); $(CXX) $(CXXFLAGS) -include shim/sim_fw.h -c $< -o $@
$(OUT)/fw/WaveOS.ino.o: $(OUT)/WaveOS.ino.cpp $(wildcard $(FW)/*.h) ; @mkdir -p $(@D); $(CXX) $(CXXFLAGS) -include shim/sim_fw.h -I$(FW) -c $< -o $@
$(OUT)/sim/%.o: src/%.cpp $(wildcard src/*.h) shim/M5Cardputer.h ; @mkdir -p $(@D); $(CXX) $(CXXFLAGS) -I$(FW) -c $< -o $@

# the Arduino builder adds prototypes for every function in the .ino; tools/ino2cpp.py does the same
$(OUT)/WaveOS.ino.cpp: $(FW)/WaveOS.ino tools/ino2cpp.py ; @mkdir -p $(@D); python3 tools/ino2cpp.py $< $@

# first run: put three demo songs and a welcome note on the virtual SD card
sdcard/.demo:
	python3 tools/make_demo_sd.py sdcard && touch $@

run: waveos-sim sdcard/.demo
	./waveos-sim

# app menu entry + desktop icon
desktop: waveos-sim
	sh tools/install_desktop.sh

clean:
	rm -rf $(OUT) waveos-sim

.PHONY: all run clean desktop check-fw
