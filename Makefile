RL = deps/raylib-5.5/src
FLAGS = -std=gnu11 -O3 -Wall -Wextra -Wno-unused-function -Wno-missing-field-initializers -I$(RL) -Isrc
COMMON = src/net.c src/core.c src/photo.c src/platform.c
SRC = src/app.c $(COMMON)
HEADERS = $(wildcard src/*.h)
LIBS = $(RL)/libraylib.a
ifeq ($(OS),Windows_NT)
CC = gcc
BIN = build/QuickGit/QuickGit.exe
GUI = -mwindows
LIBS += -ljson-c -lcurl -lwinpthread -lopengl32 -lgdi32 -lwinmm -lshell32 -ladvapi32
else ifeq ($(shell uname -s),Darwin)
CC = clang
JSON = $(shell brew --prefix json-c)
FLAGS += -D_DARWIN_C_SOURCE -I$(JSON)/include
LIBS += $(JSON)/lib/libjson-c.a -lcurl -framework Cocoa -framework IOKit -framework OpenGL -framework CoreVideo -framework CoreFoundation -framework ImageIO -framework CoreGraphics
BIN = QuickGit.app/Contents/MacOS/QuickGit
MAC = yes
else
FLAGS += -D_GNU_SOURCE
BIN = build/QuickGit/quickgit
LIBS += -ljson-c -lcurl -lm -lpthread -ldl -lGL -lX11 -lrt
endif

.PHONY: all test sanitize switch-test icon
all: $(BIN)
$(BIN): $(SRC) $(HEADERS) $(RL)/libraylib.a assets/* Info.plist Makefile
ifdef MAC
	mkdir -p QuickGit.app/Contents/MacOS QuickGit.app/Contents/Resources
	cp assets/* QuickGit.app/Contents/Resources/
	cp Info.plist QuickGit.app/Contents/
else
	mkdir -p build/QuickGit/assets
	cp assets/*.ttf assets/*.txt build/QuickGit/assets/
ifeq ($(OS),Windows_NT)
	cp /etc/ssl/certs/ca-bundle.crt build/QuickGit/assets/curl-ca-bundle.crt
endif
endif
	$(CC) $(FLAGS) $(SRC) $(LIBS) $(GUI) -o $@
ifdef MAC
	codesign -f -s - QuickGit.app
endif
$(RL)/libraylib.a:
	./deps.sh
test: all
	$(CC) $(FLAGS) tests/test.c $(COMMON) $(LIBS) -o deps/test
	./deps/test
icon:
	$(CC) $(FLAGS) tests/icon.c $(LIBS) -o deps/icon
	./deps/icon
	mkdir -p deps/QuickGit.iconset
	for size in 16 32 128 256 512; do \
		sips -z $$size $$size deps/icon.png --out deps/QuickGit.iconset/icon_$${size}x$${size}.png >/dev/null; \
		sips -z $$((size*2)) $$((size*2)) deps/icon.png --out deps/QuickGit.iconset/icon_$${size}x$${size}@2x.png >/dev/null; done
	iconutil -c icns deps/QuickGit.iconset -o assets/QuickGit.icns
sanitize: all
	$(CC) $(FLAGS) -O1 -g -fsanitize=address,undefined tests/test.c $(COMMON) $(LIBS) -o deps/sanitize
	./deps/sanitize
switch-test: all
	$(CC) $(FLAGS) -Wno-unused-function tests/switch.c $(COMMON) $(LIBS) -o deps/switch
	./deps/switch
