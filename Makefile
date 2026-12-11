# SPDX-License-Identifier: BSD-3-Clause
# Host build of the kext-safe code: tests, the kernel-flags compile check, the mode tool, and the rung-1 kext bundle
# (ADR-0001 Decision 9). Nothing here loads a kext or writes outside build/.

CXX      ?= clang++
BUILD    := build
SRCS     := $(wildcard src/framebuffer/edid/*.cpp src/framebuffer/link/*.cpp src/framebuffer/display/*.cpp \
              src/framebuffer/color/*.cpp src/framebuffer/vbios/*.cpp) src/controller/Identify.cpp
HDRS     := $(wildcard src/framebuffer/*/*.h src/controller/*.h tests/host/*.h tools/edidtool/*.h)
TESTS    := $(wildcard tests/host/*.cpp) tools/edidtool/linux_capture.cpp
# The Q7b probe (ADR-0001 Q7b, test-only, its own bundle): its pure logic is host-tested and kext-checked with the rest;
# its IOKit classes are built only by `make q7probe`, never into RyzentoshGPU.kext.
Q7_PURE  := src/q7probe/Q7Logic.cpp
Q7_HDRS  := $(wildcard src/q7probe/*.h)
WARN     := -Wall -Wextra -Werror -Wshadow
STRICT   := $(WARN) -Wconversion -Wsign-conversion -fno-exceptions -fno-rtti -Wframe-larger-than=1024
STD      := -std=gnu++17

SDK      := $(shell xcrun --sdk macosx --show-sdk-path 2>/dev/null)
KERNEL_H := $(SDK)/System/Library/Frameworks/Kernel.framework/Headers

# The bridge captures live outside the repository: they contain the monitor's serial number.
RYZENTOSH_BRIDGE_DIR ?= $(wildcard $(HOME)/Projects/Ryzentosh/logs-local/bridge/0005-display-outputs)
export RYZENTOSH_BRIDGE_DIR

.PHONY: all test kextcheck kext symbols kclink analyze q7probe symbols-q7probe show live clean

all: test kextcheck

$(BUILD):
	@mkdir -p $@

# Unit tests and mutation fuzzing under ASan and UBSan.
$(BUILD)/host_tests: $(SRCS) $(Q7_PURE) $(TESTS) $(HDRS) $(Q7_HDRS) | $(BUILD)
	$(CXX) $(STD) $(WARN) -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -pthread $(SRCS) $(Q7_PURE) \
	  $(TESTS) -o $@

test: $(BUILD)/host_tests
	$(BUILD)/host_tests

# Compiles every kext-safe source with the kernel's flags and headers. Objects only.
KEXT_OBJS := $(patsubst src/%.cpp,$(BUILD)/kext/%.o,$(SRCS))
Q7_KEXT_OBJS := $(patsubst src/%.cpp,$(BUILD)/kext/%.o,$(Q7_PURE))
$(Q7_KEXT_OBJS): $(Q7_HDRS)
$(BUILD)/kext/%.o: src/%.cpp $(HDRS)
	@mkdir -p $(dir $@)
	$(CXX) $(STD) $(STRICT) -arch x86_64 -mkernel -fno-builtin -ffreestanding -nostdinc -DKERNEL -DKERNEL_PRIVATE \
	  -isysroot $(SDK) -I$(KERNEL_H) -isystem $(shell $(CXX) -print-resource-dir)/include -O2 -c $< -o $@

# No undefined symbol other than our own may remain: nothing from libc, libc++ or the runtime. The same rule for the
# Q7b probe's pure logic (not its IOKit classes), and the probe's personalities (tools/kext/check_q7probe_plist.py).
kextcheck: $(KEXT_OBJS) $(Q7_KEXT_OBJS)
	@xcrun ld -r $(KEXT_OBJS) -o $(BUILD)/kext/display.o
	@nm -u $(BUILD)/kext/display.o | grep -vE '^$$|___stack_chk_(fail|guard)|_memcpy|_memset|_bzero' && \
	  { echo "unexpected kernel dependency"; exit 1; } || echo "kextcheck: compiles with kernel flags, no unexpected dependencies"
	@! nm $(BUILD)/kext/display.o | grep -E '__GLOBAL__sub_I|__cxx_global' || { echo "static initializer"; exit 1; }
	@xcrun ld -r $(Q7_KEXT_OBJS) -o $(BUILD)/kext/q7probe.o
	@nm -u $(BUILD)/kext/q7probe.o | grep -vE '^$$|___stack_chk_(fail|guard)|_memcpy|_memset|_bzero' && \
	  { echo "q7probe: unexpected kernel dependency"; exit 1; } || echo "kextcheck: q7probe logic compiles with kernel flags, no unexpected dependencies"
	@! nm $(BUILD)/kext/q7probe.o | grep -E '__GLOBAL__sub_I|__cxx_global' || { echo "q7probe: static initializer"; exit 1; }
	@python3 -I tools/kext/check_q7probe_plist.py src/q7probe/Info.plist src/q7probe/Q7Logic.h

# The rung-1 kext (RyzentoshGPU.kext, OpenCore injection only). Only the sources it uses: the VBIOS parser, the
# identification logic and the IOKit class. -fapple-kext for the IOKit C++ ABI.
KEXT      := $(BUILD)/RyzentoshGPU.kext
KEXT_SRCS := src/framebuffer/vbios/AtomBios.cpp src/controller/Identify.cpp src/controller/RyzentoshGPUIdentify.cpp
KEXT_BIN_OBJS := $(patsubst src/%.cpp,$(BUILD)/kextbin/%.o,$(KEXT_SRCS)) $(BUILD)/kextbin/kext/kmod_info.o
KFLAGS    := -arch x86_64 -mkernel -fno-builtin -nostdinc -DKERNEL -isysroot $(SDK) -isystem $(KERNEL_H) \
             -isystem $(shell $(CXX) -print-resource-dir)/include -O2 -g -fdebug-prefix-map=$(CURDIR)=.
$(BUILD)/kextbin/%.o: src/%.cpp $(HDRS) Makefile
	@mkdir -p $(dir $@)
	$(CXX) $(STD) -fapple-kext $(STRICT) $(KFLAGS) -c $< -o $@
$(BUILD)/kextbin/kext/kmod_info.o: src/kext/kmod_info.c Makefile
	@mkdir -p $(dir $@)
	clang $(WARN) $(KFLAGS) -c $< -o $@

kext: $(KEXT)
$(KEXT): $(KEXT_BIN_OBJS) src/kext/Info.plist
	@rm -rf $@ && mkdir -p $@/Contents/MacOS
	ZERO_AR_DATE=1 $(CXX) -arch x86_64 -Xlinker -kext -Xlinker -oso_prefix -Xlinker $(CURDIR)/ -nostdlib -lkmodc++ -lkmod \
	  -lcc_kext -isysroot $(SDK) $(KEXT_BIN_OBJS) \
	  -o $@/Contents/MacOS/RyzentoshGPU
	@# The debug map stays in a local dSYM; the shipped binary keeps its symbol table (keepsyms) but no paths.
	dsymutil $@/Contents/MacOS/RyzentoshGPU -o $(BUILD)/RyzentoshGPU.kext.dSYM
	strip -S $@/Contents/MacOS/RyzentoshGPU
	@! nm -ap $@/Contents/MacOS/RyzentoshGPU | grep -E ' (SO|OSO) ' || { echo "kext: debug map left in the binary"; exit 1; }
	@! strings -a $@/Contents/MacOS/RyzentoshGPU | grep -q '/Users/' || { echo "kext: a home path in the binary"; exit 1; }
	cp src/kext/Info.plist $@/Contents/Info.plist
	plutil -lint -s $@/Contents/Info.plist
	@echo "kext: $@ (not signed; OpenCore injection does not need a signature)"

# Every undefined symbol of the kext is exported by a library its Info.plist declares, in the pinned KDK (local only).
KDK ?= /Library/Developer/KDKs/KDK_26.7.1_25G241.kdk
symbols: $(KEXT)
	tools/kext/check_symbols.sh $(KEXT) "$(KDK)"

# The Q7b probe (ADR-0001 Q7b, test-only): its own bundle RyzentoshQ7Probe.kext, unsigned, for the owner's one approved
# install into the dev install's auxiliary KC. Same flags and checks as the kext; nothing here installs or loads it.
Q7        := $(BUILD)/RyzentoshQ7Probe.kext
Q7_SRCS   := $(Q7_PURE) src/q7probe/RyzentoshQ7Probe.cpp
Q7_BIN_OBJS := $(patsubst src/%.cpp,$(BUILD)/q7bin/%.o,$(Q7_SRCS)) $(BUILD)/q7bin/q7probe/kmod_info.o
$(BUILD)/q7bin/%.o: src/%.cpp $(Q7_HDRS) Makefile
	@mkdir -p $(dir $@)
	$(CXX) $(STD) -fapple-kext $(STRICT) $(KFLAGS) -c $< -o $@
$(BUILD)/q7bin/q7probe/kmod_info.o: src/q7probe/kmod_info.c Makefile
	@mkdir -p $(dir $@)
	clang $(WARN) $(KFLAGS) -c $< -o $@

q7probe: $(Q7)
$(Q7): $(Q7_BIN_OBJS) src/q7probe/Info.plist
	@rm -rf $@ && mkdir -p $@/Contents/MacOS
	ZERO_AR_DATE=1 $(CXX) -arch x86_64 -Xlinker -kext -Xlinker -oso_prefix -Xlinker $(CURDIR)/ -nostdlib -lkmodc++ -lkmod \
	  -lcc_kext -isysroot $(SDK) $(Q7_BIN_OBJS) \
	  -o $@/Contents/MacOS/RyzentoshQ7Probe
	dsymutil $@/Contents/MacOS/RyzentoshQ7Probe -o $(BUILD)/RyzentoshQ7Probe.kext.dSYM
	strip -S $@/Contents/MacOS/RyzentoshQ7Probe
	@! nm -ap $@/Contents/MacOS/RyzentoshQ7Probe | grep -E ' (SO|OSO) ' || { echo "q7probe: debug map left in the binary"; exit 1; }
	@! strings -a $@/Contents/MacOS/RyzentoshQ7Probe | grep -q '/Users/' || { echo "q7probe: a home path in the binary"; exit 1; }
	cp src/q7probe/Info.plist $@/Contents/Info.plist
	plutil -lint -s $@/Contents/Info.plist
	@echo "q7probe: $@ (not signed: ship unsigned, ownback/Ryzentosh#85 RE §1)"
	@shasum -a 256 $@/Contents/MacOS/RyzentoshQ7Probe

symbols-q7probe: $(Q7)
	tools/kext/check_symbols.sh $(Q7) "$(KDK)"

# OpenCore's own linker on a copy of the boot KC (local only, see tools/kext/kclink.sh). Never touches /System.
kclink: $(KEXT)
	tools/kext/kclink.sh $(KEXT)

analyze: $(SRCS) $(HDRS) $(Q7_SRCS) $(Q7_HDRS)
	$(CXX) $(STD) --analyze -Xclang -analyzer-werror -Xclang -analyzer-output=text $(SRCS) $(Q7_PURE)
	$(CXX) $(STD) -fapple-kext $(KFLAGS) --analyze -Xclang -analyzer-werror -Xclang -analyzer-output=text \
	  src/controller/RyzentoshGPUIdentify.cpp -o /dev/null
	@for f in $(Q7_SRCS); do \
	  $(CXX) $(STD) -fapple-kext $(KFLAGS) --analyze -Xclang -analyzer-werror -Xclang -analyzer-output=text $$f -o /dev/null \
	    || exit 1; done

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
