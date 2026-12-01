# RB-0004c: ASIC assumptions in Apple's AMD X6000 user-space drivers (scoped to the Raphael iGPU)

Status: first pass 2026-12-01 for the iGPU (gfx1036), reviewed by claude-fable-5-2 / high ("ready after small fixes", applied here). Brief question 1 is only partly answered (see Limits). Scope, as scoped by the [RB-0004b/c gate](RB-0004bc-gate.md). Issue ownback/Ryzentosh-GPU#3. Brief: control plane `docs/Research/briefs/RB-0004c-x6000-bundle-asic-assumptions.md`. The Navi 31 half was closed by the gate (no gfx11 path).

**Evidence:** [V]/[I] as in RB-0004a. Binaries: `AMDRadeonX6000` (KDK, DCD61202-702C-339A-840E-6E590CA6D74C), `AMDRadeonX6000MTLDriver` (25G241 shared cache, BBB186ED-C8E3-3641-BDED-1B0202AA2173), `IOAcceleratorFamily2` (KDK). Method: symbols, ObjC type encodings, disassembly with `otool`. Only names, offsets and behaviour are recorded. No Apple binary, decompiled listing or table is in the repo.

## Verdict

**Option B (Apple's bundle unchanged) for the Raphael iGPU: not possible honestly, so it isn't pursued.** The cost would be a second reason:
1. **No honest ASIC identity.** [V] The Metal bundle classifies the GPU from two values the kernel supplies: a family field in the device bits (it must not be zero) and a revision number, checked against fixed ranges for Navi 10/12/14/21/22/23. Revisions past the last range fail device creation. Raphael has no range of its own. [I] Both candidates for an honest revision fail: the PCI revision (0xCA here) is past the last range, and Linux's external revision (`rev_id + 1`) falls into the Navi 10/12 (gfx10.1) ranges.
2. **Interface size.** [V] The kernel side has 24 classes that derive directly from IOAcceleratorFamily2's C++ classes, which live in the system KC (RB-0007 §1), so a kext injected by OpenCore can't provide them by normal linking. [I] Effort XL: an estimate, not derived from a class-by-class count, and any IOAcceleratorFamily2 driver needs most of it, so it doesn't speak against Apple's bundle alone.

## Q1. Kernel ↔ user interface

- [V] `AMDRadeonX6000` defines these subclasses (superclass in brackets, from `kext_superclass.py`): Device (`IOAccelDevice2`), GraphicsAccelerator (`IOGraphicsAccelerator2`), Shared and SharedUserClient (`IOAccelShared2`, `IOAccelSharedUserClient2`), Resource (`IOAccelResource2`), Surface (`IOAccelSurface`), CommandQueue (`IOAccelCommandQueue`), Channel (`IOAccelFIFOChannel2`), 2D/CL/GL/Video contexts, EventMachine, Task, SysMemory, VidMemory, RemoteMemory, MemoryMap, DisplayPipe, DisplayMachine, TraceStream, BlockFence, SegmentResourceList, Statistics. 24 direct subclasses in all; deeper subclasses (per-ASIC ones) were not counted.
- [V] The common user-client tables in IOAcceleratorFamily2: `IOAccelDevice2` 10 methods, `IOAccelContext2` 8, `IOAccelSharedUserClient2` 21 plus a second dispatch table, `IOAccelSurface` 19 (`IOAccelSurfaceMTL` 19), `IOAccelCommandQueue` 3 (48-byte entries; sizes from the symbol table: `sDeviceMethods`, `sContextMethods`, `sSharedMethods`, `sSurfaceMethods`, `sCommandQueueMethods`).
- [V] On `IOAccelDevice2`, the AMD class adds exactly **two** selectors, 0x100 and 0x101 (`AMDRadeonX6000_AMDAccelDevice::getTargetAndMethodForIndex`, address 0xe18e in the KDK binary: index range 0x100–0x101 goes to its own table; everything else goes to the base class). `getHardwareInfo` copies a 0x204-byte structure (`_sAMD_GET_HW_INFO_VALUES`) and `getCpuGpuTimes` reads the clocks.
- [V] The AMD GL, CL and Video contexts and the shared user client each have their own extra selectors (`getTargetAndMethodForIndex` overrides in all of them), and GL has a token-stream processor (`AMDRadeonX6000_AMDGFX10GLContext::ati_token_process_methods`).
- [V] `AMDRadeonX6000MTLDriver` uses the generic IOAccelerator API plus its private resource arguments (`IOAccelNewResourceArgs`, `VendorNewTextureDataStruc`). The user-space driver builds the PM4 command buffers itself ("token" encoders in its class list).
- [I] So a kext that looks like `AMDRadeonX6000` must provide the AMD subclass contract of IOAcceleratorFamily2 (allocation, paging, channels, fences, display pipe) and accept Navi 2x PM4. The generic user-client tables are Apple's code and are not a problem; the private structures are.

## Q2. How the bundle picks the ASIC

- [V] Metal device creation calls `gfx10_HwInfoInitData(GFX10_HwInfoRec*, _sAMD_GET_HW_INFO_VALUES*, flags)`. From the kernel's structure it takes the device ID (`u16` at +0, stored as `asicID`) and the revision (`u32` at +8, stored as `asicRev`), plus clock, cache, shader-engine and CU counts.
- [V] Two kernel-supplied values decide. First, the third argument (`flags`) is tested against 0x3F0000 (0x7ffb111930ea); zero there takes the unknown path. The caller passes `_deviceBits & 0xFFF0000` (0x7ffb111e8a2e..8a46). In the branches 0x70000 belongs to Navi 1x and 0x380000 to Navi 2x. Then `asicRev` is compared with six fixed ranges: ≤0x09, ≤0x13, ≤0x27, ≤0x31, ≤0x3B, ≤0x45 (0x7ffb11193113..0x7ffb111933aa). The flag constants in each branch are the bit positions of `isNavi10/12/14/21/22/23` in the `chip` bitfield of the driver's own type encoding. The first three set an IP version of "7" in the pair with a constant 0x8F, the last three set "8" (the gfx10.1 vs gfx10.3 families [I]).
- [V] Past 0x45 the code takes the unknown path, which clears bit 0x40 of the flags word at +0xA0: that is the `isValid` bit of `AMDCommonHwInfoRec`. Device creation tests it (`testb $0x40` after the call) and fails without it. The values are also checked against per-chip maxima (SE, RB, CU counts), and failing a limit clears `isValid`.
- [V] There is an `isAPU` bit, a "fallback" family and product name, and an "unknown GFX10" flag in the type encoding. Nothing found shows that an unknown part is accepted.
- [I] What an honest value would be isn't certain. Candidates: the PCI revision (0xCA), which is above 0x45 and is rejected; or Linux's external revision, `rev_id + 1` for GC 10.3.6 (linux-amdgpu 9437ee8, `amdgpu/nv.c`, case `IP_VERSION(10, 3, 6)`), which falls into the ranges of Navi 10 (1..9) or Navi 12 (10..19) (`dal_asic_id.h:191-209`; Mesa dcf1989 `src/amd/addrlib/src/amdgpu_asic_addr.h`, where Raphael's range 0x01..0xFF overlaps all of them, because AMD tells Raphael apart by its family number first). That branch is gfx10.1, the wrong ISA target for a gfx10.3.6 part. Passing a Navi 21 to 23 revision and family is a false statement to Apple's driver (a disguise), which the parity rule forbids. The first revision rejected is 70 (0x46), where AMD's Navi 24 starts.

## Q3. Shader path

- Covered by the gate: the compiler emits gfx10.3 (`SCGfx103Emitter`). [I] gfx1036 is in the same ISA generation; the numeric revision decides only compiler target and workarounds. Not tested.

## Q4. PM4/queues: not assessed in depth
- [I] The iGPU's GC 10.3 has the same CP/KIQ model as Navi 2x, so PM4 submission is closer than on Navi 31. It stays unknown whether the bundle's command stream uses registers or events that differ on a one-SE part.
- The memory model (512 MB carve-out, no VRAM) was not assessed: the bundle queries memory from the kernel, and an `isAPU` bit exists, but whether the paths are tested on an APU is unknown.

## Effort per gap (if it were pursued)

| Gap | Effort |
|---|---|
| ASIC identity: no honest value exists | blocked (disguise only) |
| IOAcceleratorFamily2 driver (24 direct subclasses), system-KC linking (auxiliary KC needed); needed for any IOAcceleratorFamily2 driver | XL (estimate) |
| PM4 acceptance, rings, fences, VM for GC 10.3.6 | L–XL, needed anyway for any native iGPU driver |
| UMA memory handling | M–L |
| Private argument structures (textures, resources) reverse engineering | L |

## Consequence for ADR-0004/0005
- Own Metal stack (ADR-0004 option A) is not blocked by this finding, and it is the only route that keeps the identity true. The iGPU needs gfx1036 as a second compiler target in it; ACO supports GFX10.3 (Mesa dcf1989, `src/amd/compiler/`, MIT).
- For ADR-0005: "iGPU owns the desktop" needs Metal on the iGPU for WindowServer, so it inherits option A's work and its AMFI question. It is not a cheap first step. Without iGPU Metal, the software compositor (RB-0004a Q6) is the fallback for an iGPU display.

## Limits
- Brief question 1 (what exactly the bundle expects from the kernel) is answered only for the generic tables and the two device selectors. The private argument structures, and the GL and VA (video) bundles, were not examined.
- The 24 classes are Apple's direct subclasses; the effort estimate isn't derived from them.
- Disassembly was read at instruction level for `gfx10_HwInfoInitData`, its call site and the kernel's `getHardwareInfo`; other code paths are inferred.
- No test was run; no bundle was loaded with a fake identity (that would be a disguise).
