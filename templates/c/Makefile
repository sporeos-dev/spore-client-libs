ifeq ($(OS),Windows_NT)
	HOST_OS := Windows_NT
	HOST_ARCH := $(PROCESSOR_ARCHITECTURE)
else
	HOST_OS := $(shell uname -s)
	HOST_ARCH := $(shell uname -m)
endif

ifeq ($(HOST_OS),Darwin)
	ifeq ($(HOST_ARCH),arm64)
		PLATFORM := macos-arm
	else ifeq ($(HOST_ARCH),x86_64)
		PLATFORM := macos-intel
	endif
else ifeq ($(HOST_OS),Linux)
	ifneq ($(filter x86_64 amd64,$(HOST_ARCH)),)
		PLATFORM := linux-intel
	else ifneq ($(filter aarch64 arm64,$(HOST_ARCH)),)
		PLATFORM := linux-arm
	endif
else ifneq ($(filter Windows_NT MINGW% MSYS%,$(HOST_OS)),)
	ifneq ($(filter ARM64 arm64 aarch64,$(HOST_ARCH)),)
		PLATFORM := windows-arm
	else ifneq ($(filter AMD64 amd64 x86_64,$(HOST_ARCH)),)
		PLATFORM := windows-intel
	endif
endif

ifndef PLATFORM
$(error Unsupported host platform: $(HOST_OS) $(HOST_ARCH))
endif

.PHONY: all clean

all clean:
	@$(MAKE) -f Makefile.$(PLATFORM) $@
