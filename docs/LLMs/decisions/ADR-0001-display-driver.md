# ADR-0001: display driver (M1.0)

Status: **proposed, 2026-12-01.** Author: claude-opus-5-5 / xhigh. Independent review: claude-fable-5-2 / high, first pass "not yet" (3 blocking, 9 should-fix); this text is the rewrite, and a fresh re-check is pending. See "Review record" at the end. Issue ownback/Ryzentosh-GPU#16. Inputs: [RB-0006](../re/RB-0006-display-ground-truth.md) (Linux ground truth), [RB-0007](../re/RB-0007-display-path-25G241.md) (25G241 facts), [RB-0004a](../re/RB-0004a-metal-loading-chain.md), control-plane ADR-0004, ADR-0005, ADR-0006.

**Nothing here is built or loaded yet.** Every kext build, load or boot below needs the Orchestrator, the EFI lock and an owner test boot.

Legend: [V] verified (the RB says how), [I] inferred, **OWNER** needs the owner's decision.

## Goal

A framebuffer for the RX 7900 XTX on 25G241, later also for the Raphael iGPU, that reaches what the same monitor reaches elsewhere: all modes it can really show, 10-bit, HDR10 over DP at 1440p@240, VRR 48(60)-240 on DP, hot-plug, sleep/wake. Parity reference: an AMD GPU in a Mac Pro. The first milestone (M1.0) is **software-composited desktop on our framebuffer**, with no Metal.

## Decision 1: where the code lives. Not ready for a decision

**This section replaces an earlier version that recommended probes "G1" and "G2" and an option (a). All three are withdrawn:** G2 was not harmless (it writes to `/Library/Extensions` and rebuilds the auxiliary KC that the known-good's own framebuffer lives in), G1 tested nothing useful, and (a) does not work (below). Found by the independent review.

### The problem

[V] (RB-0007 §1) IOGraphicsFamily and IOAcceleratorFamily2 are in the **system** KC. OpenCore links injected kexts only against the **boot** KC. So "one RyzentoshGPU.kext in `EFI/OC/Kexts`" can't be an `IOFramebuffer` or `IOAccelerator` subclass. EFI-END-STATE's row is provisional until this is solved.

### Facts the options rest on

| Fact | Mark |
|---|---|
| Boot order: boot KC, then system KC, then auxiliary KC. The kernel refuses the auxiliary KC before the system KC | [V] xnu-12377.1.9 `OSKext.cpp` (an older point release than the installed 12377.161.15) |
| One driver per match category. Candidates of one matching pass are tried by score; if `start` fails, the next one is tried. A category that already has a client is **not** taken over later (the replacement rule covers only boot-KC drivers on the root-media path) | [V] `IOService.cpp`, same release |
| IONDRV: category `IOFramebuffer`, scores 20000 (name `display`) and 0 (PCI class), `OSBundleRequired` = Safe Boot. Apple's AMD wrangler: same category, score 60000 | [V] KDK Info.plists |
| Safe Mode loads only kexts whose `OSBundleRequired` is Root, Local-Root, Network-Root, Safe Boot or Console | [V] `OSKext.cpp` |
| The auxiliary KC on this machine holds `org.vermilion.accel`, the known-good's framebuffer and accelerator | [V] `kmutil showloaded` |
| In 6 of 6 logged boots (27 Nov to 1 Dec) that kext was marked loadable 7.1 to 8.8 s after the kernel started and 4.0 to 5.5 s after WindowServer's first log line | [V] unified log, times to about 1 s |
| In today's boot the first WindowServer (started 07:51:05.3) opened its one framebuffer at 07:51:14.7, about 4 s **after** the auxiliary kext became loadable. Later the legacy `phxboot` job restarted WindowServer | [V] one boot; that it was `IOKitWaitQuiet` that held it is [I] |
| `kmutil trigger-panic-medic` (Recovery only) removes the **whole** auxiliary collection and **all** kext approvals | [V] man page |
| `AAPL,iokit-ndrv` is a marker IONDRV sets, not a hook for a driver of ours | [V] KDK disassembly |
| `IOFramebuffer` is abstract (`MetaClass::alloc` returns NULL); a class object created outside a kext's load window is logged and not registered | [V] KDK; `OSMetaClass.cpp` |

### Options

- **(a) One kext in the EFI that reaches the class at run time: rejected.** The base class is abstract, its constructor and class object are not exported to an injected kext, and a subclass can't be registered after loading. What remains is resolving private symbols in the running kernel, which the parity rule forbids.
- **(b) One kext in `/Library/Extensions` (auxiliary KC).** Normal linking. IONDRV (system KC) owns the category before our kext arrives [I, from the two rules above], so (b) works only if something keeps IONDRV off, and the known static way (`AAPL,iokit-ignore-ndrv` in the EFI) also applies in boots where our kext does not exist.
- **(c) Early core in the EFI (boot KC) plus a framebuffer adapter in the auxiliary KC.** The core takes the `IOFramebuffer` category by score, as Apple's wrangler does, and offers a nub to the adapter. If the gate is missing, the core's `probe` returns NULL and IONDRV attaches as today. If the adapter does not show up, the core has to give the device back (a watchdog that terminates the core so that IONDRV matches again). That watchdog is unproven.
- **Static `AAPL,iokit-ignore-ndrv` is never shipped in any option.**
- **Security cost of (b) and (c):** a third-party kext in the auxiliary KC needs SIP to stay relaxed on that installation, as it is today for Vermilion's. Which bits are the minimum (`0x1` + `0x200` is the usual set) and whether one approval is enough are [I].

### What happens in each kind of boot

"Candidate" = the internal slot chosen with F8. "Known-good" = the USB stick, the BIOS default, today with the Vermilion kexts.

| Boot | (b) with static ignore-ndrv | (c) with score and watchdog | How to get the picture back |
|---|---|---|---|
| Candidate, normal | Dark from the kernel's console handover until our kext attaches (at least 7 to 9 s). If it doesn't load: black | Dark until the adapter attaches; if it doesn't, IONDRV returns after the watchdog time [I, unproven] | Power-cycle; the USB boots by default |
| Candidate, Safe Mode | Black: our kext isn't loaded [I] and IONDRV is kept off | IONDRV, as today, if the core leaves `OSBundleRequired` unset so it isn't loaded [V for the rule, I for our case] | Power-cycle |
| Recovery or installer started from the candidate | Black: no auxiliary KC [I], IONDRV kept off | IONDRV after the watchdog time [I], if OpenCore injects the core there at all [I] | Power-cycle. **Rule: Recovery is never started from the candidate** |
| Known-good, normal | Our kext is present but inert without the candidate's property. **If our kext crashes at load, or the rebuild of the auxiliary KC fails, the known-good is affected too** | Same for the adapter; the core isn't there | See "the open hole" |
| Known-good, Recovery | As today | As today | **What it shows today is not known** |
| Known-good, Safe Mode | As today | As today | **What it shows today is not known** |
| macOS update or installer reboots | They run through the BIOS default, so the known-good | Same | As the known-good |

**The open hole.** The known-good's picture depends on the same auxiliary KC that (b) and (c) have to change. If a change breaks it, rescue goes through Recovery, and it is not known whether Recovery shows a picture on this machine today (it starts through the same known-good EFI). `trigger-panic-medic` would also remove Vermilion's kext, so it is not a way back to the known-good; afterwards the approvals have to be given again.

### What has to be known first (nothing here changes the machine except where stated)

| # | Question | How | Who |
|---|---|---|---|
| Q1 | Do Recovery and Safe Mode via the known-good show a picture today? | Look, at a reboot that happens anyway | owner |
| Q2 | What does the known-good show when its auxiliary kext does not load (Vermilion's notes say that happens)? | Read the notes as facts | Lead |
| Q3 | Does WindowServer always wait for the auxiliary KC? Today it did (one boot, table above) | Existing logs, more boots | Lead |
| Q4 | Can a saved auxiliary KC be put back, and from where? | Documentation, then only on the test installation (Q6) | Lead, owner |
| Q5 | Does a core that gives the device back really let IONDRV attach again? | Test installation | owner boot |
| Q6 | **A separate macOS installation for tests** (own volume group or disk, so its auxiliary KC and approvals are not the known-good's) | Needs space or a disk | owner |

**Lead's leaning (not a recommendation):** no option is ready. If the questions come out well, (c) looks better than (b), because Safe Mode, Recovery and a boot without the adapter fall back to IONDRV by construction instead of by an EFI property. Nothing that touches `/Library/Extensions`, the auxiliary KC or `DeviceProperties` should run on the installation the known-good boots from; Q6 comes first.

### In plain words (for the owner)

Apple's graphics base classes sit in a part of macOS that our bootloader can't link against. A driver that uses them must be installed on the Mac itself, in a collection of extra kexts. Today's display driver for the USB known-good lives in that same collection. If we change the collection and something goes wrong, both the test setup and your known-good can lose the picture, and I don't know whether Recovery would still show one. So I'm not asking you to choose yet. The safe way forward is a second macOS installation, used only for tests, so that a mistake there can't reach the one you work on. Until then the work that needs no kext goes on.

Rules for every later option: the driver does nothing unless the candidate EFI asks for it; a kill switch is checked before any register access; no code runs before `start()`; nothing is ever written to the ESP by the driver.

## Decision 2: IOFramebuffer shape

Follow the **responsibilities** of Apple's AMD stack (RB-0007 §2), with our own code and names:

1. **Wrangler** (`IOService`, PCI match on 0x744c and 0x164e): claims the device, sequences HW services → controller → accelerator through properties on the PCI node, as Apple does. [V] for the pattern. In option (c) it runs early, claims the `IOFramebuffer` match category by score, and its `probe` returns NULL when the gate is missing (so IONDRV attaches as today). It doesn't link against IOGraphicsFamily.
2. **Display controller** (one per GPU): owns DCN, DMUB, PSP/SMU clients, link training, HPD, EDID, and the mode list.
3. **One framebuffer object per physical output** (RX 7900 XTX: DP-1..3 and HDMI-A-1, the connectors in RB-0006 §9; iGPU HDMI and DP), each an `IOFramebuffer` subclass. [I] that one object per output (rather than per OTG) is the right granularity; the DCN 3.2 limit of four OTGs matches the dGPU's four outputs. Interface: the `IOFramebuffer.h` pure virtuals (`getApertureRange`, `getPixelFormats`, `getDisplayModeCount`, `getDisplayModes`, `getInformationForDisplayMode`, `getPixelFormatsForDisplayMode`, `getPixelInformation`, `getCurrentDisplayMode`) plus `setDisplayMode`, `enableController`, `setCursorImage/State`, `registerForInterruptType` (VBL), `getTimingInfoForDisplayMode`, `validateDetailedTiming`, `setDetailedTimings`, `getDDCBlock`, `connectFlags`, `getAttribute(ForConnection)`, `setAttribute(ForConnection)`, `getStartupDisplayMode`, `connectionChange`, power-state methods. Rule from RedNavi: `getAttributeForConnection` may get a NULL value pointer; never write through it.
4. The **accelerator** object is separate and not part of M1.

## Decision 3: modes, VRR, HDR and EDR

**Modes** come from the parser and planner of PR #18 and the variant builder of PR #24: the monitor's EDID (all blocks, also DisplayID) → mode list → link plan per output. The mode list published to IOFramebuffer holds only modes that the planner proves to fit the trained link and that pass `validateDetailedTiming`. The framebuffer publishes `IOFBTimingRange` (`IODisplayTimingRangeV2`) from the same data, so macOS does not invent modes outside the plan. EDID bytes are passed through **unpatched** [parity]; the 60 Hz VRR floor is an EDID question, see below.

**VRR (DP).** [V] (RB-0007 §3): macOS offers a variable mode when the mode has a non-zero `verticalBlankingExtension`, the timing range has `kIORangeSupportsVRR`, and the EDID says DisplayPort with continuous frequency. The plan: fixed modes as they are (extension 0) plus one **variable twin** per (resolution, max refresh) that carries the extension. The extension is `floor(line rate / min refresh) − vtotal` (PR #18 `verticalBlankingExtension`: 1440p240 gives 4856 for 60 Hz, 6474 for 48 Hz). Hardware side: DRR via OTG V_TOTAL_MIN/MAX and the DMUB DRR path, as Linux does (RB-0006 §7).

**VRR floor: OWNER.** The EDID says 48 Hz; the owner wants 60 (OLED flicker near 48 [O in Vermilion notes]). The label in System Settings comes from the EDID, and changing the EDID makes macOS treat the display as new. Options: (i) advertise `verticalBlankingExtension` for 60 only, without touching the EDID (the label may still say 48: where the label comes from is not verified); (ii) patch the EDID copy macOS sees (Vermilion's way; it creates a new display identity). Advertising 48 and stopping the hardware at 60 is not offered: macOS would pace 48 to 60 Hz that the panel never follows. Recommendation if asked: (i), verify with the panel.

**HDMI.** [V] CoreDisplay's HDMI VRR and FRL switches are off by default. We don't flip a system preference (parity). So HDMI offers fixed modes only until Apple's side enables them; VRR on HDMI is not promised. **Open:** what exactly `enableHDMIFRL` gates is not established. Linux used FRL for 1440p@240 SDR, 4K@120 and 1440p@120 HDR over HDMI, so with the switch off macOS may never show those modes. That would also remove the 120 Hz HDR twins below.

**HDR/EDR.** [V] (RB-0007 §3): macOS offers HDR when `supportedDynamicRangeModes` has HDR10 and a **different mode ID** for the HDR10 version exists; [I] that it then calls `setDisplayMode(twin, depth)` and builds no metadata itself. Plan: for every mode on a 10-bit-capable link an **HDR10 twin** (same timing, `dynamicRange = HDR10`, 10 bpc BT.2020 RGB); the driver writes the HDR static metadata (from the EDID's CTA HDR block and the display's luminance) into the DP SDP / HDMI DRM infoframe at mode set. CoreDisplay hides HDR-only modes from its list, so twins don't clutter System Settings. EDR headroom is CoreDisplay's work from the display's luminance data; the driver supplies those capabilities and the 10-bit (later 16F) formats. [I] for the EDR part.
- **DP:** HDR10 to 1440p@240 (DSC), per RB-0006.
- **HDMI:** HDR10 twins only up to 120 Hz. **1440p@240 HDR twins are off by default on HDMI**: the only evidence is a black screen, cause unknown (RB-0006 §5), and an untested 10G×4 link would give the owner a black screen they can't see to undo. Enabling it is a later opt-in after a capture (bridge 0006) shows a picture at 4:2:2 or another cable.

**Bit depth and formats.** First milestone: 32-bit BGRA (SDR, 8 bpc). 30-bit and 64-bit half float follow with HDR; the modes list them only when the pipe is programmed for them.

## Decision 4: firmware

- M1 rungs 0–4 below need **no firmware upload**: they reuse the VBIOS/GOP state (DMUB running, link up).
- Later display work (own DMCUB, DSC/FRL at rates GOP doesn't train, power) needs DMCUB, PSP SOS/TA and SMU firmware, from the user's system, not from our repo or release. **OWNER:** which source: (i) Ryzentosh-POST downloads linux-firmware from kernel.org and checks SHA-256 against a list in the repo, or (ii) the user supplies the files. The kernel reads them with `OSKextRequestResource` (public KPI, RB-0007) from the installed kext's Resources, or through a root-only user client fed by a helper. An EFI-injected core (option (c)) has no resource path, so the second way is the only one there.
- Every blob is checksummed against an allow-list (name, size, SHA-256) **before** any upload. Wrong hash, or no firmware: log once, stay on the firmware/GOP state, never half-initialise. The PSP is the only party that validates signatures; we never bypass it.
- The exact upload order (PSP bootloader → SOS → TA → SMU → DMUB) is unresearched for this card in macOS: research issue, no code from amdgpu.

## Decision 5: be there before IOKit goes quiet

WindowServer picks its compositor once per launch after `IOKitWaitQuiet` (60 s then 240 s, RB-0004a). Our framebuffer must exist and have a current mode **before** the first WindowServer wait ends. Firmware loading must not block matching: do it asynchronously after the framebuffer is registered, with the GOP mode as the current mode until then. No boot script, no WindowServer restart (that is the defect `phxboot`). T-0002 checks the software compositor; T-0003 checks the one-launch rule.

Evidence so far: the auxiliary KC is available 7 to 9 s after the kernel starts in six logged boots, and in the one boot checked in detail the first WindowServer waited for it (Decision 1). Whether a framebuffer that arrives then always beats the wait is not proven.

## Decision 6: coexistence with the live Vermilion stack (test boots only)

Vermilion boots from the same Data volume, so it is the main hazard during development:
- **The auxiliary KC is shared with the known-good** (Decision 1, "the open hole"). Nothing of ours is added to it on the known-good's installation.
- **Never two drivers on one device.** The candidate EFI removes `VermilionBoot.kext` (and the other Vermilion EFI kexts) and has our entry. Vermilion's auxiliary kext stays installed: its personalities require a provider that VermilionBoot publishes (`PhxDisplay`, or the property `nmxgpu-claimed`), so it stays inert [I, from its Info.plist].
- **The `local.phxboot` LaunchDaemon still runs in every boot.** It waits for Vermilion state, then may restart WindowServer and rewrite WindowServer preferences [from its script: it reads `debug.phxfb0_offer` and imports `com.apple.windowserver`]. A candidate boot must not be disturbed by it. It has an off switch file (`phxboot-off`); creating or removing it is an owner action (**OWNER**).
- The candidate uses its own log/identifier prefix `RyzentoshGPU`, its own properties, and reads no Vermilion state. Vermilion's user-space bundles (`/Library/GPUBundles`) are untouched.
- Dual-GPU: a later test with the iGPU as the boot GPU must not hold a Vermilion-driven dGPU at the same time.

## Decision 7: hot-plug and multi-monitor

- HPD through the IH interrupt ring (MSI) when the HW-services component has interrupts; until then, polling is not used: hot-plug simply does not work in rungs 1–5 and the docs say so (a polling loop would be a defect). The same holds for the VBL interrupt: it needs interrupt-ring writes, so it comes with rung 8, not earlier.
- A hot-plug runs EDID → parser → planner → `connectionChange()`/`handleEvent` on the affected framebuffer; a mode set on one output never touches another output's OTG/PHY. Sinks without an EDID get no framebuffer.
- Multi-monitor only after single-output mode set is proven; the planner's bandwidth model then needs the second pipe's budget (not modelled yet: that is a gap in PR #18, recorded as an issue).

## Decision 8: component split inside RyzentoshGPU (the same for (b) and (c))

`src/framebuffer/` (modes, EDID, link; done in PR #18), `src/hwservices/` (PSP/SMU/DMUB, VBIOS, clocks, IH, power), `src/controller/` (wrangler, PCI, display controller, HPD), `src/accelerator/` (later), `src/common/` (logging, MMIO accessors with a register allow-list, locks), and one adapter per option: `src/iofb/` holds **all** the IOFramebuffer code and nothing else, so (b) and (c) differ only in `iofb`, the nub between core and adapter, and the build.
- Lock order: workloop (`IOWorkLoop` per controller) → controller lock → link lock; `IOFramebuffer` calls never call back into WindowServer paths while a lock is held.
- MMIO accessor has an explicit allow-list per block; reads of gated blocks are forbidden (RedNavi's hang).
- Register **writes** go through a recorder (sequence log persisted through the kernel log before the write) so that the last line before a hang survives in `log show` (there is no serial console).
- Kernel stack budget 1 KB per frame; host tests include the frame check (`make kextcheck`, PR #18).

## Decision 9: test ladder (each rung one candidate boot unless noted; every rung is F8 → internal, USB first in the BIOS)

| Rung | What happens | Writes hardware? | Fails safely because |
|---|---|---|---|
| 0 | Host tests, `make show`, `make live` (PR #18 and the PRs on it) | no | no boot needed |
| 1 | **Read-only identification.** Match the PCI device, read the VBIOS from the ACPI `VFCT` table (no register access) and the GOP framebuffer layout, log them. No `IOFramebuffer`, no match category, IONDRV untouched. Reading BAR5 registers uses an allow-list. **IP discovery is not part of this rung:** its table sits at the top of VRAM, and if macOS maps only part of BAR0, reaching it needs index/data register writes; that source has to be settled first | register reads only, allow-listed | the IONDRV desktop stays; a hang comes from a gated-block read and is a bug of our allow-list |
| 2 | **Adopt the GOP framebuffer:** publish one `IOFramebuffer` over the existing scanout, one mode, software compositor (T-0002). No mode set. IONDRV is kept off by **score** (Decision 1), never by a static property. WindowServer may store settings for the new framebuffer on the data volume | no | power-cycle to the USB |
| 3 | Software cursor, gamma as no-op. **No VBL** (see Decision 7): how WindowServer behaves without one is to be measured | no | as 2 |
| 4 | Full EDID through AUX/DDC (first writes: AUX/I2C engines only) | yes, AUX block | link and scanout unchanged |
| 5 | Same-timing mode set (re-program the current mode, then go back), one resolution change at 60 Hz SDR | yes, OTG/plane/PHY | auto-revert, below |
| 6 | Link training modes, SDR up to 120 Hz, then 1440p@240 DSC | yes | auto-revert |
| 7 | HDR10 twin, VRR twin, HDMI TMDS, HDMI FRL | yes | auto-revert; HDMI HDR@240 is off by default |
| 8 | VBL and HPD interrupts, hot-plug, second output, sleep/wake ×3, firmware upload | yes | power-cycle |
| 9 | Accelerator (separate ADR) | - | - |

**Auto-revert (test-only, rungs 5 to 7).** Before a mode set the driver saves the current register state. It then waits 15 s for a confirmation and otherwise applies the saved state. The confirmation cannot depend on the screen: it is a command the owner sends from another device (for example over SSH), and the absence of one always means revert. The revert uses the same write path as the mode set, so it can fail too; then a power-cycle is the answer, and the rung is failed.

**Boot-arg gate.** Safe only because `boot-args` is in `NVRAM/Delete`. That holds in the Ryzentosh-EFI repository's config; the USB copy has not been checked (precondition for the Orchestrator). It is for research boots only: the end state has empty boot-args, and there the gate is the EFI property alone.

Rules: one change per boot; a rung is passed only with a boot report and an owner statement; a failed rung stops the ladder until the evidence is in the PR; rungs 4+ need a Fable-reviewed register-write list first. Nothing is ever written to the ESP by the driver.

## Options considered and rejected

- **DriverKit:** no graphics family (RB-0004a); kernel kext only.
- **Reuse IONDRVFramebuffer or IOBootFramebuffer:** single mode, no mode set, no VRR/HDR. Fine as the current desktop and as the baseline to fall back to.
- **Copying or shipping IOGraphicsFamily:** Apple-owned, and it would duplicate the classes.
- **Building custom boot/system KCs on disk** (`kmutil create`): breaks the sealed system volume; forbidden by the pipeline rules.
- **Patching or resolving private symbols in the running kernel (Lilu-style):** a workaround and a parity violation. This is also what option (a) of the earlier version amounted to (Decision 1).
- **IONDRV as a host for our driver:** `AAPL,iokit-ndrv` is a marker that IONDRV sets on the device, not a hook [V, KDK].
- **Vermilion's approach of replaying recorded register sequences per mode:** not clean, not general; we derive registers from modes and use captures only as tests.

## Owner decision points

Decision 1 is **not** ready, so it is not on this list. These don't depend on it:

1. **VRR floor:** 60 Hz without touching the EDID (recommended if asked) or an EDID copy with 60. 48 Hz is the display's own value.
2. **HDMI HDR@240 off by default** until a capture shows a picture.
3. **Firmware source** for later rungs: download by Ryzentosh-POST with a checksum, or user-supplied files. (How the files reach the kernel does depend on Decision 1.)

Waiting for Decision 1: the `phxboot` off switch during candidate boots, and the separate macOS installation for tests (Q6).

## Consequences

- EFI-END-STATE's RyzentoshGPU row stays provisional until Decision 1 is made.
- INTERFACES.md gets a "published interface" section once the nub/interface between core and adapter exists (c).
- M1.2 (parser, planner, mode variants, packets, VBIOS tables) stays valid for every option; PRs #18 and #24 to #27 don't depend on Decision 1.

## Open questions

- Decision 1, Q1 to Q6; why Vermilion's kext sometimes does not load; what `enableHDMIFRL` gates.
- Whether CoreDisplay accepts our 30-bit/HDR twins on a display it already knows (display identity).
- EDR headroom source; brightness control (DDC/CI) routing.
- The IP discovery source for rung 1; firmware sequence; IH/HPD; MST (not planned). FRL rates: PR #26. VBIOS objects: PR #27.
- Who owns the display sleep/wake vs the SMU power state in ADR-0005 option B.

## Review record

**First pass (claude-fable-5-2 / high, at 17b7925 plus fe9c637): "not yet".** Blocking: G2 not inert; option (a) not possible and not what G1 tested; boots without the auxiliary KC missing. All three are fixed by withdrawing (a), G1 and G2 and rewriting Decision 1. Should-fix items applied: rung 1 sources, rung 2 by score, rung 3 without polled VBL, defined auto-revert, boot-arg precondition, marks downgraded to [I], the FRL switch, the VRR floor options. The reviewer re-verified the kernel-collection lists, OpenCore's dependency rule, the IONDRV and AMD personalities, the CoreDisplay rules, and about 30 RB-0006 numbers.

**Re-check:** pending.
