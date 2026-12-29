# The add-on for the Kobo. Built with NickelTC, the toolchain that has the Kobo's own Qt (see README.md):
#   docker run --rm -v "$PWD:$PWD" -w "$PWD" ghcr.io/pgaskin/nickeltc:1 make -j8
CROSS   = arm-nickel-linux-gnueabihf-
CC      = $(CROSS)gcc
CXX     = $(CROSS)g++
SYSROOT = $(shell $(CC) -print-sysroot)
B       = build
QT      = Qt5Core Qt5Gui Qt5Widgets Qt5Network Qt5Sql
VERSION = $(shell head -1 VERSION)

FLAGS    = -O2 -march=armv7-a -mtune=cortex-a8 -mfpu=neon -mfloat-abi=hard -mthumb -fPIC -pthread -fvisibility=hidden -Wall -Wextra -DVERSION='"$(VERSION)"'
CXXFLAGS = -std=gnu++11 -fno-exceptions $(FLAGS) $(shell $(CROSS)pkg-config --cflags $(QT)) -I$(wildcard $(SYSROOT)/usr/include/QtGui/*/QtGui) -Wno-missing-field-initializers
LIBS     = $(shell $(CROSS)pkg-config --libs $(QT)) -pthread -ldl -lz

UI      = $(patsubst src/%.cc,$(B)/%.o,$(wildcard src/ui/*.cc)) $(B)/fonts.o

ADDON   = $(patsubst src/%.cc,$(B)/%.o,$(filter-out $(wildcard src/ui/*.cc),$(wildcard src/*/*.cc) src/main.cc)) $(B)/nh.o $(B)/nhplugin.o

all: KoboRoot.tgz

# What the Kobo installs by itself on its next start: one library, in the folder where Nickel looks for plugins.
KoboRoot.tgz: $(B)/libatril.so
	rm -rf $(B)/root; mkdir -p $(B)/root/usr/local/Kobo/imageformats
	$(CROSS)strip -o $(B)/root/usr/local/Kobo/imageformats/libatril.so $<
	tar czf $@ --owner=root --group=root --mtime=@0 --sort=name -C $(B)/root usr

$(B)/libatril.so: $(ADDON) $(UI)
	$(CXX) -shared -o $@ $^ -Wl,-soname,libatril.so -Wl,-rpath,/usr/local/Kobo -Wl,--no-undefined $(LIBS)

$(B)/nh.o: NickelHook/nh.c NickelHook/NickelHook.h
	@mkdir -p $(@D)
	$(CC) -std=gnu11 $(filter-out -Wall -Wextra,$(FLAGS)) -c $< -o $@
$(B)/nhplugin.o: NickelHook/nhplugin.h NickelHook/nhplugin.json
	@mkdir -p $(@D)
	moc $< -o $(B)/nhplugin.moc
	$(CXX) -xc++ $(CXXFLAGS) -Wno-unused-parameter -INickelHook -c $(B)/nhplugin.moc -o $@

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

gallery: $(B)/gallery

# What needs no Kobo, on this PC: its compiler and its Qt 5 (Debian and Ubuntu: qtbase5-dev).
TESTS_CXX = g++
TESTS_PC  = pkg-config
TESTED    = src/atril/talk.cc src/atril/pace.cc src/atril/count.cc src/app/words.cc src/app/meaning.cc
$(B)/tests: test/test.cc $(TESTED) $(wildcard src/*/*.h)
	@mkdir -p $(@D)
	$(TESTS_CXX) -std=gnu++11 -O1 -fPIC -Wall -Wextra -DVERSION='"1"' $(shell $(TESTS_PC) --cflags Qt5Core Qt5Gui Qt5Widgets Qt5Sql) test/test.cc $(TESTED) -o $@ $(shell $(TESTS_PC) --libs Qt5Core Qt5Gui) -lz
test: $(B)/tests
	$(B)/tests

clean:
	rm -rf $(B) KoboRoot.tgz
.PHONY: all gallery test clean
