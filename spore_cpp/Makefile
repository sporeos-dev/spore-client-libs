# Copyright 2026 Matt Harrison
# SPDX-License-Identifier: Apache-2.0

.DEFAULT_GOAL := check

ifeq ($(OS),Windows_NT)
  HOST_OS := Windows_NT
  HOST_ARCH := $(PROCESSOR_ARCHITECTURE)
else
  HOST_OS := $(shell uname -s)
  HOST_ARCH := $(shell uname -m)
endif

ifneq ($(filter arm64 ARM64 aarch64,$(HOST_ARCH)),)
  ARCH := arm
else ifneq ($(filter x86_64 amd64 AMD64,$(HOST_ARCH)),)
  ARCH := intel
endif

ifdef ARCH
  ifeq ($(HOST_OS),Darwin)
    PLATFORM ?= macos-$(ARCH)
  else ifeq ($(HOST_OS),Linux)
    PLATFORM ?= linux-$(ARCH)
  else ifneq ($(filter Windows_NT MINGW% MSYS%,$(HOST_OS)),)
    PLATFORM ?= windows-$(ARCH)
  endif
endif

DIST := $(abspath ../dist)
INCLUDES := -Iinclude -I../spore_c/include
HEADERS := include/spore_cpp.h ../spore_c/include/spore_c.h Makefile
COMPILE_FLAGS := -std=c++17

ifneq ($(filter macos-arm macos-intel,$(PLATFORM)),)
  ifeq ($(origin CXX),default)
    CXX := clang++
  endif
  COMPILE_FLAGS += -arch $(if $(filter macos-arm,$(PLATFORM)),arm64,x86_64) -fPIC
  SHARED_FLAGS = -dynamiclib -Wl,-install_name,@rpath/$(notdir $@)
  EXAMPLE_RPATH := -Wl,-rpath,@loader_path
  SHARED_RELEASE := $(DIST)/libspore_cpp.dylib
  SHARED_DEBUG := $(DIST)/libspore_cpp_d.dylib
else ifneq ($(filter linux-arm linux-intel,$(PLATFORM)),)
  COMPILE_FLAGS += -fPIC -pthread
  SHARED_FLAGS = -shared -Wl,--no-undefined -Wl,-soname,$(notdir $@)
  SYSTEM_LIBS := -pthread
  EXAMPLE_RPATH := -Wl,-rpath,'$$ORIGIN'
  SHARED_RELEASE := $(DIST)/libspore_cpp.so
  SHARED_DEBUG := $(DIST)/libspore_cpp_d.so
else ifneq ($(filter windows-arm windows-intel,$(PLATFORM)),)
  WINDOWS := 1
  EXEEXT := .exe
  SYSTEM_LIBS := -lws2_32
  SHARED_RELEASE := $(DIST)/spore_cpp.dll
  SHARED_DEBUG := $(DIST)/spore_cpp_d.dll
  IMPORT_RELEASE := $(DIST)/libspore_cpp.dll.a
  IMPORT_DEBUG := $(DIST)/libspore_cpp_d.dll.a
else
  $(error Unsupported platform: $(HOST_OS) $(HOST_ARCH) (PLATFORM='$(PLATFORM)'))
endif

PARSER_RELEASE := $(DIST)/libspore_parser.a
PARSER_DEBUG := $(DIST)/libspore_parser_d.a
C_RELEASE := $(DIST)/libspore_c.a
C_DEBUG := $(DIST)/libspore_c_d.a
STATIC_RELEASE := $(DIST)/libspore_cpp.a
STATIC_DEBUG := $(DIST)/libspore_cpp_d.a
EXAMPLE_STATIC := $(DIST)/spore_cpp_example_static$(EXEEXT)
EXAMPLE_SHARED := $(DIST)/spore_cpp_example_shared$(EXEEXT)
EXAMPLE_SHARED_LIB := $(or $(IMPORT_RELEASE),$(SHARED_RELEASE))

.PHONY: all check test release debug clean FORCE

all: check

check: release test

release: $(STATIC_RELEASE) $(SHARED_RELEASE) $(IMPORT_RELEASE)
debug: $(STATIC_DEBUG) $(SHARED_DEBUG) $(IMPORT_DEBUG)

test: $(EXAMPLE_STATIC) $(EXAMPLE_SHARED)
	@"$(EXAMPLE_STATIC)"
	@"$(EXAMPLE_SHARED)"

source/spore_cpp.o: source/spore_cpp.cpp $(HEADERS)
	$(CXX) $(COMPILE_FLAGS) $(INCLUDES) $(CPPFLAGS) $(CXXFLAGS) -O2 -DNDEBUG -c $< -o $@

source/spore_cpp_d.o: source/spore_cpp.cpp $(HEADERS)
	$(CXX) $(COMPILE_FLAGS) $(INCLUDES) $(CPPFLAGS) $(CXXFLAGS) -g -O0 -DDEBUG -c $< -o $@

$(STATIC_RELEASE): source/spore_cpp.o | $(DIST)
	$(AR) rcs $@ $^

$(STATIC_DEBUG): source/spore_cpp_d.o | $(DIST)
	$(AR) rcs $@ $^

ifdef WINDOWS
$(SHARED_RELEASE) $(IMPORT_RELEASE) &: source/spore_cpp.o $(C_RELEASE) $(PARSER_RELEASE) | $(DIST)
	$(CXX) $(COMPILE_FLAGS) $(LDFLAGS) -shared -Wl,--out-implib,$(IMPORT_RELEASE) -o $(SHARED_RELEASE) $^ $(SYSTEM_LIBS) $(LDLIBS)

$(SHARED_DEBUG) $(IMPORT_DEBUG) &: source/spore_cpp_d.o $(C_DEBUG) $(PARSER_DEBUG) | $(DIST)
	$(CXX) $(COMPILE_FLAGS) $(LDFLAGS) -shared -Wl,--out-implib,$(IMPORT_DEBUG) -o $(SHARED_DEBUG) $^ $(SYSTEM_LIBS) $(LDLIBS)
else
$(SHARED_RELEASE): source/spore_cpp.o $(C_RELEASE) $(PARSER_RELEASE) | $(DIST)
	$(CXX) $(COMPILE_FLAGS) $(LDFLAGS) $(SHARED_FLAGS) -o $@ $^ $(SYSTEM_LIBS) $(LDLIBS)

$(SHARED_DEBUG): source/spore_cpp_d.o $(C_DEBUG) $(PARSER_DEBUG) | $(DIST)
	$(CXX) $(COMPILE_FLAGS) $(LDFLAGS) $(SHARED_FLAGS) -o $@ $^ $(SYSTEM_LIBS) $(LDLIBS)
endif

$(EXAMPLE_STATIC): examples/quickstart.cpp $(STATIC_RELEASE) $(C_RELEASE) $(PARSER_RELEASE) | $(DIST)
	$(CXX) $(COMPILE_FLAGS) $(INCLUDES) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) -o $@ $^ $(SYSTEM_LIBS) $(LDLIBS)

$(EXAMPLE_SHARED): examples/quickstart.cpp $(EXAMPLE_SHARED_LIB) | $(SHARED_RELEASE)
	$(CXX) $(COMPILE_FLAGS) $(INCLUDES) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $(EXAMPLE_RPATH) -o $@ $^ $(SYSTEM_LIBS) $(LDLIBS)

# Let the owning Makefiles decide which dependency objects need rebuilding.
$(PARSER_RELEASE) $(PARSER_DEBUG): FORCE | $(DIST)
	+$(MAKE) -C ../parser -f Makefile.$(PLATFORM) $@

$(C_RELEASE) $(C_DEBUG): FORCE | $(DIST)
	+$(MAKE) -C ../spore_c -f Makefile.$(PLATFORM) $@

FORCE:

CLEAN_FILES := $(STATIC_RELEASE) $(STATIC_DEBUG) $(SHARED_RELEASE) $(SHARED_DEBUG) \
               $(IMPORT_RELEASE) $(IMPORT_DEBUG) $(EXAMPLE_STATIC) $(EXAMPLE_SHARED) \
               source/spore_cpp.o source/spore_cpp_d.o

ifdef WINDOWS
$(DIST):
	@powershell.exe -NoProfile -Command "New-Item -ItemType Directory -Force -Path '$(subst /,\,$@)' -ErrorAction Stop | Out-Null"

clean:
	@powershell.exe -NoProfile -Command "$(foreach file,$(CLEAN_FILES),if (Test-Path -LiteralPath '$(subst /,\,$(file))' -ErrorAction Stop) { Remove-Item -LiteralPath '$(subst /,\,$(file))' -Force -ErrorAction Stop };)"
else
$(DIST):
	@mkdir -p "$@"

clean:
	@rm -f $(CLEAN_FILES)
endif
