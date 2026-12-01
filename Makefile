# SPDX-License-Identifier: BSD-3-Clause
# Host build of the kext-safe display code: tests, the kernel-flags compile check, and the mode tool.
# Nothing here builds or loads a kext.

CXX      ?= clang++
BUILD    := build
SRCS     := $(wildcard src/framebuffer/edid/*.cpp src/framebuffer/link/*.cpp src/framebuffer/display/*.cpp \
              src/framebuffer/color/*.cpp src/framebuffer/vbios/*.cpp)
HDRS     := $(wildcard src/framebuffer/*/*.h tests/host/*.h tools/edidtool/*.h)
TESTS    := $(wildcard tests/host/*.cpp) tools/edidtool/linux_capture.cpp
WARN     := -Wall -Wextra -Werror -Wshadow
STRICT   := $(WARN) -Wconversion -Wsign-conversion -fno-exceptions -fno-rtti -Wframe-larger-than=1024
STD      := -std=gnu++17

SDK      := $(shell xcrun --sdk macosx --show-sdk-path 2>/dev/null)
KERNEL_H := $(SDK)/System/Library/Frameworks/Kernel.framework/Headers

# The bridge captures live outside the repository: they contain the monitor's serial number.
RYZENTOSH_BRIDGE_DIR ?= $(wildcard $(HOME)/Projects/Ryzentosh/logs-local/bridge/0005-display-outputs)
export RYZENTOSH_BRIDGE_DIR

.PHONY: all test kextcheck analyze show live clean

all: test kextcheck

$(BUILD):
	@mkdir -p $@

# Unit tests and mutation fuzzing under ASan and UBSan.
$(BUILD)/host_tests: $(SRCS) $(TESTS) $(HDRS) | $(BUILD)
	$(CXX) $(STD) $(WARN) -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined $(SRCS) $(TESTS) -o $@

test: $(BUILD)/host_tests
	$(BUILD)/host_tests

# Compiles every kext-safe source with the kernel's flags and headers. Objects only.
KEXT_OBJS := $(patsubst src/%.cpp,$(BUILD)/kext/%.o,$(SRCS))
$(BUILD)/kext/%.o: src/%.cpp $(HDRS)
	@mkdir -p $(dir $@)
	$(CXX) $(STD) $(STRICT) -arch x86_64 -mkernel -fno-builtin -ffreestanding -nostdinc -DKERNEL -DKERNEL_PRIVATE \
	  -isysroot $(SDK) -I$(KERNEL_H) -isystem $(shell $(CXX) -print-resource-dir)/include -O2 -c $< -o $@

# No undefined symbol other than our own may remain: nothing from libc, libc++ or the runtime.
kextcheck: $(KEXT_OBJS)
	@xcrun ld -r $(KEXT_OBJS) -o $(BUILD)/kext/display.o
	@nm -u $(BUILD)/kext/display.o | grep -vE '^$$|___stack_chk_(fail|guard)|_memcpy|_memset|_bzero' && \
	  { echo "unexpected kernel dependency"; exit 1; } || echo "kextcheck: compiles with kernel flags, no unexpected dependencies"
	@! nm $(BUILD)/kext/display.o | grep -E '__GLOBAL__sub_I|__cxx_global' || { echo "static initializer"; exit 1; }

analyze: $(SRCS) $(HDRS)
	$(CXX) $(STD) --analyze -Xclang -analyzer-werror -Xclang -analyzer-output=text $(SRCS)

$(BUILD)/edid-modes: $(SRCS) tools/edidtool/edid_modes.cpp tools/edidtool/linux_capture.cpp $(HDRS) | $(BUILD)
	$(CXX) $(STD) $(WARN) -O2 -g $(SRCS) tools/edidtool/edid_modes.cpp tools/edidtool/linux_capture.cpp -framework IOKit -framework CoreFoundation \
	  -framework CoreGraphics -o $@

# Our mode lists, HDR and VRR next to what Linux reported for the same monitor.
show: $(BUILD)/edid-modes
	@if [ -z "$(RYZENTOSH_BRIDGE_DIR)" ] || [ ! -d "$(RYZENTOSH_BRIDGE_DIR)" ]; then \
	  echo "make show: the bridge 0005 captures are missing ($(or $(RYZENTOSH_BRIDGE_DIR),~/Projects/Ryzentosh/logs-local/bridge/0005-display-outputs))."; \
	  echo "They aren't in the repository because they contain the monitor's serial number. Set RYZENTOSH_BRIDGE_DIR to their directory."; \
	  echo "'make live' works without them."; exit 2; fi
	@$(BUILD)/edid-modes --bridge "$(RYZENTOSH_BRIDGE_DIR)"

# The EDID macOS has right now, read from the IORegistry.
live: $(BUILD)/edid-modes
	@$(BUILD)/edid-modes --live

clean:
	rm -rf $(BUILD)
