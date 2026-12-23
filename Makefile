# fs - arcade flight sim. `make` builds ./fs, `make run` plays it
CXX ?= g++
RL  := third_party/raylib
CXXFLAGS := -std=c++20 -O2 -g -Wall -Wextra -Wno-missing-field-initializers -Wno-unused-parameter -Wno-misleading-indentation -Wno-stringop-overflow -I$(RL) -I$(RL)/external -Isrc
LIBS := build/libraylib.a -lGL -lm -lpthread -ldl -lrt -lX11
SRC := $(wildcard src/*.cpp)
OBJ := $(SRC:src/%.cpp=build/%.o)

fs: $(OBJ) build/libraylib.a
	$(CXX) -o $@ $(OBJ) $(LIBS)

run: fs
	./fs

build/%.o: src/%.cpp $(wildcard src/*.h) | build
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/%.o: tools/%.cpp $(wildcard src/*.h) | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

# raylib is built out of a vendored copy, nothing gets installed system-wide
RLC := rcore rshapes rtextures rtext rmodels raudio rglfw
build/libraylib.a: $(RLC:%=build/rl_%.o)
	ar rcs $@ $^
build/rl_%.o: $(RL)/%.c | build
	$(CC) -O2 -w -std=gnu99 -DPLATFORM_DESKTOP_GLFW -DGRAPHICS_API_OPENGL_33 -D_GLFW_X11 -I$(RL) -I$(RL)/external/glfw/include -c $< -o $@
build:
	mkdir -p build

# standalone viewers used while developing: render to png with a hidden window
view_%: build/jetview_%.o build/jet_%.o build/jet.o build/gfx.o build/libraylib.a
	$(CXX) -o build/$@ $(filter %.o,$^) $(LIBS)
build/jetview_%.o: tools/jetview.cpp $(wildcard src/*.h) | build
	$(CXX) $(CXXFLAGS) -DBUILD_FN=jet_build_$* -c $< -o $@
view_world: build/worldview.o build/world.o build/gfx.o build/libraylib.a
	$(CXX) -o build/$@ $(filter %.o,$^) $(LIBS)
view_audio: build/audiodump.o build/audio.o build/libraylib.a
	$(CXX) -o build/$@ $(filter %.o,$^) $(LIBS)

clean:
	rm -rf build fs
.PHONY: run clean
.SECONDARY:
