# RB-0004c: ASIC assumptions in Apple's AMD X6000 user-space drivers (scoped to the Raphael iGPU)

Status: done 2026-12-01 for the iGPU (gfx1036), as scoped by the [RB-0004b/c gate](RB-0004bc-gate.md). Issue ownback/Ryzentosh-GPU#3. Brief: control plane `docs/Research/briefs/RB-0004c-x6000-bundle-asic-assumptions.md`. The Navi 31 half was closed by the gate (no gfx11 path).

**Evidence:** [V]/[I] as in RB-0004a. Binaries: `AMDRadeonX6000` (KDK, DCD61202-702C-339A-840E-6E590CA6D74C), `AMDRadeonX6000MTLDriver` (25G241 shared cache, BBB186ED-C8E3-3641-BDED-1B0202AA2173), `IOAcceleratorFamily2` (KDK). Method: symbols, ObjC type encodings, disassembly with `otool`. Only names, offsets and behaviour are recorded. No Apple binary, decompiled listing or table is in the repo.

## Verdict

**Option B (Apple's bundle unchanged) for the Raphael iGPU: possible only with a disguise, and too expensive to be attractive. I recommend not pursuing it.** Two independent reasons:
1. **No honest ASIC identity.** [V] The Metal bundle classifies the GPU from one revision number alone, against fixed ranges for Navi 10/12/14/21/22/23. Values past the last range fail device creation. Raphael has no range of its own. A true Raphael revision would land in the Navi 10 (gfx10.1) range.
2. **Interface size.** [V] The kernel side is 24 AMD subclasses of IOAcceleratorFamily2's C++ classes, which live in the system KC (RB-0007 §1), so option (a) of ADR-0001 cannot provide them.

## Q1. Kernel ↔ user interface

- [V] `AMDRadeonX6000` defines these subclasses (superclass in brackets, from `kext_superclass.py`): Device (`IOAccelDevice2`), GraphicsAccelerator (`IOGraphicsAccelerator2`), Shared and SharedUserClient (`IOAccelShared2`, `IOAccelSharedUserClient2`), Resource (`IOAccelResource2`), Surface (`IOAccelSurface`), CommandQueue (`IOAccelCommandQueue`), Channel (`IOAccelFIFOChannel2`), 2D/CL/GL/Video contexts, EventMachine, Task, SysMemory, VidMemory, RemoteMemory, MemoryMap, DisplayPipe, DisplayMachine, TraceStream, BlockFence, SegmentResourceList, Statistics. 24 classes in all.
- [V] The common user-client tables in IOAcceleratorFamily2: `IOAccelDevice2` 10 methods, `IOAccelContext2` 8, `IOAccelSharedUserClient2` 21 plus a second dispatch table, `IOAccelSurface` 19 (`IOAccelSurfaceMTL` 19), `IOAccelCommandQueue` 3 (48-byte entries, counted from the symbol table).
- [V] On `IOAccelDevice2`, the AMD class adds exactly **two** selectors, 0x100 and 0x101 (`getTargetAndMethodForIndex` at +0xe18e: index range 0x100–0x101 goes to its own table; everything else goes to the base class). `getHardwareInfo` copies a 0x204-byte structure (`_sAMD_GET_HW_INFO_VALUES`) and `getCpuGpuTimes` reads the clocks.
- [V] The AMD GL, CL and Video contexts and the shared user client each have their own extra selectors (`getTargetAndMethodForIndex` overrides in all of them), and GL has a token-stream processor (`ati_token_process_methods`).
- [V] `AMDRadeonX6000MTLDriver` uses the generic IOAccelerator API plus its private resource arguments (`IOAccelNewResourceArgs`, `VendorNewTextureDataStruc`). The user-space driver builds the PM4 command buffers itself ("token" encoders in its class list).
- [I] So a kext that looks like `AMDRadeonX6000` must provide the AMD subclass contract of IOAcceleratorFamily2 (allocation, paging, channels, fences, display pipe) and accept Navi 2x PM4. The generic user-client tables are Apple's code and are not a problem; the private structures are.

## Q2. How the bundle picks the ASIC

- [V] Metal device creation calls `gfx10_HwInfoInitData(GFX10_HwInfoRec*, _sAMD_GET_HW_INFO_VALUES*, flags)`. From the kernel's structure it takes the device ID (`u16` at +0, stored as `asicID`) and the revision (`u32` at +8, stored as `asicRev`), plus clock, cache, shader-engine and CU counts.
- [V] The chip is decided by `asicRev` alone, against six fixed ranges: ≤0x09, ≤0x13, ≤0x27, ≤0x31, ≤0x3B, ≤0x45 (0x7ffb11193113..0x7ffb111933aa). The flag constants in each branch are the bit positions of `isNavi10/12/14/21/22/23` in the `chip` bitfield of the driver's own type encoding. The first three set an IP version of "7" in the pair with a constant 0x8F, the last three set "8" (the gfx10.1 vs gfx10.3 families [I]).
- [V] Past 0x45 the code takes the unknown path, which clears bit 0x40 of the flags word at +0xA0: that is the `isValid` bit of `AMDCommonHwInfoRec`. Device creation tests it (`testb $0x40` after the call) and fails without it. The values are also checked against per-chip maxima (SE, RB, CU counts), and failing a limit clears `isValid`.
- [V] There is an `isAPU` bit, a "fallback" family and product name, and an "unknown GFX10" flag in the type encoding. Nothing found shows that an unknown part is accepted.
- [I] Raphael's public external revision is small (Linux assigns `rev_id + 1` for GC 10.3.6). Passing the truth puts it in the Navi 10 (gfx10.1) branch, which is the wrong ISA target for a gfx10.3.6 part; passing a Navi 21–23 revision is a false statement to Apple's driver (a disguise; the parity rule forbids it unless the owner decides otherwise).

## Q3. Shader path

- Covered by the gate: the compiler emits gfx10.3 (`SCGfx103Emitter`). [I] gfx1036 is in the same ISA generation; the numeric revision decides only compiler target and workarounds. Not tested.

## Q4. PM4/queues: not assessed in depth
- [I] The iGPU's GC 10.3 has the same CP/KIQ model as Navi 2x, so PM4 submission is closer than on Navi 31. It stays unknown whether the bundle's command stream uses registers or events that differ on a one-SE part.
- The memory model (512 MB carve-out, no VRAM) was not assessed: the bundle queries memory from the kernel, and an `isAPU` bit exists, but whether the paths are tested on an APU is unknown.

## Effort per gap (if it were pursued)

| Gap | Effort |
|---|---|
| ASIC identity: no honest value exists | blocked (disguise only) |
| 24-class IOAcceleratorFamily2 driver, system-KC linking (auxiliary KC needed) | XL |
| PM4 acceptance, rings, fences, VM for GC 10.3.6 | L–XL, needed anyway for any native iGPU driver |
| UMA memory handling | M–L |
| Private argument structures (textures, resources) reverse engineering | L |

## Consequence for ADR-0004/0005
- Own Metal stack (ADR-0004 option A) is not blocked by this finding, and it is the only route that keeps the identity true. The iGPU needs gfx1036 as a second compiler target in it; ACO supports GFX10.3 (Mesa, MIT).
- For ADR-0005: "iGPU owns the desktop" needs Metal on the iGPU for WindowServer, so it inherits option A's work and its AMFI question. It is not a cheap first step. Without iGPU Metal, the software compositor (RB-0004a Q6) is the fallback for an iGPU display.

## Limits
- Disassembly was read at instruction level for `gfx10_HwInfoInitData`, its call site and the kernel's `getHardwareInfo`; other code paths are inferred.
- No test was run; no bundle was loaded with a fake identity (that would be a disguise).
