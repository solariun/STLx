# STLx - load, analyse and render STL meshes; stlview, a terminal viewer on Graphicx.
#
#   make              libraries, stlview, examples (fetches / updates the submodules first)
#   make lib          only the core library build/libstlx.a (no dependencies)
#   make test         build and run the tests
#   make models       regenerate the sample models in models/
#   make screenshots  docs/img/*.png through Graphicx's gfx-snap
#   make install      bin/stlview to $(PREFIX)/bin (default /usr/local)
#   make clean
#
# Variables: GRAPHICX=path (default external/Graphicx, the submodule), UPDATE=0 (leave the
# submodules alone), CXX=..., CXXFLAGS=... (e.g. sanitizers:
# make clean && CXXFLAGS="-O1 -g -fsanitize=address,undefined" make test).
#
# Outputs: build/libstlx.a (core, C++11, no dependencies), build/libstlx-gfx.a (the Graphicx
# adapter and MeshView widget), build/libgraphicx.a, bin/stlview, bin/example-*, bin/test-*.

# Submodules: every make syncs and updates them (recursively) first; make UPDATE=0 skips it.
UPDATE ?= 1
ifeq ($(UPDATE),1)
ifneq ($(wildcard .git),)
SUBMODULES_UPDATED := $(shell git submodule sync --recursive >/dev/null 2>&1; git submodule update --init --recursive >/dev/null 2>&1 || echo "warning: git submodule update failed (offline?); building with the submodules as they are; UPDATE=0 skips this" >&2)
endif
endif

CXX      ?= c++
GRAPHICX ?= external/Graphicx
PREFIX   ?= /usr/local
CXXFLAGS ?= -O2
# Always added (strict C++11, the rule for every project of ours).
STLX_FLAGS = -std=c++11 -pedantic-errors -Werror=c++14-extensions -Werror=c++17-extensions -Wall -Wextra -MMD -MP -Iinclude
GFX_FLAGS  = -I$(GRAPHICX)/include -isystem $(GRAPHICX)/third_party
LDLIBS     = -lpthread

ifeq ($(wildcard $(GRAPHICX)/include/graphicx/ui.h),)
  $(error Graphicx not found at $(GRAPHICX): run "git submodule update --init --recursive" (or set GRAPHICX=path))
endif

CORE_SRCS := src/math.cpp src/mesh.cpp src/stl_io.cpp src/analysis.cpp src/orient.cpp src/support.cpp src/primitives.cpp src/camera.cpp src/render.cpp
CORE_OBJS := $(CORE_SRCS:src/%.cpp=build/core/%.o)
ADPT_SRCS := src/gfx/gfx.cpp
ADPT_OBJS := $(ADPT_SRCS:src/gfx/%.cpp=build/adapter/%.o)
GFX_SRCS  := $(wildcard $(GRAPHICX)/src/*.cpp)
GFX_OBJS  := $(patsubst $(GRAPHICX)/src/%.cpp,build/graphicx/%.o,$(GFX_SRCS))
APP_SRCS  := $(wildcard app/*.cpp)
APP_OBJS  := $(APP_SRCS:app/%.cpp=build/app/%.o)

LIB_CORE := build/libstlx.a
LIB_ADPT := build/libstlx-gfx.a
LIB_GFX  := build/libgraphicx.a

CORE_EXAMPLES := bin/example-render-ppm bin/example-analyze
GFX_EXAMPLES  := bin/example-print bin/example-viewer
TESTS         := bin/test-core bin/test-view

.PHONY: all lib test models screenshots install clean

all: $(LIB_CORE) $(LIB_ADPT) bin/stlview $(CORE_EXAMPLES) $(GFX_EXAMPLES)

lib: $(LIB_CORE)

build/core/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(STLX_FLAGS) $(CXXFLAGS) -c $< -o $@

build/adapter/%.o: src/gfx/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(STLX_FLAGS) $(GFX_FLAGS) $(CXXFLAGS) -c $< -o $@

build/graphicx/%.o: $(GRAPHICX)/src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) -std=c++11 -MMD -MP $(GFX_FLAGS) $(CXXFLAGS) -c $< -o $@

build/app/%.o: app/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(STLX_FLAGS) $(GFX_FLAGS) $(CXXFLAGS) -c $< -o $@

$(LIB_CORE): $(CORE_OBJS)
	@mkdir -p $(dir $@)
	rm -f $@
	ar rcs $@ $^

$(LIB_ADPT): $(ADPT_OBJS)
	@mkdir -p $(dir $@)
	rm -f $@
	ar rcs $@ $^

$(LIB_GFX): $(GFX_OBJS)
	@mkdir -p $(dir $@)
	rm -f $@
	ar rcs $@ $^

bin/stlview: $(APP_OBJS) $(LIB_ADPT) $(LIB_CORE) $(LIB_GFX)
	@mkdir -p bin
	$(CXX) $(CXXFLAGS) $(APP_OBJS) $(LIB_ADPT) $(LIB_CORE) $(LIB_GFX) $(LDLIBS) -o $@

# Core examples link only libstlx (proof that it stands alone).
bin/example-render-ppm bin/example-analyze: bin/example-%: examples/%.cpp $(LIB_CORE)
	@mkdir -p bin
	$(CXX) $(STLX_FLAGS) $(CXXFLAGS) $< $(LIB_CORE) $(LDLIBS) -o $@

bin/example-print bin/example-viewer: bin/example-%: examples/%.cpp $(LIB_ADPT) $(LIB_CORE) $(LIB_GFX)
	@mkdir -p bin
	$(CXX) $(STLX_FLAGS) $(GFX_FLAGS) $(CXXFLAGS) $< $(LIB_ADPT) $(LIB_CORE) $(LIB_GFX) $(LDLIBS) -o $@

bin/test-core: tests/test_core.cpp $(LIB_CORE)
	@mkdir -p bin
	$(CXX) $(STLX_FLAGS) $(CXXFLAGS) $< $(LIB_CORE) $(LDLIBS) -o $@

bin/test-view: tests/test_view.cpp $(APP_OBJS) $(LIB_ADPT) $(LIB_CORE) $(LIB_GFX)
	@mkdir -p bin
	$(CXX) $(STLX_FLAGS) $(GFX_FLAGS) -DSTLX_TEST $(CXXFLAGS) $< $(filter-out build/app/main.o,$(APP_OBJS)) $(LIB_ADPT) $(LIB_CORE) $(LIB_GFX) $(LDLIBS) -o $@

test: $(TESTS)
	./bin/test-core
	./bin/test-view

models: bin/stlview
	@mkdir -p models
	for m in box sphere cylinder cone torus gear; do ./bin/stlview --generate $$m --save models/$$m.stl || exit 1; done
	./bin/stlview --generate assembly --ascii --save models/assembly.stl

$(GRAPHICX)/bin/gfx-snap:
	$(MAKE) -C $(GRAPHICX) bin/gfx-snap

screenshots: bin/stlview $(GRAPHICX)/bin/gfx-snap
	sh tools/screenshots.sh

install: bin/stlview
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 755 bin/stlview $(DESTDIR)$(PREFIX)/bin/stlview

clean:
	rm -rf build bin

-include $(CORE_OBJS:.o=.d) $(ADPT_OBJS:.o=.d) $(GFX_OBJS:.o=.d) $(APP_OBJS:.o=.d)
