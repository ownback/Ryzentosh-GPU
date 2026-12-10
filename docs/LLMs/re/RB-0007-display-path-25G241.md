# RB-0007: how a display driver fits into 25G241 (kernel collections, IOFramebuffer, VRR, HDR)

Status: done 2026-12-01. Issue ownback/Ryzentosh-GPU#16. Evidence for ADR-0001.

**Evidence marks** as in [RB-0004a](RB-0004a-metal-loading-chain.md#conventions): [V] verified, [I] inferred. Binaries: KDK `KDK_26.7.1_25G241.kdk` and the shared cache of 25G241 (extracted to scratch, then read with `nm`/`otool`; nothing from Apple is committed, only names, offsets and behaviour). Live machine facts are read-only `kmutil`/`ioreg`/`nvram` output.

| Image | LC_UUID |
|---|---|
| `IOGraphicsFamily` (KDK; equals the running kext, `kmutil showloaded`) | 74AA6483-8AB4-3A94-8143-5E306C16D7DA |
| `IONDRVSupport` | 7CD8B8F3-ACFE-3104-809B-93F0B5736E69 |
| `AMDRadeonX6000Framebuffer` | C3FA8B38-0702-3FCD-9878-C8FD05A7A724 |
| `AMDFramebuffer` | 87E15D7E-5F71-3682-B0CE-6E7333BE6975 |
| `CoreDisplay` (shared cache, extracted copy) | 24682CF5-C129-3A3F-91C7-80A228552372 |

The extraction needed RB-0004a's copy-and-fix step: the live cache has a page whose hash no longer matches (a user-space patcher's page, see RB-0004a). The check applies to the copy only.

## 1. Where the graphics families live

Commands:
```
kmutil inspect -B /System/Library/KernelCollections/BootKernelExtensions.kc   --show-fileset-entries
kmutil inspect -B /System/Library/KernelCollections/SystemKernelExtensions.kc --show-fileset-entries
```
[V] 25G241 (boot KC 204 entries, system KC 172 entries):

| In the **boot** KC | In the **system** KC |
|---|---|
| IOPCIFamily, IOSurface, IOACPIFamily, AppleMobileFileIntegrity | IOGraphicsFamily, IOAcceleratorFamily2, IONDRVSupport, IOGPUFamily, IOAudioFamily, AppleGraphicsDeviceControl, AMDSupport, AMDFramebuffer, AMDRadeonX6000Framebuffer |

- [V] `man kmutil` (25G241): the system KC is "loaded after boot" and "prelinked against the boot kext collection"; the auxiliary KC is "prelinked against the boot kext collection and, if present, the system kext collection" and is loaded at boot by kernelmanagerd, "which allows all of the kexts in the collection to match and load"; as of macOS 11 a kext is only loadable once it is in the auxiliary KC and the system rebooted.
- [V] `/System/Library/Extensions/IOGraphicsFamily.kext` holds only `Info.plist`, `iogdiagnose` and signature files; the kext binary is only in the KC. So OpenCore's `Kernel/Force` cannot take it from disk [I], and nobody can ship a copy of it.
- [V] OpenCore's kext injection resolves a kext's `OSBundleLibraries` against the prelinked/boot collection only. In KC mode it skips a **missing** dependency with a debug message (OpenCorePkg ebea8248, `Library/OcAppleKernelLib/PrelinkedKext.c:1052-1068`); then symbols the kext imports from it stay unresolved and the link fails ("any actual problems will be found during linking", same file). RedNavi (BSD-3-Clause, 764980ed, `docs/DP_BRINGUP.md`) hit that as `Prelinked injection … Invalid Parameter`. The inner error is the unresolved symbol (`Symbol … was unresolved`, EFI_LOAD_ERROR), which the caller reports as Invalid Parameter. The kext is dropped and the boot goes on, so the failure is silent apart from the OpenCore log.
- [I] An auxiliary KC kext also cannot import symbols from an OpenCore-injected kext: kmutil links it against the KCs on disk, and the injected kext is not in them. A runtime interface between the two is needed (ADR-0001 Decision 1, option (c)).

**So: a kext injected by OpenCore from `EFI/OC/Kexts` can use IOPCIFamily, IOSurface and the kernel KPIs, but cannot be linked as a subclass of `IOFramebuffer`, `IOAccelerator`, `IOAccelerator2` or an IOAudioFamily class.**

[V] Kernel KPIs that matter: `OSMetaClass::getMetaClassWithName`, the public `OSMetaClass` constructors, `OSKextRequestResource` and `OSKextLoadKextWithIdentifier` are exported by `com.apple.kpi.libkern` (KDK `System.kext/PlugIns/Libkern.kext`).

## 2. How Apple's AMD driver is put together

[V] (KDK `Info.plist` personalities and `kext_superclass.py`)

- `AMDRadeonX6000_AmdGpuWrangler`: an `IOService` (class chain from the binary) matching `IOPCIDevice` with **`IOMatchCategory = IOFramebuffer`, `IOProbeScore = 60000`**. Its `start` sets `LoadHWServices`, then `LoadController`, then `LoadAccelerator` on the PCI device, each followed by a `registerService`-type call (`AMDRadeonX6000Framebuffer` +0x447d6… strings at +0x44a25, +0x44a54, +0x44a72 in the thinned binary; semantics of the calls [I]).
- `AMDRadeonX6000_AmdRadeonController*` (`IOService`): `IOMatchCategory = ATIFramebuffer`, `IOProviderClass = IOPCIDevice`, `IOPropertyMatch = {LoadController = true}`. One per PCI device.
- `AMDRadeonX6000_AmdRadeonFramebuffer` derives **directly from `IOFramebuffer`** and implements 70+ of its virtuals: `getDisplayModeCount/getDisplayModes`, `getInformationForDisplayMode`, `getTimingInfoForDisplayMode`, `validateDetailedTiming`, `setDetailedTimings`, `getPixelInformation`, `setDisplayMode`, `setCursorImage/State`, `registerForInterruptType`, `getDDCBlock`, `connectionChange` (an AMD-internal method of that name: `IOFramebuffer` has no such virtual [S], ADR-0001 Decision 2), `getAttribute*`, `setAttribute*`, `getStartupDisplayMode`, `isConsoleDevice`, `setGammaTable`, the power transitions `doDoze/doSleep/doWake`, and others.
- [I] Objects of that class are created by the controller for its display pipes; the nub class in the older `AMDFramebuffer` is `AtiFbStub` (its personality matches provider class `AtiFbStub`, name `display`).
- [V] Apple's AMD framebuffer kext imports `IOFramebuffer` symbols from IOGraphicsFamily and links it (`OSBundleLibraries` includes `com.apple.iokit.IOGraphicsFamily`, `IOPCIFamily`, `IOACPIFamily`, `AppleGraphicsDeviceControl`).

[V] **The firmware framebuffer competes for the same slot.** `IONDRVFramebuffer` matches `IOPCIDevice` by name `display` (score 20000) and by PCI class 0x03000000 (score 0), category `IOFramebuffer`. Its `probe` returns "no" when the provider has the property **`AAPL,iokit-ignore-ndrv`** (IONDRVSupport +0xb70..0xb95). The AMD wrangler wins the category by score, so a Mac with an AMD GPU never runs IONDRV on that device.

**HDR metadata attribute.** [V] The SDK defines `kIOFBHDRMetaDataAttribute` (`'hdrm'`) and `IOFBHDRMetaDataV1` (primaries, white, luminance, light level average before maximum). Apple's AMD driver handles it in `AMDRadeonX6000_AmdRadeonFramebuffer::setAttribute` (KDK 25G241, 0x376b1). Answered by #31 (2026-12-04): nothing Apple ships in 25G241 was found sending it, and the driver answers "unsupported" even after storing the block; CoreDisplay's only packet is Apple's EDR packet (INTERFACES "HDR metadata from macOS").

**Mode IDs a driver may use: 1..0x3fffffff.** [V] 0 is "current", bit 30 (`kIODisplayModeIDAliasBase`) marks an alias, 0x80000000 and up are Apple's. `IOFramebuffer::doSetDisplayMode` returns success for an ID with bit 30 **without calling the driver's `setDisplayMode`** (Apple open source IOGraphics @ 76285384ff0c, `IOFramebuffer.cpp:10931-10945`, `IOGraphicsTypesPrivate.h:30-32`; the same bit test in KDK 25G241 at 0x1d8f5, mask 0xbfffffff at 0x1da82). Found through issue #28. User space, checked in #30 (2026-12-04): CoreDisplay keeps all 32 bits and restores a saved mode by its ID first (INTERFACES "Mode IDs in user space").

Live check [V]: on this machine `PhxFBSquatter` (from VermilionBoot) holds the category on `VGA@0`, and `PhxAMDFB` (from the auxiliary KC kext `VermilionAccel`, provider class `PhxDisplay`, category IOFramebuffer, score 1000) is the IOFramebuffer. IONDRVSupport is loaded but has no instance there.

## 3. What CoreDisplay decides from our data (25G241, x86_64)

[V] Verified by disassembly of the extracted CoreDisplay; offsets into our structures come from the SDK header by `offsetof`.

| Rule | Where |
|---|---|
| **VRR flag per mode:** in `build_mode_list_if_needed`, a mode is flagged variable when `IODetailedTimingInformationV2.verticalBlankingExtension` (+0x84) is non-zero and its `dynamicRange` is not HDR10: only values 0, 1 and 32 are kept (any other value, e.g. 2 = HDR10, removes the mode from the list) | 0x7ff8053e27e6..0x7ff8053e2837 |
| **VRR per connector:** `IOFBConnect` +0x245 ("adaptive sync on") is set when all hold: CoreDisplay's `enableAdaptiveSync`; EDID byte 0x14 (+0x14 of the block) & 0x8F == 0x85, i.e. digital input over DisplayPort; EDID byte 0x18 bit 0 (continuous frequency); timing range `supportedSyncFlags` (+0x34) & `kIORangeSupportsVRR` (0x10) | 0x7ff8053681aa..0x7ff8053681d1 |
| **HDR per display:** `Display::SupportsHDRMode` needs `IODisplayTimingRangeV2.supportedDynamicRangeModes` (+0xEA) bit 1 (HDR10), one further sink capability bit (connect +0x1e4 bit 2, with the byte at +0x200), **and** `FindIOModeIDForIODynamicRange(fb, currentMode, 2)` returning a mode ID that **differs** from the current one | 0x7ff805398b7e.. (call at 0x...398c5b) |
| `FindIOModeIDForIODynamicRange` walks all IOFB modes and compares their `IODetailedTimingInformationV2` | 0x7ff8053e888c.. (rest of the comparison [I]) |
| **VRR/FRL over HDMI:** the four globals `enableHDMIVRR`, `forceHDMIVRR`, `enableHDMIFRL`, `forceHDMIFRL` live in `__bss` (start at false) and are read from CFPreferences at init | `nm -m`; 0x7ff8053f34e3..0x7ff8053f3528 |

Consequences for our driver:
- Offer an HDR10 **twin** of each mode (same timing, `dynamicRange = HDR10`), because CoreDisplay looks for a different mode ID. The twin must not appear as a normal mode: CoreDisplay drops HDR10-only modes from the list itself.
- VRR modes need `verticalBlankingExtension` and dynamicRange 0/1/32. The connector conditions (DisplayPort EDID, continuous frequency) are monitor facts; the EDID is passed unchanged.
- [V] HDMI VRR and FRL are off in CoreDisplay by default. **Setting those preferences is not a driver's job** (parity rule): so on HDMI we don't promise VRR, whatever the sink says.

Vermilion's findings about VRR and HDR (study-only facts on the same machine) agree with these rules; they remain [I] where not repeated here.

## 4. What the auxiliary KC route needs on this machine

[V] Live now: `csr-active-config` = 0x00000A03 (bits 0x1 untrusted kexts, 0x2 unrestricted FS, 0x200 unapproved kexts, 0x800 unauthenticated root); `csrutil authenticated-root status`: disabled; the auxiliary KC holds `org.vermilion.accel` beside Apple/vendor entries; `kmutil showloaded` lists it as linked against IOGraphicsFamily, IOAcceleratorFamily2, IOSurface, IOPCIFamily.
- [V] Vermilion's INSTALL.md (study-only facts, same machine): first load stages the kext, macOS asks for approval in System Settings, a reboot rebuilds the auxiliary KC; updates ask again and only the click (not the restart) rebuilds it; the KC "does not always load the kext at boot" and its daemon loads it with `kmutil load -p`.
- [I] That intermittent load is unexplained and must be understood before relying on this route.
- [V] `man kmutil`: `kmutil trigger-panic-medic` in Recovery removes the auxiliary KC and all kext approvals, the recovery path for a panicking kext.
- [I] For an ad-hoc signed third-party kext, SIP bits 0x1 (untrusted) and 0x200 (unapproved) are what let it in here. A Developer ID with Apple's kext-signing entitlement would not need them. Not tested with SIP fully on; no such certificate exists in this project.

[V] **When the auxiliary KC is available (unified log, 27 Nov to 1 Dec 2026, six boots).** Predicate `eventMessage CONTAINS "Loading Aux KC"` (kernel) and `eventMessage CONTAINS "Loading Pageable KC"`; the kernel start is the first kernel log line.

| Boot | Aux KC loaded (after the kernel start) | Vermilion's kext "marked as loadable" |
|---|---|---|
| 27 Nov 12:52 | 5.09 s | 7.44 s |
| 27 Nov 20:14 | 5.34 s | 7.44 s |
| 27 Nov 21:08 | 5.56 s | 8.57 s |
| 27 Nov 21:33 | 5.00 s | 7.11 s |
| 29 Nov 17:42 | 5.75 s | 8.40 s |
| 1 Dec 07:51 | 4.89 s | 8.76 s |

The aux KC is loaded 17 to 22 ms after the system KC in the same thread. "Marked as loadable" is the kernel's answer to the `phxboot` job's explicit `kmutil load` (`setAuxKCBundleAvailable`), not the KC's own arrival. (Reviewer's table; three rows re-checked by the author.)

## 5. What was not established
- How kernelmanagerd orders loading the auxiliary KC against IOKit matching and `IOKitWaitQuiet`. Timing on this machine was measured in six boots (§4); the mechanism behind it is not established.
- Whether IONDRV's attach can be undone later (terminate) without a black screen.
- The exact meaning of the sink-side bits used by `SupportsHDRMode`.
- Anything at boot with no framebuffer at all (black from which point).
- IOAccelerator2 and Metal loading beyond RB-0004a.

## 6. Live known-good display topology (2026-12-01, read-only)

| What | Value | Source |
|---|---|---|
| NVRAM | `phxfb-squat` = 1 (stays set: the daemon logs that macOS can't clear it because of OpenCore's DisableVariableWrite) | `nvram -p`, `/var/log/phxboot.log` |
| dGPU (`VGA@0` in ioreg) | `PhxFBSquatter` (VermilionBoot, EFI-injected; `OSBundleRequired` Root, category `IOFramebuffer`, score 30000, `IONameMatch` `display`, PCI id match) holds the category; `!registered`, no child | `ioreg -l`; `OSBundleRequired` from its Info.plist [O], EFI-injected from `kmutil showloaded` |
| Framebuffer | `PhxAMDFB` (VermilionAccel, auxiliary KC) on a `PhxDisplay` nub that NMXAccel publishes; `IONDRVFramebuffer` has 0 instances | `ioreg -l`; publisher from Vermilion's source [O] |
| When the screen appears | after the boot daemon's bring-up, claim and display arm, ~14 s after WindowServer started; Vermilion's docs: dark until then | daemon log, unified log; [O] Vermilion notes |

Vermilion's source and notes are study-only facts for us (not copied). The squatter shows that a boot-KC class can take the `IOFramebuffer` category before IONDRV, and that a framebuffer from the auxiliary KC can attach to a separate nub. It doesn't show a core that gives the category back.
