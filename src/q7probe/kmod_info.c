// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// The Q7b probe's kmod_info (its own bundle, com.ryzentosh.gpu.q7probe). libkmod's _start and _stop call _realmain and
// _antimain after the C++ runtime is set up: here they create and release the probe's symbols (RyzentoshQ7Probe.cpp).

#include <mach/mach_types.h>

extern kern_return_t _start(kmod_info_t *info, void *data);
extern kern_return_t _stop(kmod_info_t *info, void *data);
extern kern_return_t RyzentoshQ7ModuleStart(kmod_info_t *info, void *data);
extern kern_return_t RyzentoshQ7ModuleStop(kmod_info_t *info, void *data);

__private_extern__ kmod_start_func_t *_realmain = RyzentoshQ7ModuleStart;
__private_extern__ kmod_stop_func_t *_antimain = RyzentoshQ7ModuleStop;
__private_extern__ int _kext_apple_cc = __APPLE_CC__;

__attribute__((visibility("default"))) KMOD_EXPLICIT_DECL(com.ryzentosh.gpu.q7probe, "1.0.0", _start, _stop)
