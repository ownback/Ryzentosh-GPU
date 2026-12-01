# ADR-0001: display driver (M1.0)

Status: **proposed, 2026-12-01.** Author: claude-opus-5-5 / xhigh. Independent review: claude-fable-5-2 (pending; findings are listed at the end once they exist). Issue ownback/Ryzentosh-GPU#16. Inputs: [RB-0006](../re/RB-0006-display-ground-truth.md) (Linux ground truth), [RB-0007](../re/RB-0007-display-path-25G241.md) (25G241 facts), [RB-0004a](../re/RB-0004a-metal-loading-chain.md), control-plane ADR-0004, ADR-0005, ADR-0006.

**Nothing here is built or loaded yet.** Every kext build, load or boot below needs the Orchestrator, the EFI lock and an owner test boot.

Legend: [V] verified (the RB says how), [I] inferred, **OWNER** needs the owner's decision.

## Goal

A framebuffer for the RX 7900 XTX on 25G241, later also for the Raphael iGPU, that reaches what the same monitor reaches elsewhere: all modes it can really show, 10-bit, HDR10 over DP at 1440p@240, VRR 48(60)-240 on DP, hot-plug, sleep/wake. Parity reference: an AMD GPU in a Mac Pro. The first milestone (M1.0) is **software-composited desktop on our framebuffer**, with no Metal.

## Decision 1: where the code lives. OWNER, no choice is made here

[V] (RB-0007 §1): IOGraphicsFamily and IOAcceleratorFamily2 are in the **system** KC, and OpenCore links injected kexts only against the **boot** KC. So the kext the layout promises, "RyzentoshGPU.kext in `EFI/OC/Kexts`", cannot be linked as an `IOFramebuffer` or `IOAccelerator` subclass. This changes EFI-END-STATE, so it is the owner's call.

| | (a) One kext in EFI/OC, class reached at run time | (b) One kext in /Library/Extensions (auxiliary KC) | (c) Split: early kext in EFI, graphics classes in the auxiliary KC |
|---|---|---|---|
| **How** | Injected kext (no IOGraphicsFamily in OSBundleLibraries) finds `IOFramebuffer`'s metaclass at run time (`OSMetaClass::getMetaClassWithName`, a public KPI) and builds its subclass by hand: own `OSMetaClass` object plus a vtable derived from IOFramebuffer's | RyzentoshGPU.kext in `/Library/Extensions`, normal link against IOGraphicsFamily and IOAcceleratorFamily2 | Boot-KC kext: PCI wrangler, HW services, DCN code, firmware, ADR-0005 power. Auxiliary-KC kext: thin adapter with the `IOFramebuffer` and accelerator classes, which talks to the core through a versioned interface handed over as an IOService object/function table |
| **What it needs** | No SIP change; `DeviceProperties`/`config.plist` only. **Private ABI**: layout of IOFramebuffer's vtable and its constructor/base methods, found at run time | SIP bits 0x1 (untrusted) and 0x200 (unapproved) stay on, one-time approval in System Settings, a reboot for every update (RB-0007 §4) | Same as (b), plus the OpenCore entry of (a) without private ABI |
| **Interaction with ADR-0004** | Independent. Kernel side needs no AMFI relaxation | Independent of AMFI, but adds SIP bits to the ADR-0004 end state ("SIP as far on as the AMFI exception allows") | Same as (b) |
| **"One repo = one kext", kext in EFI** | Kept, both | One kext kept; its place in the EFI is lost (Ryzentosh-POST must install it) | Broken: two kexts, two install paths, versions must match |
| **Parity / no workarounds** | **Breaks it**: hand-built vtable and constructor are a private-symbol workaround, broken by any macOS update that changes the class. No public header promises it | Kept as far as the kernel side goes (kexts in the auxiliary KC are the documented route). A real Mac's AMD driver is in the system KC, which we can't join | Adapter kept clean; the cross-kext interface is ours |
| **Boot without a display: what happens** | Kext fails early: the framebuffer is missing and the firmware console stays; panic or power-cycle returns to the USB known-good. Nothing persists outside the EFI. **Cleanest rollback** | The kext and the auxiliary KC live on the Data volume, so they load in **every** boot, USB known-good included, unless gated. A panic at load loops both. Recovery is `kmutil trigger-panic-medic` in macOS Recovery, or removing the kext | Adapter is inert unless the core publishes its nub (USB known-good has no core): same protection as (a) for the logic, but a load-time fault in the adapter still affects every boot, as in (b) |
| **Where it runs first** | Earliest | After the Data volume mounts; must appear before `IOKitWaitQuiet` (unmeasured) | Core early, adapter late: the same timing question |
| **Today's precedent** | none | Vermilion (`VermilionAccel`) does exactly this and works, with a daemon that reloads the kext when it is missing | Vermilion (`VermilionBoot` + `VermilionAccel`) is this split |

### In plain words (for the owner)

The driver must use Apple's graphics base classes. They sit in a part of macOS that our bootloader (OpenCore) can't link kexts against. So the kext can't simply live in `EFI/OC/Kexts` the normal way. Three ways out:

- **(a) Keep it in the EFI, and find Apple's classes while running.** You see nothing different: nothing to install or approve, SIP stays as far on as today plans. If a boot goes wrong, power-cycle and the USB boots as always. The price is technical: the driver has to imitate an Apple class by hand, with no promise from Apple that the layout stays the same, and our rules call that a workaround. A macOS update could break it, and nobody has tested it on this machine.
- **(b) One normal kext, installed on the Mac instead of the EFI.** Easiest to build. You must approve it once in System Settings and again after an update, and SIP has to keep two relaxations (the ones you have today). The kext is on the Mac's data volume, so it is present in **every** boot including the USB known-good. We make it do nothing unless the candidate EFI asks for it, but if the kext itself crashes while loading, both boots are affected; the fix is macOS Recovery (`kmutil trigger-panic-medic`).
- **(c) Two kexts:** a small base kext in the EFI, plus an adapter installed on the Mac. The base can start early and rolls back by power-cycle; the adapter has the same approval and SIP cost as (b), and two kexts have to match. Today's Vermilion setup works like this.

*Rollback without a picture:* for all three, the first test boots use the candidate slot only (F8), so a hang is a power-cycle back to the USB. The exception is a crash in (b)/(c)'s installed kext at load time, which needs Recovery.

*Cost against ADR-0004 option A:* A's AMFI relaxation is for the user-space Metal bundle only, and it is independent of this choice. (a) adds nothing. (b) and (c) keep SIP bits 0x1 and 0x200 (kext signing and approval); they do not need AMFI changes. Nothing here touches Apple Secure Boot beyond what OpenCore injection already implies.

*What is verified and what is inferred:* verified on 25G241 (RB-0007 §1, §2, §4, with the commands): where the classes live; that an OpenCore-injected kext is linked against the boot KC only (OpenCore source, and RedNavi's observed failure); that macOS documents the auxiliary-KC route and its reboot-and-approve rule; that Vermilion runs on this machine as the (c) shape; that IONDRV can be kept off with `AAPL,iokit-ignore-ndrv`. Inferred: that an auxiliary kext can't link against an injected kext; that Vermilion's "does not always load" has no known cause; that (a)'s hand-built class is workable at all; that a crash at load loops both boots.

**Lead's recommendation (a recommendation, not a decision):** run G1 and G2 first, because they answer the two unknowns cheaply. If G2 shows the kext loads on every boot before WindowServer's wait, I'd choose **(b)**: one normal kext, normal linking, and the documented Apple route for third-party kexts; the gating makes the USB boot inert, and the SIP cost stays what it is today. Go to **(c)** only if the base must start before the data volume mounts (for example for firmware or power). Choose **(a)** only if G2 fails and G1 shows the class can be reached: it keeps the layout and SIP, but it carries the rule-breaking private ABI. If the owner wants the EFI layout kept above all, the answer is (a), with that cost accepted.

[I] Extra points for the owner:
- "Runtime class" (a) is the only option that keeps the layout and the SIP end state, and it is the only one whose core mechanism nobody has tested here. Before committing to it, cheap read-only experiments (below, G1) can show whether the metaclass exists at all when the kext runs. Building the vtable is much more work than the probe.
- Option (b)/(c) need the sleeping question "does the auxiliary KC kext load in time" answered (G2); Vermilion's notes say it sometimes does not load at boot.
- [V] (RB-0007 §2) IONDRV does not need to be beaten: the provider property `AAPL,iokit-ignore-ndrv` makes `IONDRVFramebuffer::probe` fail, so a config.plist `DeviceProperties` entry on the GPU's PCI path can keep the firmware framebuffer away **in the candidate only**. That avoids a "squatter" service. Without IONDRV and without our framebuffer, the screen is dark from that point: use it only together with a working one.

Gate experiments, read-only or inert, both need a kext build/load and an owner boot (so: after this ADR is accepted):
- **G1** (for a and c): an injected probe kext with no graphics dependency logs once, at `IOService::start`, whether `getMetaClassWithName("IOFramebuffer")` is non-null and, if not, when it becomes so (a notification on `IOFramebuffer`'s availability via matching), and the time against `IOKitWaitQuiet`. It registers no class, no nub, no display.
- **G2** (for b and c): an auxiliary-KC kext with an empty `IOService` that matches only when a property put there by the candidate EFI exists. Logs: boot time, attach time, whether it loads on each of three boots, whether the USB known-good boot leaves it inert.

Rules that hold for all three options:
- **Gate by construction.** The driver does nothing unless the candidate EFI provides a boot-arg and the OpenCore `DeviceProperties` entry. On the known-good USB both are absent.
- **A kill switch** (boot-arg) checked before any register access.
- No code in the kext may run before `start()` (no static constructors with work).

## Decision 2: IOFramebuffer shape

Follow the **responsibilities** of Apple's AMD stack (RB-0007 §2), with our own code and names:

1. **Wrangler** (`IOService`, PCI match on 0x744c and 0x164e): claims the device, sequences HW services → controller → accelerator through properties on the PCI node, as Apple does. [V] for the pattern. It never touches IOFramebuffer. In options (a)/(c) it can run early.
2. **Display controller** (one per GPU): owns DCN, DMUB, PSP/SMU clients, link training, HPD, EDID, and the mode list.
3. **One framebuffer object per physical output** (RX 7900 XTX: DP-1..3 and HDMI-A-1, the connectors in RB-0006 §9; iGPU HDMI and DP), each an `IOFramebuffer` subclass. [I] that one object per output (rather than per OTG) is the right granularity; the DCN 3.2 limit of four OTGs matches the dGPU's four outputs. Interface: the `IOFramebuffer.h` pure virtuals (`getApertureRange`, `getPixelFormats`, `getDisplayModeCount`, `getDisplayModes`, `getInformationForDisplayMode`, `getPixelFormatsForDisplayMode`, `getPixelInformation`, `getCurrentDisplayMode`) plus `setDisplayMode`, `enableController`, `setCursorImage/State`, `registerForInterruptType` (VBL), `getTimingInfoForDisplayMode`, `validateDetailedTiming`, `setDetailedTimings`, `getDDCBlock`, `connectFlags`, `getAttribute(ForConnection)`, `setAttribute(ForConnection)`, `getStartupDisplayMode`, `connectionChange`, power-state methods. Rule from RedNavi: `getAttributeForConnection` may get a NULL value pointer; never write through it.
4. The **accelerator** object is separate and not part of M1.

## Decision 3: modes, VRR, HDR and EDR

**Modes** come from PR #18's parser and planner: the monitor's EDID (all blocks, also DisplayID) → mode list → link plan per output. The mode list published to IOFramebuffer holds only modes that the planner proves to fit the trained link and that pass `validateDetailedTiming`. The framebuffer publishes `IOFBTimingRange` (`IODisplayTimingRangeV2`) from the same data, so macOS does not invent modes outside the plan. EDID bytes are passed through **unpatched** [parity]; the 60 Hz VRR floor is an EDID question, see below.

**VRR (DP).** [V] (RB-0007 §3): macOS offers a variable mode when the mode has a non-zero `verticalBlankingExtension`, the timing range has `kIORangeSupportsVRR`, and the EDID says DisplayPort with continuous frequency. The plan: fixed modes as they are (extension 0) plus one **variable twin** per (resolution, max refresh) that carries the extension. The extension is `floor(line rate / min refresh) − vtotal` (PR #18 `verticalBlankingExtension`: 1440p240 gives 4856 for 60 Hz, 6474 for 48 Hz). Hardware side: DRR via OTG V_TOTAL_MIN/MAX and the DMUB DRR path, as Linux does (RB-0006 §7).

**VRR floor: OWNER.** The EDID says 48 Hz; the owner wants 60 (OLED flicker near 48 [O in Vermilion notes]). The label in System Settings comes from the EDID, and changing the EDID makes macOS treat the display as new. Options: (i) advertise EDID-true 48 and let the hardware stop at 60 (label and behaviour differ); (ii) advertise `verticalBlankingExtension` for 60 only, without touching the EDID (the label may still say 48); (iii) patch the EDID copy macOS sees (Vermilion's way; it creates a new display identity). Recommendation if asked: (ii), verify with the panel.

**HDMI.** [V] CoreDisplay's HDMI VRR and FRL switches are off by default. We don't flip a system preference (parity). So HDMI offers fixed modes only until Apple's side enables them; VRR on HDMI is not promised.

**HDR/EDR.** [V] (RB-0007 §3): macOS offers HDR when `supportedDynamicRangeModes` has HDR10 and a **different mode ID** for the HDR10 version exists; it calls `setDisplayMode(twin, depth)` and builds no metadata itself. Plan: for every mode on a 10-bit-capable link an **HDR10 twin** (same timing, `dynamicRange = HDR10`, 10 bpc BT.2020 RGB); the driver writes the HDR static metadata (from the EDID's CTA HDR block and the display's luminance) into the DP SDP / HDMI DRM infoframe at mode set. CoreDisplay hides HDR-only modes from its list, so twins don't clutter System Settings. EDR headroom is CoreDisplay's work from the display's luminance data; the driver supplies those capabilities and the 10-bit (later 16F) formats. [I] for the EDR part.
- **DP:** HDR10 to 1440p@240 (DSC), per RB-0006.
- **HDMI:** HDR10 twins only up to 120 Hz. **1440p@240 HDR twins are off by default on HDMI**: the only evidence is a black screen, cause unknown (RB-0006 §5), and an untested 10G×4 link would give the owner a black screen they can't see to undo. Enabling it is a later opt-in after a capture (bridge 0006) shows a picture at 4:2:2 or another cable.

**Bit depth and formats.** First milestone: 32-bit BGRA (SDR, 8 bpc). 30-bit and 64-bit half float follow with HDR; the modes list them only when the pipe is programmed for them.

## Decision 4: firmware

- M1 rungs 0–4 below need **no firmware upload**: they reuse the VBIOS/GOP state (DMUB running, link up).
- Later display work (own DMCUB, DSC/FRL at rates GOP doesn't train, power) needs DMCUB, PSP SOS/TA and SMU firmware, from the user's system, not from our repo or release. **OWNER:** which source: (i) Ryzentosh-POST downloads linux-firmware from kernel.org and checks SHA-256 against a list in the repo, or (ii) the user supplies the files. The kernel reads them with `OSKextRequestResource` (public KPI, RB-0007) from the installed kext's Resources, or through a root-only user client fed by a helper. An EFI-injected kext has no resource path, so in option (a) the second way is the only one.
- Every blob is checksummed against an allow-list (name, size, SHA-256) **before** any upload. Wrong hash, or no firmware: log once, stay on the firmware/GOP state, never half-initialise. The PSP is the only party that validates signatures; we never bypass it.
- The exact upload order (PSP bootloader → SOS → TA → SMU → DMUB) is unresearched for this card in macOS: research issue, no code from amdgpu.

## Decision 5: be there before IOKit goes quiet

WindowServer picks its compositor once per launch after `IOKitWaitQuiet` (60 s then 240 s, RB-0004a). Our framebuffer must exist and have a current mode **before** the first WindowServer wait ends. So in (a)/(c) the wrangler starts at PCI match. Firmware loading must not block matching: do it asynchronously after the framebuffer is registered, with the GOP mode as the current mode until then. No boot script, no WindowServer restart (that is the defect `phxboot`). T-0002 checks the software compositor; T-0003 checks the one-launch rule. In options (b)/(c) the arrival time is unknown (G2 measures it).

## Decision 6: coexistence with the live Vermilion stack (test boots only)

Vermilion boots from the same Data volume, so it is the main hazard during development:
- **Never two drivers on one device.** The candidate EFI removes `VermilionBoot.kext` (and the other Vermilion EFI kexts) and has our entry. Vermilion's auxiliary kext stays installed: its personalities require a provider that VermilionBoot publishes (`PhxDisplay`, or the property `nmxgpu-claimed`), so it stays inert [I, from its Info.plist].
- **The `local.phxboot` LaunchDaemon still runs in every boot.** It waits for Vermilion state, then may restart WindowServer and rewrite WindowServer preferences [from its script: it reads `debug.phxfb0_offer` and imports `com.apple.windowserver`]. A candidate boot must not be disturbed by it. It has an off switch file (`phxboot-off`); creating or removing it is an owner action (**OWNER**).
- The candidate uses its own log/identifier prefix `RyzentoshGPU`, its own properties, and reads no Vermilion state. Vermilion's user-space bundles (`/Library/GPUBundles`) are untouched.
- Dual-GPU: a later test with the iGPU as the boot GPU must not hold a Vermilion-driven dGPU at the same time.

## Decision 7: hot-plug and multi-monitor

- HPD through the IH interrupt ring (MSI) when the HW-services component has interrupts; until then, polling is not used: hot-plug simply does not work in rungs 1–5 and the docs say so (a polling loop would be a defect).
- A hot-plug runs EDID → parser → planner → `connectionChange()`/`handleEvent` on the affected framebuffer; a mode set on one output never touches another output's OTG/PHY. Sinks without an EDID get no framebuffer.
- Multi-monitor only after single-output mode set is proven; the planner's bandwidth model then needs the second pipe's budget (not modelled yet: that is a gap in PR #18, recorded as an issue).

## Decision 8: component split inside RyzentoshGPU (whatever Decision 1 says)

`src/framebuffer/` (modes, EDID, link; done in PR #18), `src/hwservices/` (PSP/SMU/DMUB, VBIOS, clocks, IH, power), `src/controller/` (wrangler, PCI, display controller, HPD), `src/accelerator/` (later), `src/common/` (logging, MMIO accessors with a register allow-list, locks), and one adapter per option: `src/iofb/` holds **all** the IOFramebuffer code and nothing else, so (a), (b) and (c) only differ in `iofb` and the build.
- Lock order: workloop (`IOWorkLoop` per controller) → controller lock → link lock; `IOFramebuffer` calls never call back into WindowServer paths while a lock is held.
- MMIO accessor has an explicit allow-list per block; reads of gated blocks are forbidden (RedNavi's hang).
- Register **writes** go through a recorder (sequence log persisted through the kernel log before the write) so that the last line before a hang survives in `log show` (there is no serial console).
- Kernel stack budget 1 KB per frame; host tests include the frame check (`make kextcheck`, PR #18).

## Decision 9: test ladder (each rung one candidate boot unless noted; every rung is F8 → internal, USB first in the BIOS)

| Rung | What happens | Writes hardware? | Fails safely because |
|---|---|---|---|
| 0 | Host tests, `make show`, `make live` (PR #18) | no | no boot needed |
| 0.5 | G1/G2 probes from Decision 1 (log only) | no | no class/nub registered; the normal IONDRV desktop stays |
| 1 | **Read-only identification**: match the PCI device, map BAR5, read the IP discovery table, VBIOS image and the GOP framebuffer layout, log them. No `IOFramebuffer`, no match category, IONDRV untouched | no (read-only, allow-listed registers) | IONDRV desktop stays; a hang comes from a gated-block read, and is a bug of our allow-list |
| 2 | **Adopt the GOP framebuffer**: publish one `IOFramebuffer` over the existing scanout, one mode, software compositor (T-0002). No mode set. IONDRV kept off by the candidate's `AAPL,iokit-ignore-ndrv` property | no | no registers written; wrong result = black screen until power-cycle back to the USB |
| 3 | Software cursor, VBL interrupt (polled OTG status only where reading is safe), gamma as no-op | few status reads | as 2 |
| 4 | Full EDID through AUX/DDC (first writes: AUX/I2C engines only) | yes, AUX block | link and scanout unchanged |
| 5 | Same-timing mode set (re-program the current mode, then go back), one resolution change at 60 Hz SDR | yes, OTG/plane/PHY | 15-s auto-revert to the GOP mode if the new mode is not confirmed; power-cycle returns to USB |
| 6 | Link training modes, SDR up to 120 Hz, then 1440p@240 DSC | yes | same auto-revert |
| 7 | HDR10 twin, VRR twin, HDMI TMDS, HDMI FRL | yes | same; HDMI HDR@240 is off by default |
| 8 | Hot-plug, second output, sleep/wake ×3, firmware upload | yes | power-cycle |
| 9 | Accelerator (separate ADR) | - | - |

Rules: one change per boot; a rung is passed only with a boot report and an owner statement; a failed rung stops the ladder until the evidence is in the PR; rungs 4+ need a Fable-reviewed register-write list first. Nothing is ever written to the ESP by the driver.

## Options considered and rejected

- **DriverKit:** no graphics family (RB-0004a); kernel kext only.
- **Reuse IONDRVFramebuffer or IOBootFramebuffer:** single mode, no mode set, no VRR/HDR. Fine as the current desktop and as the baseline to fall back to.
- **Copying or shipping IOGraphicsFamily:** Apple-owned, and it would duplicate the classes.
- **Building custom boot/system KCs on disk** (`kmutil create`): breaks the sealed system volume; forbidden by the pipeline rules.
- **Patching symbols (Lilu-style) in the running kernel:** a workaround and a parity violation; the closest thing is option (a)'s hand-built vtable, which is why it is marked as breaking the rule.
- **Vermilion's approach of replaying recorded register sequences per mode:** not clean, not general; we derive registers from modes and use captures only as tests.

## Owner decision points (sent to the Root Orchestrator)

1. **Where the kext lives:** (a), (b) or (c). Includes whether SIP bits 0x1 and 0x200 and System-Settings approvals are acceptable as the price of (b)/(c). EFI-END-STATE changes either way.
2. Approve **G1/G2** probes as the next step (kext build and load with no driver code; before any option is chosen).
3. **VRR floor**: 48 (EDID) or 60; and whether (ii) above is fine.
4. **HDMI HDR@240 off by default** until a capture shows a picture.
5. **Firmware source** for later rungs (POST download with checksum, or user-supplied).
6. **`phxboot` off switch** during candidate boots (owner creates and removes the file).

## Consequences

- EFI-END-STATE's RyzentoshGPU row becomes provisional until point 1 is decided.
- INTERFACES.md gets a "published interface" section once the nub/interface between core and adapter exists (c).
- M1.2 (parser) stays valid for every option; nothing in PR #18 depends on Decision 1.

## Open questions

- Arrival time of an auxiliary KC kext vs `IOKitWaitQuiet` (G2), and why Vermilion's kext sometimes does not load.
- Whether CoreDisplay accepts our 30-bit/HDR twins on a display it already knows (display identity).
- EDR headroom source; brightness control (DDC/CI) routing.
- FRL rate selection and the capacity model (issue to file); the VBIOS objects for this board; firmware sequence; IH/HPD; MST (not planned).
- Who owns the display sleep/wake vs the SMU power state in ADR-0005 option B.
