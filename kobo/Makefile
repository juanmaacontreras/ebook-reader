# The add-on for the Kobo. Built with NickelTC, the toolchain that has the Kobo's own Qt (see README.md):
#   docker run --rm -v "$PWD:$PWD" -w "$PWD" ghcr.io/pgaskin/nickeltc:1 make -j8
CROSS   = arm-nickel-linux-gnueabihf-
CC      = $(CROSS)gcc
CXX     = $(CROSS)g++
SYSROOT = $(shell $(CC) -print-sysroot)
B       = build
QT      = Qt5Core Qt5Gui Qt5Widgets Qt5Network Qt5Sql
VERSION = $(shell cat VERSION)

FLAGS    = -O2 -march=armv7-a -mtune=cortex-a8 -mfpu=neon -mfloat-abi=hard -mthumb -fPIC -pthread -fvisibility=hidden -Wall -Wextra -DVERSION='"$(VERSION)"'
CXXFLAGS = -std=gnu++11 -fno-exceptions $(FLAGS) $(shell $(CROSS)pkg-config --cflags $(QT)) -Wno-missing-field-initializers
LIBS     = $(shell $(CROSS)pkg-config --libs $(QT)) -pthread -ldl -lz

UI      = $(patsubst src/%.cc,$(B)/%.o,$(wildcard src/ui/*.cc)) $(B)/fonts.o

all: $(B)/gallery

$(B)/gallery: $(B)/gallery.o $(UI)
	$(CXX) -o $@ $^ $(LIBS)

$(B)/gallery.o: gallery/gallery.cc $(wildcard src/ui/*.h)
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c $< -o $@
$(B)/%.o: src/%.cc $(wildcard src/*/*.h) $(wildcard src/ui/*.inc)
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c $< -o $@
$(B)/fonts.cc: res/atril.qrc $(wildcard res/fonts/*.ttf)
	@mkdir -p $(@D)
	rcc -no-compress -name atril $< -o $@
$(B)/fonts.o: $(B)/fonts.cc
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -rf $(B)
.PHONY: all clean
