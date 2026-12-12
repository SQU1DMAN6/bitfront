.DEFAULT_GOAL := all

# Toolchain and configuration
CC = gcc
PKG_CONFIG ?= pkg-config
CLANG_FORMAT ?= clang-format
PYTHON ?= python3
GDB ?= gdb
EVIDENCE_DIR ?= evidence
GRAPHICS_EVIDENCE ?= $(EVIDENCE_DIR)/graphics-3/tests/graphics
FOUNDATION_EVIDENCE ?= $(EVIDENCE_DIR)/gameplay-foundation-1
MOVEMENT_EVIDENCE ?= $(EVIDENCE_DIR)/graphics-3/tests/movement
MODE ?= release
OUT := build/$(MODE)
APP := $(OUT)/bitfront
CPPFLAGS += -I$(OUT)
CFLAGS += -std=c17 -Wall -Wextra -Wpedantic -Wshadow -MMD -MP
ifeq ($(MODE),debug)
CFLAGS += -O0 -g3
else
CFLAGS += -O2 -g
endif
SDL_FLAGS = $(shell $(PKG_CONFIG) --cflags sdl3 gl libjpeg)
SDL_LIBS = $(shell $(PKG_CONFIG) --libs sdl3 gl libjpeg)
SOURCES := $(shell find src -name '*.c' | sort)
OBJECTS := $(SOURCES:src/%.c=$(OUT)/%.o)
HEADERS := $(wildcard include/*.h) $(shell find src -name '*.h' | sort)
TEST_OBJECTS = $(filter $(OUT)/math/% $(OUT)/geometry/% $(OUT)/world/% $(OUT)/physics/% $(OUT)/camera/% $(OUT)/character/% $(OUT)/core/log.o,$(OBJECTS))

# Public targets
.PHONY: all build run debug test test-graphics test-movement test-foundation clean help check-deps check-format
all: build
build: $(APP)
run: $(APP)
	./$(APP) $(ARGS)
debug:
	$(MAKE) MODE=debug build
	$(GDB) --args ./build/debug/bitfront $(ARGS)
test: test-movement test-graphics
test-movement: $(APP) $(OUT)/unit
	@mkdir -p "$(MOVEMENT_EVIDENCE)/test-results"
	@status=0; ./$(OUT)/unit > "$(MOVEMENT_EVIDENCE)/test-results/unit.txt" 2>&1 || status=$$?; \
	  cat "$(MOVEMENT_EVIDENCE)/test-results/unit.txt"; exit $$status
	@status=0; $(PYTHON) tests/gameplay.py ./$(APP) "$(MOVEMENT_EVIDENCE)" \
	  > "$(MOVEMENT_EVIDENCE)/test-results/gameplay.txt" 2>&1 || status=$$?; \
	  cat "$(MOVEMENT_EVIDENCE)/test-results/gameplay.txt"; exit $$status
	@status=0; $(PYTHON) tests/traversal.py ./$(APP) "$(MOVEMENT_EVIDENCE)" \
	  > "$(MOVEMENT_EVIDENCE)/test-results/traversal.txt" 2>&1 || status=$$?; \
	  cat "$(MOVEMENT_EVIDENCE)/test-results/traversal.txt"; exit $$status
	@status=0; $(PYTHON) tests/contacts.py ./$(APP) "$(MOVEMENT_EVIDENCE)/contacts" \
	  > "$(MOVEMENT_EVIDENCE)/test-results/contacts.txt" 2>&1 || status=$$?; \
	  cat "$(MOVEMENT_EVIDENCE)/test-results/contacts.txt"; exit $$status
test-graphics: $(APP)
	@mkdir -p "$(GRAPHICS_EVIDENCE)/test-results"
	@status=0; $(PYTHON) tests/graphics.py ./$(APP) "$(GRAPHICS_EVIDENCE)" \
	  > "$(GRAPHICS_EVIDENCE)/test-results/graphics.txt" 2>&1 || status=$$?; \
	  cat "$(GRAPHICS_EVIDENCE)/test-results/graphics.txt"; exit $$status
test-foundation: $(APP) $(OUT)/unit
	./$(OUT)/unit
	$(PYTHON) tests/foundation.py ./$(APP) "$(FOUNDATION_EVIDENCE)"
check-format:
	$(CLANG_FORMAT) --dry-run --Werror $(SOURCES) $(HEADERS) $(wildcard tests/*.c)
clean:
	rm -rf build
help:
	@printf '%s\n' 'make build        Build the release executable' \
	  'make run          Explore the battlefield (ARGS="--scene trench" for the original map)' \
	  'make debug        Build and launch the debug executable in GDB' \
	  'make test         Run unit and input-driven tests, retaining evidence' \
	  'make test-movement Run the traversal and gameplay replays' \
	  'make test-graphics Run the graphics and asset replays' \
	  'make test-foundation Run the battlefield and character input replays' \
	  'make check-format Check C formatting' \
	  'make clean        Remove build outputs' \
	  'make help         Show targets'

# Dependencies and compilation
check-deps:
	@$(PKG_CONFIG) --exists 'sdl3 >= 3.4.0' gl libjpeg || { \
	  printf '%s\n' 'Install SDL3 >= 3.4 OpenGL and libjpeg development packages.' >&2; exit 1; }

$(APP): $(OBJECTS)
	$(CC) $(LDFLAGS) $^ $(SDL_LIBS) -lm $(LDLIBS) -o $@

$(OUT)/unit: $(OUT)/tests/unit.o $(TEST_OBJECTS)
	$(CC) $(LDFLAGS) $^ -lm $(LDLIBS) -o $@

$(OUT)/%.o: src/%.c | check-deps
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(SDL_FLAGS) $(CFLAGS) -c $< -o $@

$(OUT)/tests/unit.o: tests/unit.c | check-deps
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(OUT)/renderer/renderer.o: $(OUT)/shaders.inc

SHADERS := shaders/basic.vert shaders/basic.frag shaders/shadow.vert shaders/shadow.frag shaders/post.vert shaders/post.frag

$(OUT)/shaders.inc: $(SHADERS) Makefile
	@mkdir -p $(@D)
	@awk 'FNR==1 { if (NR>1) print "};"; \
	  name=FILENAME; sub(/^.*\//,"",name); sub(/\./,"_",name); \
	  print "static const char *const " name "[] = {" } \
	  { print "\"" $$0 "\\n\"," } END { print "};" }' $(SHADERS) > $@

-include $(OBJECTS:.o=.d) $(OUT)/tests/unit.d
