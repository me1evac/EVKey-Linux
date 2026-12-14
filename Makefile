CXX ?= g++
CC ?= gcc
PKGS := wayland-client cairo pangocairo xkbcommon fontconfig glfw3 json-c gtk+-3.0 ayatana-appindicator3-0.1
PKG_CFLAGS := $(shell pkg-config --cflags $(PKGS))
PKG_LIBS := $(shell pkg-config --libs $(PKGS))

IMGUI_DIR := third_party/imgui
IMGUI_TAG := v1.91.8
GEN := build/gen
OBJ := build/obj

CXXFLAGS += -O2 -g -std=c++20 -Wall -Wextra -D_GNU_SOURCE \
            -Iinclude -I$(GEN) -I$(IMGUI_DIR) -I$(IMGUI_DIR)/backends $(PKG_CFLAGS)
CFLAGS += -O2 -D_GNU_SOURCE -I$(GEN)
LDLIBS := $(PKG_LIBS) -lGL -lpthread

GEN_XML := proto/input-method-unstable-v2.xml \
           proto/virtual-keyboard-unstable-v1.xml \
           proto/wlr-layer-shell-unstable-v1.xml \
           proto/xdg-shell.xml
GEN_SRC := $(patsubst proto/%.xml,$(GEN)/%-protocol.c,$(GEN_XML))
GEN_HDR := $(patsubst proto/%.xml,$(GEN)/%-client.h,$(GEN_XML))
GEN_OBJS := $(patsubst $(GEN)/%.c,$(OBJ)/%.o,$(GEN_SRC))
HDRS := $(wildcard include/*.h)

SRCS := src/telex.cpp src/config.cpp src/ime.cpp src/gui.cpp src/tray.cpp src/main.cpp
OBJS := $(patsubst src/%.cpp,$(OBJ)/%.o,$(SRCS))

IMGUI_SRCS := imgui.cpp imgui_draw.cpp imgui_tables.cpp imgui_widgets.cpp \
              backends/imgui_impl_glfw.cpp backends/imgui_impl_opengl3.cpp
IMGUI_OBJS := $(patsubst %.cpp,$(OBJ)/imgui/%.o,$(IMGUI_SRCS))

all: evkey

evkey: $(OBJS) $(GEN_OBJS) $(IMGUI_OBJS)
	$(CXX) $^ -o $@ $(LDLIBS)

$(GEN)/%-client.h: proto/%.xml
	@mkdir -p $(GEN)
	wayland-scanner client-header $< $@

$(GEN)/%-protocol.c: proto/%.xml
	@mkdir -p $(GEN)
	wayland-scanner private-code $< $@

$(OBJ)/%.o: src/%.cpp $(GEN_HDR) $(HDRS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OBJ)/gui.o: | $(IMGUI_DIR)/imgui.cpp

$(OBJ)/%.o: $(GEN)/%.c $(GEN_HDR)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ)/imgui/%.o: $(IMGUI_DIR)/%.cpp | $(IMGUI_DIR)/imgui.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(IMGUI_DIR)/imgui.cpp:
	@mkdir -p third_party
	curl -fsSL https://codeload.github.com/ocornut/imgui/tar.gz/refs/tags/$(IMGUI_TAG) \
	    | tar xz -C third_party
	mv third_party/imgui-$(IMGUI_TAG:v%=%) $(IMGUI_DIR)

build/telex_test: test/telex_test.cpp src/telex.cpp include/telex.h
	@mkdir -p build
	$(CXX) -O2 -std=c++20 -Wall -Iinclude test/telex_test.cpp src/telex.cpp -o $@

test: build/telex_test
	./build/telex_test

clean:
	rm -rf build evkey

.PHONY: all test clean
