// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// The kext's kmod_info. IOKit C++ kexts start through libkmodc++'s _start/_stop (constructors, then the personalities);
// there is no C entry point of our own.

#include <mach/mach_types.h>

extern kern_return_t _start(kmod_info_t *info, void *data);
extern kern_return_t _stop(kmod_info_t *info, void *data);

__private_extern__ kmod_start_func_t *_realmain = 0;
__private_extern__ kmod_stop_func_t *_antimain = 0;
__private_extern__ int _kext_apple_cc = __APPLE_CC__;

__attribute__((visibility("default"))) KMOD_EXPLICIT_DECL(com.ryzentosh.gpu, "0.1.1", _start, _stop)
