# INTERFACES: Ryzentosh-GPU

External contracts: IOKit classes and properties, user-client selectors, plist keys, files installed, interfaces consumed from other Ryzentosh repos.

## Mode IDs in user space (CoreDisplay and SkyLight, 25G241)

Consumed by `src/framebuffer/display/PublishedModes.*` (#30). Binaries: the 25G241 x86_64 shared cache (`dyld_shared_cache_x86_64h`), extracted as in `tools/re/README.md`: CoreDisplay 24682CF5…, SkyLight 038F2E24…. The cache's stubs carry no names here; each CoreFoundation call named below was resolved through its GOT slot to CoreFoundation's symbol table. "Live" is this machine's WindowServer preferences, key names only (no values read). Statements about the kernel side come from Apple's public IOGraphics source, not from the 25G241 kext, so they are [I].

### What CoreDisplay does with a driver's ID
- [V] The old IOGraphicsLib mode code is in CoreDisplay: `IOFBBuildModeList` 0x7ff80535f9e2, `_IOFBInstallMode` 0x7ff805362713. IOKit.framework has none of it.
- [V] `IOFBBuildModeList` skips a driver ID of 0 (0x7ff805360386) and passes every other one to `_IOFBInstallMode` (0x7ff805360cd7, 0x7ff8053615d3).
- [V] `_IOFBInstallMode` stores the ID at +0x2c of the mode record, the first word of its detailed timing (0x7ff8053627a3). It then makes the mode's `TM` data from those 0xa0 bytes (`CFDataCreate`, 0x7ff80536296a to 0x7ff80536297c; key `TM` at 0x7ff805362ec8). **So the first word of every `TM` is the mode's ID, written by CoreDisplay.** For its own modes (argument -1) the ID is `0x80000000 | seed + count` (0x7ff805362780 to 0x7ff80536279d); the seed steps by 0x1000 within 0x7000 per rebuild (0x7ff80535fb5f). Those stay in Apple's range, apart from ours.
- [V] `_IOFBInstallMode` sign-tests the ID (`cmp dword [rbp-0x34], 0; js`, 0x7ff805362e58). An ID with bit 31 set skips the `DF` key. Ours never have it.
- [V] CoreDisplay keeps a CFDictionary keyed by the ID as a pointer-sized value (`CFDictionarySetValue` at 0x7ff80535ff28 and 0x7ff805362e0e, `CFDictionaryGetValue` at 0x7ff805360409). The 32-bit ID is zero-extended, so all 32 bits count.
- [V] Modes added from a list of detailed timings take their ID from the first word of the timing (`CFDataGetBytes` of 0xa0 bytes to +0x2c, then that word is the loop's ID, 0x7ff8053603c0 to 0x7ff8053603f8).
- [V] `IOFBBuildModeList` compares the current mode that the framebuffer's user client returns with 0xc0000000 (0x7ff80535fc04). If equal, it fetches that mode's timing (0x7ff80535fc36) and sets a flag at connect +0x244 (0x7ff80535fcdc). In the public source (`IOFramebuffer.cpp`) that value is `kIODisplayModeIDReservedBase | kIODisplayModeIDAliasBase`. `matchFramebuffer` sets it as the alias mode after it programs a framebuffer of a GPU-switching (muxed) controller with the other controller's timing, and `extGetCurrentDisplayMode` then returns it instead of asking the driver. Without a mux it should not occur [I: public source, not the 25G241 kext]. It is outside our range.
- [V] With that flag set, the mode whose `TM` equals the fetched timing (`DetailedTimingsEqual`, 0x7ff805362239) is stored at connect +0xb0 as **its ID ORed with 0x40000000** (0x7ff805362242 to 0x7ff805362252): an alias of that mode, which the kernel maps back to the ID [I: public source]. On this machine (no mux) the path should not run [I]. In the public source a controller counts as muxed when its framebuffer **or an ancestor in the service plane** has the property `AAPL,display-alias`: `IOFramebuffer::open` reads it with `copyProperty("AAPL,display-alias", gIOServicePlane)`, which also searches parents, and sets the controller's `fAliasID` from it; a non-zero `fAliasID` is the muxed test [I: public source]. This boot's registry has none (`ioreg -l`, 0 matches, known-good stack) [V]. **Our framebuffer must not publish `AAPL,display-alias`, and nothing may inject it on its provider chain** (EFI `DeviceProperties` on the GPU's PCI node: Ryzentosh-EFI). This works only because driver IDs keep bit 30 clear. The `startup-timing` match is a different branch (0x7ff805362267 to 0x7ff80536229c) that stores the plain ID at +0xa8, and it isn't taken when the current mode is 0xc0000000 (0x7ff805361fe9).
- [V] At every use of 0x80000000, 0x40000000, 0xc0000000, 0x3fffffff, 0x7fffffff and 0xbfffffff in CoreDisplay's mode code, nothing masks or shifts a driver's ID. Apart from the 0xc0000000 compare and the alias OR above, the constants are:
  - The 0x80000000 at +0x28 of a 0xcc-byte mode record (`IOFBBuildModeList` 0x7ff8053603ed, `InstallFromEDIDDesc`, `InstallTimingForResolution`, `InstallDisplayIDEXT`, `_IODisplayInstallTimings`, `LookExtensions`) is `kIODetailedTimingValid` in `IOTimingInformation.flags`. The record is `IODisplayModeInformation` (36 bytes) plus `IOTimingInformation` (168) with 4-byte packing (SDK `IOGraphicsTypes.h`).
  - The 0x80000000 passed to `DetailedTimingsEqual` (0x7ff80536227b) is an options mask.
  - `InstallTimingForResolution` masks a loop index with 0x7fffffff.
  - `InstallTimingWithWireFormats` fills a table of 64-bit format masks.
  - `_CGSDisplaySystemStateGetCurrentMode` uses 0x7fffffff as a mode-number sentinel.
  - `build_mode_list_if_needed` writes the float 2.0 (0x40000000) to +0x2c of its own list entries (0x7ff8053e301f). `index_to_mode` returns that field through a `float *` (0x7ff8053e21d7).
  - Every 0x40000000, 0x80000000, 0x3fffffff and 0xbfffffff operation in `description_for_mode_number` (0x7ff8053e6f15, for example 0x7ff8053e78a1 and 0x7ff8053e78c7) acts on the description's flags word, which comes from IOFlags (tests against 0x200002 and 0x1000002), not on the ID.

  Tests built at run time would escape a scan of constants [I].
- [V] SkyLight's `_CGSCreateModeDictFromDescription` (0x7ff8091f19c5) writes the description's 32-bit field at +0xc4 into the mode dictionary as `IODisplayModeID`, a 32-bit CFNumber. `SLDisplayModeGetIODisplayModeID` (0x7ff8093ec3ce) reads it back from the dictionary (`CFDictionaryGetValue`, then `CFNumberGetValue` type 9, 0x7ff8093ec3f5 to 0x7ff8093ec41b).

### Saved display configuration
- [V live] `/Library/Preferences/com.apple.windowserver.plist` (`DisplayAnyUserSets`) and the per-host `com.apple.windowserver.*.plist` (`DisplaySets`) keep, for each display, `Mode` and `UnmirroredMode` dictionaries with `IODisplayModeID` next to `Width`, `Height`, `RefreshRate`, `IOFlags`, `DepthFormat`, `PixelEncoding` and others.
- [V] CoreDisplay restores a saved mode in `read_stored_display_config_from_sets` (call at 0x7ff8053d6e06; the second saved mode at 0x7ff8053d77e8) through `_CGXCopyDisplayModeByMatchingDictionary` (0x7ff8053fdb9b). That function walks the display's modes up to three times; the first match wins:
  1. `_CGDisplayModeMatchIgnoringModeNumberIgnoringKeys(saved, mode, NULL)` (0x7ff8054345ad): `CFDictionaryApplyFunction` over the saved dictionary; each key must be in the mode with a `CFEqual` value. Six keys are always skipped (`Mode`, `kCGDisplayHorizontalResolution`, `kCGDisplayVerticalResolution`, `kCGDisplayModeIsSafeForHardware`, `kCGDisplayModeSuitableForUI`, `UsableForDesktopGUI`; array at 0x7ff843ad3d90, comparer 0x7ff805434634). **So the saved `IODisplayModeID` must equal the mode's.**
  2. `_CGDisplayModeMatchIgnoringIOMode` (0x7ff805434861): also skips `IODisplayModeID` and `IOFlags` (0x7ff840527410). The mode's IOFlags must have one of 0x1200001 (0x7ff8054348c4): valid, valid for mirroring, valid for AirPlay (`IOGraphicsTypes.h`).
  3. `_CGDisplayModeMatchIgnoringBytesPerRow` (0x7ff805434506): also skips `kCGDisplayBytesPerRow` (0x7ff8405273f0), with the same IOFlags test.
- [V] Then, unless the entry has `ForceDeepMode` set to something other than true (0x7ff8053d7349 to 0x7ff8053d7368), `_CGXCreateDeepMatchingMode` (0x7ff8053d737e) takes an 8-bit result, swaps in the 10-bit `PixelEncoding`, `DepthFormat` and `BitsPerSample`, and runs the three passes again (0x7ff8053fdb81). It does nothing for a display whose byte at +0x66 has bit 0x20 (0x7ff8053fda2c). The dictionary it copies is the matched mode's (0x7ff8053d733f, 0x7ff8053d7378), so it carries the saved ID when pass 1 matched. With a stable ID, pass 1 then finds the 10-bit depth of the same mode. If that mode has no 10-bit depth, pass 2 may land on another mode of the same size and rate, possibly an HDR10 twin [I].
- [V] When the saved `Mode` is a CFNumber (`CFGetTypeID` against `CFNumberGetTypeID`, 0x7ff8053d6ca4 to 0x7ff8053d6cb4), the entry has an older layout. It is rebuilt with `IODisplayModeID` 0 (0x7ff8053d6f6c) and matched by `_CGXCopyDisplayModeByMatchingMode` (call at 0x7ff8053d7321; function 0x7ff8053fdcbf). That function runs only the bytes-per-row pass, so the ID is never compared (the second saved mode likewise, 0x7ff8053d7999).
- [V] Other users of the matchers: `_CGXRestoreDisplayConfiguration` and `get_display_device_info` call the three-pass function. `match_mode_to_mode_index` and `VFBSelectMode` run the same three passes themselves. `_CGXMonitorArraysDiffer`, `__CGXCompleteDisplayConfiguration`, `autoAdjustDisplayModes` and `read_stored_display_config_from_sets` itself (0x7ff8053d79ba) call the dictionary compare directly; their ignore lists weren't read [I].
- [V] SkyLight's `_displaySetMode` (0x7ff8093ebc20, behind `SLDisplaySetDisplayMode`) considers only modes with the current mode's bits per pixel and per sample (0x7ff8093ebd4e to 0x7ff8093ebd67). It compares dictionaries but always skips `IODisplayModeID`, `Mode`, `BitsPerPixel`, `BitsPerSample` and `kCGDisplayBytesPerRow` (array of five at 0x7ff843bfc2e0, made at 0x7ff8093ebff7). `IOFlags` is compared.

### Decision (#30): mode IDs stay hashed and stable
- The same timing and variant get the same ID (`publishedModeId`, FNV-1a over the timing fields and the variant). Pass 1 then brings back exactly the mode that was saved, and the deep re-match finds that mode's 10-bit depth if it has one.
- One exception: two modes of one list whose hashes collide get `id`, `id + 1` (`freePublishedModeId`), so the second depends on the list. The odds are about n²/2³¹ for n modes.
- Twins (VRR, HDR10) share the timing and differ in their ID. If their dictionaries are otherwise equal apart from IOFlags [I: not seen on a device], only pass 1 can tell them apart. With an ID that moved, pass 2 takes whichever twin comes first in the list.
- Small sequential IDs would move whenever the list changes (another EDID, policy or cable). A moved ID can also equal another mode's old one.
- All 32 bits of the ID are kept (dictionary key, CFNumber). No consumer was found that shifts, masks or narrows it [I: an absence]. Bit 31 must stay clear (the sign test) and bit 30 too (the alias OR, and IOGraphics' alias rule); `kMaxPublishedModeId` ensures both.
- Tests that hold this: `published_id_is_frozen_and_depends_on_every_field`, `published_ids_are_stable_and_distinct` ("the ID belongs to the mode, not to what else is offered"), `published_ids_are_the_modes_own` (each ID is its timing's and variant's own; the same on DisplayPort and HDMI), `published_ids_stay_out_of_the_reserved_ranges`.
- Open until hardware (T-0007): every published mode appears; the mode selected is the one set (log the ID in `setDisplayMode`); after a reboot the saved mode comes back, an HDR or VRR twin included, and an SDR mode whose HDR twin exists comes back as SDR.

## Metal plugin contract (consumed by Metal.framework, 25G241)

Source: [re/RB-0004a-metal-loading-chain.md](re/RB-0004a-metal-loading-chain.md) Q1 and Q7. These are facts about Apple's code, not our design yet.

### Properties on the accelerator service

Metal finds the service through `IOServiceMatching("IOAccelerator")` plus `IOServicePublish` notifications. The service must therefore be an `IOAccelerator` subclass. On x86 both kernel families qualify: `IOGraphicsAccelerator2` (IOAcceleratorFamily2, which Apple's AMD and paravirt drivers use) and `IOGPU` (IOGPUFamily) both derive from `IOAccelerator` (RB-0004a §1.5).

| Key | Type | Consumer | Meaning |
|---|---|---|---|
| `MetalPluginName` | string | Metal, IOGPU | Bundle name without `.bundle`. `gpu_bundle_find_trusted` looks it up in `/Library/GPUBundles`, then `/System/Library/Extensions`, and the path must be SIP-trusted (`KernelExtensionManagement`) or in the shared cache. |
| `MetalPluginClassName` | string, optional | Metal, IOGPU | Class to instantiate. If missing or not found, Metal uses the bundle's principal class. |
| `IOGLBundleName` | string | OpenGL (libGFXShared) | OpenGL driver bundle, resolved the same way. |
| `IOVARendererID`, `IOVARendererSubID`, `IODVDBundleName`, `IOGVA*` | various | AppleGVA, AppleVA, AppleVPA | Video-decode bundle selection and capabilities. |
| `IOServiceCompatibility` | any | Metal | Metal skips a service that has it. |
| `Removable` | bool | Metal | Metal skips the service when it avoids removable GPUs. |
| `SafeEjectRequested` | bool | Metal | Metal stops setting the device up. |

### Device class

- It must be a subclass of `_MTLDevice`, which Metal checks with `isSubclassOfClass:`. It must also implement `-initWithAcceleratorPort:` (an `io_service_t`).
- It must override `-newArgumentEncoderWithLayout:`. The base class `MTLIOAccelDevice` implements it as a tail call to `-newIndirectArgumentEncoderWithLayout:`, which aborts. On 25G241 that is the only abort or `ud2` stub in Metal's IOAccel base classes. Apple's AMD driver overrides `-newArgumentEncoderWithLayout:` and `-newArgumentEncoderWithBufferBinding:` (TESTPLAN T-0001).

### Timing

- WindowServer chooses between the Metal and software compositors once per launch, after `IOKitWaitQuiet`. The accelerator must therefore be published during kext matching, before IOKit goes quiet (TESTPLAN T-0003).

### Signing and placement (the gate ADR-0004 is about)

- AMFI checks library validation only in processes with `CS_REQUIRE_LV`. Each such platform client maps only platform code: WindowServer, Safari, Finder, SystemUIServer, Messages and the WebKit GPU process (RB-0004a §2.1).
- The WebKit GPU process's sandbox maps executable code only from system-volume paths (`/System/Library/{Extensions,CoreServices,Frameworks,PrivateFrameworks,…}` and `/usr/lib`), not from `/Library/GPUBundles`.
- kext_tools stages companion bundles into `/Library/GPUBundles` only when they are Apple-signed or signed with NVIDIA's Developer ID kext-signing certificate.

## Rung 1 identification (test-only, ADR-0001 Decision 9; removal #35)

Consumed by the boot reporter and the Project Architect, nothing in macOS reads it.

- **Personalities:** `RyzentoshGPUIdentify (RX 7900 XTX)`: `IOProviderClass` IOPCIDevice, `IOPCIPrimaryMatch` 0x744c1002,
  `IOMatchCategory` RyzentoshGPUIdentify, `IOProbeScore` 0, no `OSBundleRequired`, `RyzentoshGPUPersonality` `plain`.
  Since 0.1.1 a second one, `RyzentoshGPUIdentify (RX 7900 XTX, gated by rgpu-gate)`: the same plus `IOPropertyMatch`
  {`rgpu-gate` = <01>}, `IOMatchCategory` RyzentoshGPUIdentifyGated, `RyzentoshGPUPersonality` `gated`. An object of it
  exists only if passive matching on the EFI property succeeded (ADR-0001 Q7a, option (b)'s gate). Libraries: kpi.iokit, kpi.libkern
  25.0, IOPCIFamily, IOACPIFamily (all boot KC).
- **Boot-args:** `-rgpuoff` (kill switch, checked first) and `-rgpuidentify` (gate). Without the gate `probe` logs one
  line per probe and returns NULL (one line per matching personality: two when the `rgpu-gate` property is on the nub). Names never contain `-phx` (the phxboot daemon matches two such patterns, RB-0009).
- **Log:** every line is formatted once (at most 383 characters, prefixed `RyzentoshGPU: identify:`) and sent to `os_log`
  (subsystem `com.ryzentosh.gpu`, category `identify`, default level, one public string) and to `IOLog`. By public xnu
  (`libkern/os/log.c`), `os_log` itself also copies each message into the kernel message buffer, and `IOLog` writes there
  too, so a line may appear twice in `ryzentosh-priv dmesg`, the `os_log` copy without its own newline [I, not checked
  against 25G241]. Rungs 1A and 1B found no line of this OpenCore-injected kext in the unified log, and none in the
  kernel buffer in 1B, where whether the buffer still reached back to boot wasn't checked. The property below is the
  record; the log is secondary evidence.
- **Property** `RyzentoshGPU Identify` on the (unregistered) object, a dictionary: `Gate`, `Status`
  (`identifyStatusName`), `PCI` {`Bus`, `Device`, `Function`, `VendorID`, `DeviceID`, `RevisionID`,
  `SubsystemVendorID`, `SubsystemID`, `ClassCode`, `BARs` [{`Register`, `Space`, `Prefetchable`, `Base`, `Length`}]},
  `Console` {`Base` (without the flag bits), `BaseFlags`, `RowBytes`, `Width`, `Height`, `Depth`, `Display`, `Bytes`,
  `BAR`, `Offset`} or {`Error`}, `Personality` (`plain` or `gated`), `GateProperty` {`Name` (`rgpu-gate`), `AtProbe`,
  `AtStart`, `Class`, `Length` (only for an OSData value)}: whether a `DeviceProperties` entry of that name was on the nub during matching and at
  `start`, with its class and length (ADR-0001 Q7a; reported, not a gate for the plain personality),
  `VFCT` {`Status`, `TableLength`, `ImageLength`, `ParseError`}, `VBIOS` {`ChecksumOK`, `IDsMatch`, `PartNumber`,
  `VendorID`, `DeviceID`, `FirmwareRevision`, `Bootup{Engine,Memory,Dispclk}KHz`, `DceRefclkKHz`, `I2cRefclkKHz`,
  `DisplayTableRevision`, `GPIOCount`, `Paths` [{`Connector`, `Instance`, `Transmitter`, `DDCLine`, `HPDPin`,
  `HPDLevel`, `DeviceTag`, `ConnectorCaps`, `MaxSpeed`, `EncoderCaps`}]}. Keys whose source is missing are left out.
- **Kernel contracts it relies on** (25G241, checked in the KDK): `IOACPIPlatformDevice::getACPITableData` is public
  (the platform expert's is protected) and returns a borrowed OSData (`OSDictionary::getObject` underneath; retained
  only while read); `IOPlatformExpert::getConsoleInfo` is not overridden by AppleACPIPlatformExpert; IOPCIFamily's
  `reg`/`assigned-addresses` cells are native little-endian words (`reg` is 120 bytes on this card: only its first
  entry is copied); both vtable slots used (0x8e8) match the SDK.
- **Lifecycle rule for every later rung:** IOPCIFamily marks the nub for a hardware reset when a *terminated* client
  detaches, and resets it at the next matching pass if the nub has no client then (KDK `IOPCIDevice::detachFromChild`,
  `getResources`). A failed probe is harmless; terminating or unloading a class of ours on the GPU nub is not.
- **Console base flags** [V, KDK 25G241 `initialize_screen`, `PE_current_console`; seen in rung 1A]: `getConsoleInfo` returns
  `PE_state.video` unchanged. The low two bits of `v_baseAddr` are flags; the kernel uses `v_baseAddr & ~3`, as a physical
  address when bit 0 is set (or before VM is up), otherwise as a kernel virtual address (IOGraphics' `findConsole`
  passes a mapped virtual address with bit 0 clear). Rungs 1A and 1B saw 0xC80000001 (1B without any Vermilion kext, read
  before IONDRV attached): the GOP framebuffer at offset 0 of BAR0. Since 0.1.1 `RyzentoshGPUIdentify` publishes
  `Base` = `v_baseAddr & ~3` and the low bits as `BaseFlags`, and places the console by the address (#39).

## Firmware tables: the video BIOS through ACPI `VFCT`

Consumed by `src/framebuffer/vbios/`. Apple's code: KDK 25G241, x86_64. The installed kexts have the same LC_UUIDs (AppleACPIPlatform 3426DAF3…, IOACPIFamily 84EBB8FA…, AMDRadeonX6000Framebuffer C3FA8B38…, read from the running kernel and the kernel collections). "Live" is this machine on 25G241, 2026-12-02, read-only.

AMDRadeonX6000Framebuffer has no symbols between 0x5473e and 0x1eceba. The names given below for addresses in that range (`AmdAtomFwHelper`, `AmdAtomObjectInfo_V1_4`, `populateConnectorEntry`, and every "DC" address) come from assert strings and neighbouring code: the behaviour at the address is [V], the name [I].

### Getting the table
- [V] `IOACPIPlatformDevice::getACPITableData(const char *, UInt32)` (IOACPIFamily 0x100e) forwards to the platform expert; `AppleACPIPlatformExpert::getACPITableData` (AppleACPIPlatform 0x5cda) returns null unless the name has four characters, then looks up `name` for instance 0 and `name-N` for instance N (formats `%4.4s`, `%4.4s-%d`) in the dictionary at this+0x150 and casts to OSData.
- [V] **Ownership: the result isn't retained for the caller** (`OSDictionary::getObject`, `safeMetaCast`, no retain). The caller retains it while it uses pointers into it.
- [V] The OSData is `OSData::withBytesNoCopy` over ACPICA's mapping (`publishACPITables`, 0x1140: `AcpiGetTableByIndex`, then 0x1301). In this binary the dictionary is stored once (0x125a) and only `publishACPITables` adds to it; `setACPITableData` (0x5db6) is a stub that returns 0. So the bytes stay valid after `start` [I: no unmapping was looked for in ACPICA].
- [V live] The dictionary has one `VFCT` entry (so instance 0), and its length field equals its data length. User space sees the dictionary only when it asks for "ACPI Tables" by name (`copyProperty(const char *)`, 0x2084); it isn't in the property list that `ioreg -l` prints.
- [V hardware, rung 1A, 2026-12-04] Called from a kext: `getACPITableData("VFCT", 0)` through the GPU's `IOACPIPlatformDevice`, during boot-KC matching under OpenCore 1.0.8, returned the table (57,988 bytes; the 1002:744c image 57,856 bytes); the in-kernel parse equals the host parse.

### What the table says on this machine
- [V live] In this boot there is one image: `1002:744c`, bus 3, device 0, function 0, followed by an empty entry. macOS reports the RX 7900 XTX at 3:0:0 (`pcidebug`), so the `VfctAddress` match works for it, bus included. Its size byte times 512 equals `ImageLength`, and its bytes sum to 0.
- [V live] **In this boot the iGPU (`1002:164e`) has no entry, and no such PCI function is in the IORegistry.** This is a fact about this boot. An earlier dump had both images (RB-0008, #19). Not known: whether a present iGPU always has an entry (for example when the firmware's GOP didn't start it), and whether its address matches.
- **A device without an entry is a normal result.** `findVfctImage` returns false; the caller must not attach display paths from another source by guessing. What a fallback should be is open (#32). Apple's driver has one: `AMDRadeonX6000_AmdBiosParserHelper` takes the image handed to it, then the provider's `ATY,bin_image` property (`readEfiAtomBiosImage`, 0x17476), then the PCI expansion ROM (`readPciAtomBiosImage`, 0x17582, config offset 0x30), and copies it into its own 64 KiB buffer [V]. It doesn't use VFCT [V: the signature doesn't occur in the binary]. On this machine `ioreg -l` prints no `ATY,bin_image` [V live].

### Which images and paths count
Apple's display object parsers know table 1.4 only: the one class is `AmdAtomObjectInfo_V1_4`, `createObjectInfo` refuses a major revision other than 1 (0x57a38), and DC 0x1757bb has no revision switch. **So Apple's column is [V] for a 1.4 table (the iGPU's) and [I] for the dGPU's 1.5 table.** The "Here" column names every difference.

| Rule | Apple's driver [V] | Linux 9437ee8 [V] | Here |
|---|---|---|---|
| Image bound | the byte sum runs over the size byte times 512 (`validateAtomBiosImage` 0x17350; `AmdAtomFwHelper`, 0x54890). The length check compares the unscaled size byte (0x17370 to 0x17377, before the shift at 0x17385), so only the summed range is bounded. A size byte of 0 or above 0x80 is refused (0x1737c to 0x17383): the copy's buffer has 64 KiB | `ImageLength` | the size byte times 512, refused when it exceeds `ImageLength` (stricter than Apple's length check). **A size byte above 0x80 is accepted**: this parser reads the image in place, and Linux has no such limit |
| Byte sum | must be 0 (0x17385 to 0x17399) | not looked at | **reported (`checksumOk`), not enforced**: the iGPU's image isn't known to sum to 0 (#32). The caller decides |
| A path counts | DC counts paths by a non-zero encoder object alone (0x175788) and takes one only when display and encoder object are both non-zero (0x1757bb; `AmdAtomObjectInfo_V1_4`, 0x57ef0). `populateConnectorEntry` (0x57cc0) then fails on device tag 0, and without an I2C record, an HPD record, a known encoder or a known connector | the same pair: counted by encoder (`bios_parser2.c:148`), taken with both (`:182`); the device tag isn't required | **a connector-type display object**, a non-zero encoder object and device tag; missing records are reported, not refused |
| I2C record | 4 bytes or more (DC 0x1759b8, `AmdAtomObjectInfo_V1_4` 0x57e33); DC also needs a GPIO entry whose id byte is equal (call at 0x1759c5, compare at 0x1769ef), searching the whole table when its content revision byte is 1 (0x1769c5 `cmp byte [rax+3], 1`, to 0x1769fb) | the same two, the same search (`bios_parser2.c:489-511`) | the same two, the same search. Linux stops a record list after 256 records (`BIOS_MAX_NUM_RECORD`); Apple and this parser don't [I for Apple] |
| HPD record | 4 bytes or more (0x57e1c) | the same | the same |
| Encoder caps record (type 20) | 6 bytes or more (0x57e7e) | the same | the same |
| Connector caps, table 1.4 | record type 23, 6 bytes or more (DC 0x1767d6, 0x1767db) | type 23, 32 bits; type 3, 16 bits, for 1.5 | as Linux |
| Speed record | not found in this driver [I: an absence] | 8 bytes or more | 8 bytes or more |
| Repeated records | DC takes the first usable one, `AmdAtomObjectInfo_V1_4` the last | the first usable one | the first usable one |
| Revisions | six bits (0x54a34, 0x54a3d), except the GPIO table's content byte, compared whole (0x1769c5) | the same (`bios_parser2.c:489`) | the same |

### Lines, pins and transmitters
- [V live, dGPU image] The GPIO entries of DDC lines 0, 2, 3 and 4 name register indexes 0x5d91, 0x5d99, 0x5d9d and 0x5da1. Less DCN 3.2's segment base 0x34c0 (`DCN_BASE__INST0_SEG2`, `hw_translate_dcn32.c:38`) that is 0x28d1, 0x28d9, 0x28dd and 0x28e1 = `DC_GPIO_DDC1_A`, `DDC3_A`, `DDC4_A`, `DDC5_A` (`dcn_3_2_0_offset.h`). **So line N is DDC N+1.**
- [V Linux] The AUX engine is `engines[ddc_pin->pin_data->en]` (`link_ddc.c`). `en` comes from the GPIO entry's register through `offset_to_id` and `ddc_offset_map` (`hw_translate_dcn32.c:182`, `:116-123`), not from the record's line nibble; the two agree through "line N is DDC N+1". `DC_GPIO_HPD_A`'s bits name the HPD unit (`hw_translate_dcn32.c`), which agrees with RB-0008's bits for pins 1, 3, 4 and 5.
- Open until hardware: that these units answer (rung 1: read the HPD status with and without a cable; one AUX read of DPCD 0 on the connected line). The iGPU's mapping (its image isn't in this boot's table).

## HDR metadata from macOS (25G241, #31)

Consumed by `src/framebuffer/color/HdrMetadata.*` (#25) and, later, the framebuffer's `setAttribute`. Binaries, x86_64, 25G241: from the KDK, AMDRadeonX6000Framebuffer C3FA8B38…, AMDFramebuffer 87E15D7E…, AMDSupport C5CB19A5…, IOGraphicsFamily 74AA6483…; from the shared cache (extracted as in `tools/re/README.md`), CoreDisplay 24682CF5… and IOPresentment BFFF0E62…. Kext addresses are file addresses, shared-cache addresses are cache addresses. Stubs were named through their GOT slots, as in "Mode IDs in user space".
- [V] The installed AMDRadeonX6000Framebuffer is the KDK's binary: its UUID is in `SystemKernelExtensions.kc` as an `LC_UUID` (read-only byte search; the kext has no binary of its own on disk).

### `kIOFBHDRMetaDataAttribute` ('hdrm'): stored, answered "unsupported", sent by nobody
- [V] SDK `IOGraphicsTypes.h`: `'hdrm'` since `IOGRAPHICSTYPES_REV` 64, with `IOFBHDRMetaDataV1`: twelve `uint16_t` (red, green, blue and white primaries as x/y pairs; desired luminance maximum, then minimum; desired light level **average, then maximum**) and five reserved `uint64_t`, 64 bytes. The header names no units and has no EOTF field. CTA-861.3 puts the maximum light level before the average.
- [V] `AMDRadeonX6000_AmdRadeonFramebuffer::setAttribute(unsigned int, unsigned long)` handles it as a framebuffer attribute, not a connection attribute (compare at 0x376b1). It takes the value as a pointer and copies 64 bytes from it into every display path: path table at this+0x81c8, block at +0x1b8, stride 0x190, count at +0xd0 (0x376fc to 0x37763). It returns 0xe00002c2 (`kIOReturnBadArgument`) when the table is null, the value is 0 or bit 0 at +0x719 is clear. Otherwise it returns 0xe00002c7 (`kIOReturnUnsupported`) on every path, **also after the copy**: the code is set at 0x376e9, the loop doesn't touch it, and the exit at 0x37b79 returns it. So Apple's driver stores the block and still answers "unsupported". AMDFramebuffer has the same compare in its `setAttribute` (0x9ccb); its handler wasn't read.
- [V] The only reader found is the diagnostic dump: `getPropertiesForUserClient` puts the block under "HDR Static Meta Data" (0x8503). It reads the fields at their `IOFBHDRMetaDataV1` offsets (entry base = table +0xd8 + i × 0x190, so entry +0xe0 is the block) and prints them as raw numbers, luminance minimum first (0x82f1 to 0x84aa). The DC code that builds packets is stripped, and no consumer of the block was found in it [I: an absence in stripped code].
- [V] No sender in what Apple ships. The constant 0x6864726d as stored (bytes 6d 72 64 68) occurs in no other KDK binary: every file under the KDK's `Extensions` with a 64-bit or fat Mach-O header, `.dSYM` bundles excluded (933 files), searched whole. It occurs nowhere in the seven shared-cache files (searched whole, data included). The bytes in ASCII order, "hdrm", occur only in unrelated strings and data (e.g. "msghdrmsg" in acfs, AppKit's " hdrm(%0.2g)"). CoreDisplay's 12 calls of `_IOFBSetAttributeForFramebuffer` set `'sHDC'`, `'gslr'`, `'gslg'`, `'gslb'`, `'capd'`, `'mirr'` and `'wsrv'`. Not covered: arm64 code, third-party kexts, a constant built at run time.
- [V] The value is caller-controlled. `IOFramebuffer::extSetAttribute` (IOGraphicsFamily 0x1db1a) handles `'crsc'`, the three gamma scales, `'wsrv'` and `'mirr'` itself. Any other attribute goes to the driver's `setAttribute` with the caller's value zero-extended from 32 bits (0x1db66, call at 0x1dc3b), so the user client can't deliver a kernel pointer. The public source's `extSetAttribute` does the same [I: public source].
- [V] A second route takes 64 bits: `IOFramebuffer::setProperties` (0x1e4ca) accepts `IOFBDebugKeys` → `IOFBDebugKeySetAttribute` and calls `setAttribute(attr->unsigned32BitValue(), val->unsigned64BitValue())` (0x1e6a8 to 0x1e6d0, vtable +0xa28). It's open only when bit 16 of `gIOGDebugFlags` is set (0x1e4d8, 0x1e4e5; otherwise 0xe00002e2). The flags start at 3 and take the `iog` boot-arg (0xbfe6 to 0xc015); other writers weren't traced. The public source at main has no `setProperties` [I]. Who may call `setProperties` on a framebuffer wasn't read.
- [I] So on 25G241 nothing Apple ships puts metadata into the AMD driver through `'hdrm'`, and it would answer "unsupported" if something did. Units: the driver copies and prints raw values, and with no producer nothing shows the scale. CTA-861.3's units are what the field names suggest.

### What CoreDisplay does send: Apple's EDR packet
- [V] CoreDisplay calls `_IOPresentmentSetSDP` once (0x7ff805384f7e, stub 0x7ff805439d0e), in `CoreDisplay::Display::SetEDRMetaDataAttributes(bool, float, bool, float, bool, float, bool, float)` (0x7ff805384d2a). It logs backlight level, reference white, maximum dimming factor and contrast enhancement factor, each with a valid flag (0x7ff805384ec6), and builds a 15-byte packet from them. It returns early when a byte at +0x64 of the display's description has bit 0x80 (0x7ff805384d67); what sets that bit wasn't traced. A non-zero return is logged as "Failed to set SDP" (0x7ff805384fd5).
- [V] It runs from `Display::SetEDRScaleFactor`, both `Display::Present` overloads (again when a state byte at +0x199 changes, 0x7ff80538a460) and `Display::InitializeBrightnessControl`.
- [V] `_IOPresentmentSetSDP` (0x7ff81597ad20) returns 0x10 for an invalid ref; otherwise it calls the ref's object (+0xa0, vtable +0x30). The base class `IOPresentment::IOPresentmentSetSDP` (0x7ff81597f7b8) returns 0x80. `IOPresentmentDisplayPipe::IOPresentmentSetSDP` (0x7ff81598eda4) returns -1 for a null packet. It sends nothing without an IOPresentment connection (0x7ff81598edc5, 0x7ff81598edcb). Otherwise it repacks the packet into 20 bytes (version, framebuffer index, the four valid/value pairs) and calls `IOConnectCallStructMethod` with selector 0x713 (0x7ff81598ee24). It returns 0 either way: the call's result is discarded (0x7ff81598ee29), so a kernel-side failure isn't logged.
- [V] In the kernel, AMDSupport's `AtiDeviceControl::vendor_doDeviceAttribute` takes command 0x713 (0x7c247, call at 0x7cc64) to `setSecondaryDataPacket` (0x80f10). That calls the framebuffer's `setAttributeForConnection(0, 'dsdp', packet)` (0x8104a). `processSdpInfoPacket` (0x36924) checks version 1 and the framebuffer index, then writes the fields into the display path at +0x248 to +0x261 after a fixed header (+0x242 = 0x0400, +0x244 = 0x20). It copies them to every path and calls vtable +0x1a0 (0x36b4c), a function at 0x6a40c without a symbol whose log string names it `AmdDalServices::updateBaobabPacket`; it forwards to stripped code at 0x7b026. The binary's only pointer to 0x6a40c is at 0x2a4150, 0x1a0 past a vtable's first entry at 0x2a3fb0; that this is the object's class is inferred from the slot and the arguments [I]. The user client between the selector and `vendor_doDeviceAttribute` (AppleGraphicsDeviceControl) wasn't read [I].
- This is Apple's own EDR packet ("BaoBab" in the driver), not HDR static metadata: it has no primaries and no mastering luminance. A Mac's AMD driver takes it; whether it sends anything to a non-Apple display isn't known (#42).

### EOTF
- [V] Neither packet carries an EOTF. CoreDisplay's `DisplayPipe::AddEOTF` (0x7ff805403efa) hands its curve to `IOPTransaction::SetPipeGamma` (calls at 0x7ff805403f74, 0x7ff805404487, 0x7ff8054044ee, 0x7ff805405118): the transfer curve is a gamma table in the pipe. The AMD presenter takes flip, gamma, CSC, degamma, post-CSC gamma and timing transactions (`AmdFbPresenter::save*Transaction`, `process*Transaction`), nothing for metadata.
- [I] The packet's EOTF follows from the mode macOS sets: the HDR10 twin has `dynamicRange` HDR10 (RB-0007 §3), which is SMPTE ST 2084. The AMD driver logs a mode's dynamic range (string "HDMI: Encoding: %#x, BPC: %#x, Colorimetry: %#x, Dynamic Range: %#x."); where it turns that into a packet is in the stripped DC code.

### Rules for our framebuffer
- HDR static metadata comes from the display: `hdrMetadataForDisplay` (#25) from the EDID's CTA HDR block, EOTF PQ for an HDR10 twin, written at the mode set. Nothing on 25G241 offers other metadata.
- `setAttribute('hdrm')` returns `kIOReturnBadArgument` for value 0 and `kIOReturnUnsupported` otherwise, as Apple's driver answers. It never dereferences the value and stores nothing. The value is caller-controlled (32 bits through the user client, 64 bits through `IOFBDebugKeySetAttribute` when the IOGraphics debug flag is set), and nothing but Apple's diagnostic dump was found reading the stored block. Differences from Apple's driver: the 64 bytes aren't copied, and Apple's also answers `kIOReturnBadArgument` when its path table is null and in a state we haven't identified (+0x719 bit 0 clear). The same holds for any attribute we implement in `setAttribute`: no value is taken as a pointer there (kernel callers of `setAttributeForConnection` pass packets by pointer, `'dsdp'` among them).
- Open: Apple's EDR packet. We have no AppleGraphicsDeviceControl plugin today, so selector 0x713 has no target of ours. CoreDisplay logs a failure only for a non-zero return (0x10, 0x80, -1); a kernel-side failure is silent. Which case our stack hits isn't tested, and whether a Mac sends the packet to a non-Apple display isn't known: #42.
- Open: how the 30- and 36-byte packets map to DCN's info-packet registers (rung 7). Whether Apple's driver sends a CTA-861.3 packet in HDR10 modes at all, and built from what (only a capture on a real Mac would show it).
