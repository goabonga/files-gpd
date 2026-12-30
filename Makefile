# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Chris <goabonga@pm.me>

CC      ?= cc
ifeq ($(origin CXX),default)
CXX := $(if $(findstring clang,$(CC)),clang++,g++)
endif
PKG_CONFIG ?= pkg-config
CTUI_CFLAGS = $(shell $(PKG_CONFIG) --cflags "ctui >= 0.2.0")
CTUI_LIBS = $(shell $(PKG_CONFIG) --libs "ctui >= 0.2.0")
JSON_CFLAGS = $(shell $(PKG_CONFIG) --cflags json-c)
JSON_LIBS = $(shell $(PKG_CONFIG) --libs json-c)
MAGIC_CFLAGS = $(shell $(PKG_CONFIG) --cflags libmagic)
MAGIC_LIBS = $(shell $(PKG_CONFIG) --libs libmagic)
ARCHIVE_CFLAGS = $(shell $(PKG_CONFIG) --cflags libarchive)
ARCHIVE_LIBS = $(shell $(PKG_CONFIG) --libs libarchive)
AV_CFLAGS = $(shell $(PKG_CONFIG) --cflags libavformat libavcodec libswscale libavutil)
AV_LIBS = $(shell $(PKG_CONFIG) --libs libavformat libavcodec libswscale libavutil)
HIGHLIGHT_CFLAGS = $(shell $(PKG_CONFIG) --cflags source-highlight)
HIGHLIGHT_LIBS = $(shell $(PKG_CONFIG) --libs source-highlight)
CPPFLAGS += -D_POSIX_C_SOURCE=200809L -Iinclude $(CTUI_CFLAGS) $(JSON_CFLAGS) $(MAGIC_CFLAGS) $(ARCHIVE_CFLAGS) $(AV_CFLAGS) $(HIGHLIGHT_CFLAGS)
LDLIBS  += $(CTUI_LIBS) $(JSON_LIBS) $(MAGIC_LIBS) $(ARCHIVE_LIBS) $(AV_LIBS) $(HIGHLIGHT_LIBS)
CFLAGS  ?= -O2
# Pass WERROR= to build with warnings only (what a package build does).
WERROR  ?= -Werror
CFLAGS  += -std=c11 -Wall -Wextra -Wpedantic $(WERROR)
CXXFLAGS ?= -O2
CXXFLAGS += -std=c++11 -Wall -Wextra -Wpedantic $(WERROR)
PREFIX  ?= /usr/local
PYTHON  ?= python3
SANITIZE ?= address,undefined
LANGUAGES := $(sort $(wildcard data/*.lang)) data/lang.map
SOURCES := $(wildcard src/*.c src/*.cpp include/*.h tests/*.c tests/*.h)
HEADERS := $(wildcard include/*.h)
BUILD   := build

APP_SOURCES := $(sort $(wildcard src/*.c))
CXX_SOURCES := $(sort $(wildcard src/*.cpp))
LIB_OBJ := $(filter-out $(BUILD)/main.o,$(APP_SOURCES:src/%.c=$(BUILD)/%.o)) \
	$(CXX_SOURCES:src/%.cpp=$(BUILD)/%.o)

.PHONY: all help test format format-check lint clean install uninstall

all: $(BUILD)/files ## Build files (default target).

$(BUILD)/files: $(BUILD)/main.o $(LIB_OBJ)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD)/%.o: src/%.cpp $(HEADERS) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c -o $@ $<

$(BUILD)/%.o: src/%.c $(HEADERS) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

$(BUILD):
	mkdir -p $@

# Unit and terminal tests, built with the address and undefined behaviour
# sanitizers. Non-PIE keeps the executables outside the ASan shadow range on
# hardened kernels. Disable them with `make test SANITIZE=` where the
# platform rejects them.
TEST_FLAGS = -g -fno-pie $(if $(SANITIZE),-fsanitize=$(SANITIZE) -fno-sanitize-recover=all)
TEST_LIB_OBJ := $(LIB_OBJ:$(BUILD)/%=$(BUILD)/test/%)
UNIT_TESTS := $(patsubst tests/%.c,$(BUILD)/test/%,$(sort $(wildcard tests/test_*.c)))

test: $(UNIT_TESTS) $(BUILD)/test/files ## Run the unit and terminal tests.
	@for t in $(UNIT_TESTS); do echo "$$t"; FILES_DATADIR=$(CURDIR)/data $$t || exit 1; done
	FILES_DATADIR=$(CURDIR)/data $(PYTHON) tests/test_files.py $(BUILD)/test/files

$(BUILD)/test $(BUILD)/test/unit:
	mkdir -p $@

$(BUILD)/test/%.o: src/%.c $(HEADERS) | $(BUILD)/test
	$(CC) $(CPPFLAGS) $(CFLAGS) $(TEST_FLAGS) -c -o $@ $<

$(BUILD)/test/%.o: src/%.cpp $(HEADERS) | $(BUILD)/test
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(TEST_FLAGS) -c -o $@ $<

$(BUILD)/test/unit/%.o: tests/%.c $(HEADERS) | $(BUILD)/test/unit
	$(CC) $(CPPFLAGS) $(CFLAGS) $(TEST_FLAGS) -c -o $@ $<

$(BUILD)/test/files: $(BUILD)/test/main.o $(TEST_LIB_OBJ)
	$(CXX) $(CXXFLAGS) $(TEST_FLAGS) -no-pie $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD)/test/test_%: $(BUILD)/test/unit/test_%.o $(TEST_LIB_OBJ)
	$(CXX) $(CXXFLAGS) $(TEST_FLAGS) -no-pie $(LDFLAGS) -o $@ $^ $(LDLIBS)

format: ## Format the sources with clang-format.
	clang-format -i $(SOURCES)

format-check: ## Check the formatting without modifying files.
	clang-format --dry-run -Werror $(SOURCES)

lint: ## Analyse the sources with clang-tidy.
	clang-tidy --quiet $(filter %.c,$(SOURCES)) -- -std=c11 $(CPPFLAGS)
	clang-tidy --quiet $(CXX_SOURCES) -- -std=c++11 $(CPPFLAGS)

install: all ## Install files, its manual page and its language definitions under PREFIX, honouring DESTDIR.
	install -Dm755 $(BUILD)/files $(DESTDIR)$(PREFIX)/bin/files
	install -Dm644 doc/files.1 $(DESTDIR)$(PREFIX)/share/man/man1/files.1
	install -Dm644 $(LANGUAGES) -t $(DESTDIR)$(PREFIX)/share/files

uninstall: ## Remove the files installed under PREFIX.
	rm -f $(DESTDIR)$(PREFIX)/bin/files
	rm -f $(DESTDIR)$(PREFIX)/share/man/man1/files.1
	rm -rf $(DESTDIR)$(PREFIX)/share/files

clean: ## Remove build artifacts.
	rm -rf $(BUILD)

help: ## Show the targets and the build options.
	@printf 'Usage: make [target] [VARIABLE=value ...]\n\nTargets:\n'
	@awk 'BEGIN {FS = ":.*## "} /^[a-zA-Z_-]+:.*## / {printf "  %-14s %s\n", $$1, $$2}' $(MAKEFILE_LIST)
	@printf '\nOptions:\n'
	@printf '  %-14s %s\n' \
		'CC' 'C compiler (default: cc).' \
		'CXX' 'C++ compiler of the bridges (g++, or clang++ with CC=clang).' \
		'CFLAGS' 'C compiler flags (default: -O2 plus the required C11 flags).' \
		'CXXFLAGS' 'C++ compiler flags (default: -O2 plus the required C++11 flags).' \
		'CPPFLAGS' 'Preprocessor flags; the dependency flags are added.' \
		'LDFLAGS' 'Linker flags.' \
		'LDLIBS' 'Libraries; the dependency libraries are added.' \
		'WERROR' 'Flag turning warnings into errors (default: -Werror; empty keeps them warnings).' \
		'PKG_CONFIG' 'pkg-config executable (default: pkg-config).' \
		'PREFIX' 'Installation prefix (default: /usr/local).' \
		'DESTDIR' 'Installation staging directory.' \
		'PYTHON' 'Python 3 executable of the terminal tests (default: python3).' \
		'SANITIZE' 'Test sanitizers (default: address,undefined; empty disables them).'
