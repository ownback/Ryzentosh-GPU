# ADR-0001: display driver (M1.0)

Status: **proposed, 2026-12-01.** 2026-12-04: the owner's answers are recorded (VRR floor 48 Hz, HDMI HDR@240 off, test installation planned by the EFI Lead; firmware source still open), and the HDR/EDR paragraph of Decision 3 is updated after #31 with the Orchestrator's OK. Those edits weren't reviewed again. 2026-12-06: the dev bench (the test installation, without Vermilion) answered rung 0b, Q3, Q4 and Q6 and split Q7; see "State of the questions (2026-12-06)" after the Q table. Not reviewed again either. Author: claude-opus-5-5 / xhigh. Independent review: claude-fable-5-2 / high, four times: three "not yet" (3, then 2, then 2 blocking findings), then "ready after small fixes" at 550b3ce, and once more for the fixes: "ready for 64a6fde"; everything is applied. "Ready" there means fit to be shown to the owner with this status; Decision 1 itself is **not ready for a decision**. See "Review record" at the end. **2026-12-10: amended** (rebased on main; Apple RE findings of ownback/Ryzentosh#41 folded in with their tags; bench RE that couldn't run listed as open questions with the rung each blocks; one owner-decision section). **This amendment has not been reviewed; the claude-fable-5-2 pass is pending.** Status stays proposed. Issue ownback/Ryzentosh#41 (moved there from ownback/Ryzentosh-GPU#16). Inputs: [RB-0006](../re/RB-0006-display-ground-truth.md) (Linux ground truth), [RB-0007](../re/RB-0007-display-path-25G241.md) (25G241 facts), [RB-0004a](../re/RB-0004a-metal-loading-chain.md), control-plane ADR-0004, ADR-0005, ADR-0006.

**Nothing here is built or loaded yet.** Every kext build, load or boot below needs the Orchestrator, the EFI lock and an owner test boot.

Legend: [V] verified (the RB says how; "[V live]" = seen in a live capture on 25G241), [S] read in Apple's IOGraphics-600 source (tag 76285384ff0c, APSL-2.0, study-only), the same version as the KDK's IOGraphicsFamily 600 but **not re-checked against the 25G241 binary** in this pass, [I] inferred, [O] from Vermilion's source, notes or scripts (study-only, not copied; not checked by us unless stated), [P] a claim of other prior art (RedNavi, the 9070XT-9060XT-Hackintosh-macOS repository; both study-only, reimplemented, never copied) **not checked against 25G241**, **OWNER** needs the owner's decision. Nothing tagged [S], [I], [O] or [P] is a verified fact.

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
| System and auxiliary KC are loaded in one request, and **the personalities of both go to IOKit in one call after both are loaded** | [V] `OSKext.cpp:13201-13430`, same release |
| One driver per match category. Matching walks the candidates by score. A higher-score personality whose kext the kernel doesn't have yet makes matching wait ("stalling for module"); a kext in an already loaded KC is loaded in the same pass; if that kext can never load, or the class can't be allocated, or `start` fails, the next candidate is tried | [V] `IOService.cpp:3985-4080`, `IOCatalogue.cpp:636-648`, same release; behaviour of the installed release and on hardware [I] |
| A category that already has a client is not taken over later. Exceptions: a boot-KC client that set `IOPrimaryDriverTerminateOptions` and isn't on the root-media path is, only while `gIOServiceHideIOMedia` is set, terminated with rematch when a non-boot personality matches, and DriverKit personalities | [V] `IOService.cpp:5312-5322, 5452-5477` |
| IONDRV: category `IOFramebuffer`, scores 20000 (name `display`) and 0 (PCI class), `OSBundleRequired` = Safe Boot. Apple's AMD wrangler: same category, score 60000, and it's in the same KC as IONDRV | [V] KDK Info.plists |
| Safe Mode loads only kexts whose `OSBundleRequired` is Root, Local-Root, Network-Root, Safe Boot or Console | [V] `OSKext.cpp:5156-5184` |
| The auxiliary KC on this machine holds `org.vermilion.accel`, the known-good's framebuffer and accelerator | [V] `kmutil showloaded` |
| **The known-good shows two parts of option (c)** (2026-12-01, details in RB-0007 §6): an EFI-injected class (`PhxFBSquatter`, score 30000, category `IOFramebuffer`) takes the dGPU's category first while NVRAM `phxfb-squat` is set, and WindowServer accepts a framebuffer from the auxiliary KC (`PhxAMDFB`) on another nub (`PhxDisplay`, which that kext's accelerator publishes). No IONDRVFramebuffer instance exists. **It doesn't show** a core that publishes the nub (the squatter is `!registered` and has no child), a hand-back, or a framebuffer that is there without a daemon | [V] ioreg, `nvram -p` |
| Nothing gives IONDRV its place back in such a boot: macOS can't clear the NVRAM variable (OpenCore `DisableVariableWrite`), and per Vermilion's notes no failure path brings the firmware display back while the variable is set: the outcomes they list are the daemon's reduced desktop, a dark screen, a hung desktop or an automatic restart, some marked unknown | [V] daemon log; [O] Vermilion's notes |
| Vermilion's notes: a boot with the variable set stays dark until the boot daemon arms the display; Recovery, Safe Mode and the installer squat too, so they would have no display (their mark: unverified). Reset NVRAM in the OpenCore picker is expected to delete the variable (unverified too). They used Recovery on the firmware display only **before** the variable existed | [O], study-only, not checked by us |
| **Reset NVRAM is not a way back.** Vermilion's hard rule and today's daemon log say not to do it: the variable was written from Linux and macOS can't write it again, so afterwards every boot falls back to the firmware display until Linux sets it. The picker entry's removal is planned or already done (whether the USB has the entry isn't known), and a reset without `--preserve-boot` wiped the firmware's boot entries on 2026-11-18 | [V] for the log line (`phxboot.log`, 2026-12-01); [O] for the rest |
| In 6 of 6 logged boots (27 Nov to 1 Dec) the kernel loaded the auxiliary KC 17 to 22 ms after the system KC, 4.9 to 5.8 s after the kernel started (`KextLog: Loading Aux KC`; table in RB-0007 §4). Vermilion's kext is loaded later, by the `phxboot` job's `kmutil load` (the kernel logs "marked as loadable" 7.1 to 8.8 s after the start). That later time says nothing about a kext that IOKit matches by itself | [V] unified log |
| In all six logged boots (all squat boots) the first WindowServer opened exactly one framebuffer (`GPU: FB: 1 of 1 opened`), 8.0 to 9.4 s after its first log line. It was `PhxAMDFB`, which exists only after the daemon's bring-up. WindowServer was killed and restarted by the `phxboot` job about 5 s later | [V] for the order; that it was waiting for a framebuffer is [I] (the log shows only silence from its main thread until then) |
| `kmutil trigger-panic-medic` (Recovery only) removes the **whole** auxiliary collection and **all** kext approvals | [V] man page |
| `AAPL,iokit-ndrv` is a marker IONDRV sets, not a hook for a driver of ours | [V] KDK disassembly (not re-checked by the reviewer) |
| `IOFramebuffer` is abstract (`MetaClass::alloc` returns NULL); a class object created outside a kext's load window is logged and not registered | [V] KDK; `OSMetaClass.cpp` |
| We have never observed an IONDRV desktop on this GPU under 25G241: the known-good never lets it start. Vermilion's notes of 2026-11-19 describe earlier boots without the squat with the firmware framebuffer registered on this card | [V] absence in ioreg; [O] notes |

### Options

- **(a) One kext in the EFI that reaches the class at run time: rejected.** The base class is abstract, its constructor and class object can't be linked by an injected kext, and a subclass can't be registered after loading. What remains is resolving private symbols in the running kernel, which the parity rule forbids.
- **(b) One kext in `/Library/Extensions` (auxiliary KC), matched by score.** Its personality on the `IOPCIDevice` has the category `IOFramebuffer`, a score above 20000 (IONDRV) and **the gate as an `IOPropertyMatch`**, so it isn't matched, and not loaded by matching, where the gate is missing [I: that the EFI property is on the device before its first matching pass is not verified on 25G241; if it arrives late, ours doesn't match and IONDRV does; part of Q7]. By inference from the facts above [I], it's tried before IONDRV in the same pass, and IONDRV is the next candidate when ours is absent or its `start` fails. No EFI core, no static `AAPL,iokit-ignore-ndrv`, no watchdog. **Not shown:** that it beats IONDRV in the first pass on the installed kernel (Q7).
- **(c) Early core in the EFI (boot KC) plus a framebuffer adapter in the auxiliary KC.** Two parts are what the known-good does today: a boot-KC class takes the category **by being first** (its personality exists before IONDRV's), and an auxiliary-KC framebuffer sits on another nub [V for these two, not for ours]. Not shown anywhere: a core that publishes the nub, the hand-back, a framebuffer without a daemon. The core's personality carries the gate as an `IOPropertyMatch`, so without it the core isn't matched and IONDRV can attach. If the adapter doesn't show up, the core must give the device back. The source allows it: `terminate(kIOServiceTerminateWithRematch)` makes the provider register again (`IOService.cpp:2650`; a plain `terminate()` doesn't). **Conditions:** it needs that option, works only while the GOP mode is untouched (ladder rungs up to 3), and it is a timeout in shipped code, which needs a justification under rule 2. Worth evaluating instead of a timeout [I]: `IOMatchDefer`, which defers a boot-KC personality to the pass after the daemon's KCs (`IOService.cpp:4211-4226`).
- **Static `AAPL,iokit-ignore-ndrv` is never shipped in any option.**
- **Security cost of (b) and (c):** a third-party kext in the auxiliary KC needs SIP to stay relaxed, as it is today for Vermilion's. `csr-active-config` is set per EFI configuration, not per installation; approvals are per installation. Which bits are the minimum (`0x1` + `0x200` is the usual set) and whether one approval is enough are [I].

### What happens in each kind of boot

"Candidate" = the internal slot chosen with F8. "Known-good" = the USB stick, the BIOS default, today with the Vermilion kexts. **All cells are [I] unless marked.**

| Boot | (b) by score | (c) by being first | How to get the picture back |
|---|---|---|---|
| Candidate, normal | Until the auxiliary KC is loaded (about 5 to 6 s after the kernel starts) there is no framebuffer; the screen may keep the firmware picture or go dark. Then ours, else IONDRV | Same until the adapter attaches; if it doesn't, the core hands the device back (condition above) | Power-cycle; the USB boots by default |
| Candidate, Safe Mode | IONDRV: our kext has no `OSBundleRequired` and isn't loaded [V for the rule] | IONDRV, if the core has no `OSBundleRequired` either | Power-cycle |
| Recovery or installer started from the candidate | IONDRV: no kext of ours there | IONDRV after the hand-back, if OpenCore injects the core there at all | Power-cycle. **Rule: Recovery is never started from the candidate** |
| Candidate EFI booting the **known-good's installation** | Our kext, its approval and WindowServer's saved settings would be in the installation the known-good uses | Same for the adapter | **Not done with anything of ours installed:** that is what Q6 (a separate test installation) is for. Rung 1 (EFI-injected, installs nothing) is the only exception, under Decision 6's conditions |
| Known-good, normal | The personality doesn't match without the gate, so our code is never loaded. **If the rebuild of the auxiliary KC fails or breaks it, the known-good is affected too** | Same for the adapter; the core isn't there | See "the open hole" |
| Known-good, Recovery | As today | As today | **Probably dark today already, while `phxfb-squat` is set** (no auxiliary KC there). No way to a picture in Recovery is known that doesn't need Linux afterwards; to get out, hold the power button and start the known-good normally. To be looked at once (Q1) |
| Known-good, Safe Mode | As today | As today | **Probably dark for the same reason** (the squatter is `OSBundleRequired` Root [O], the auxiliary kext is not). It tells us nothing Recovery doesn't, and what the daemon does there is untested (its script exits early and leaves a notice for the next start [O]). **Don't try it.** Hold the power button |
| macOS update or installer reboots | They run through the BIOS default, so the known-good | Same | As the known-good; installer phases are probably dark today [O, unverified] |

**The open hole.** The known-good's picture depends on the auxiliary KC and the daemon that (b) and (c) have to live next to. If a change breaks it, the known-good's squat boots stay dark (reachable over the network, per Vermilion's notes). **No tested way back is known.** Deleting `phxfb-squat` should bring up the firmware display (IONDRV, slow), which doesn't need the auxiliary KC [I]. But that isn't a way back to today's known-good: afterwards it runs on the firmware display until the variable is written again from Linux, and Vermilion's own rule forbids Reset NVRAM (facts above). `trigger-panic-medic` would also remove Vermilion's kext, so it isn't a way back to the known-good; afterwards the approvals have to be given again.

### What has to be known first (nothing here changes the machine except where stated)

| # | Question | How | Who |
|---|---|---|---|
| Q1 | Does Recovery via the known-good show a picture today? Expected: dark while `phxfb-squat` is set | Look at one Recovery start, change nothing; if it stays dark, hold the power button. No Reset NVRAM, no Safe Mode | owner |
| Q2 | What does the known-good show when its auxiliary kext does not load? Vermilion's notes: the daemon loads it with `kmutil load -p`; without it a squat boot has no framebuffer: dark, reachable over the network (the reduced desktop needs that kext too) | Answered from notes [O]; not tested | Lead (done) |
| Q3 | How long does WindowServer wait for a framebuffer? In all six logged boots the first one opened one framebuffer 8.0 to 9.4 s after its first log line, about 7 s after the auxiliary KC was loaded [V]; that it was waiting is [I]; not a promise of IOKit | Existing logs (done) | Lead |
| Q4 | Can a saved auxiliary KC be put back, and from where? | Documentation, then only on the test installation (Q6) | Lead, owner |
| Q5 | Does a core that gives the device back really let IONDRV attach again? | Test installation | owner boot |
| Q6 | **A separate macOS installation for tests** (own volume group, so its auxiliary KC and approvals are not the known-good's) | Free space on the current disk (the hardware is fixed); installation method open | owner |
| Q7 | Does an auxiliary-KC personality with a higher score beat IONDRV in the first pass on 25G241, and is the EFI gate property there when matching runs? | Test installation | owner boot |

**State of the questions (2026-12-06), from the dev bench** (the test installation, macOS "Ryzentosh" on disk0s3, booted
by the dev EFI without Vermilion; evidence in TEST-INSTALL-CHECKLIST §8 to §10 on main, raw output in the control plane's
`logs-local/`):

| # | State | What was seen [V unless marked] |
|---|---|---|
| Rung 0b | **passed** (T-0011) | IONDRV (`.Display_boot`, name personality, score 20000) drives the GPU on one mode, 2560×1440×32, equal to rung 1A's console; one WindowServer, software compositor; no EDID |
| Q1 | open | not observable on the bench (it is about the known-good's Recovery) |
| Q2 | unchanged | answered from Vermilion's notes [O] |
| Q3 | **measured** | WindowServer starts 2.5 s before the system KC (IONDRV) can exist and opens the framebuffer 0.77 s after it is loaded (3.1 to 3.3 s after its first line; known-good 8.0 to 9.4 s); that it waits for one is [I] |
| Q4 | **answered** (T-0013) | a saved aux KC copied back from inside the installation is accepted unchanged at the next boot. Installing our kext needs **approval**: `csr-active-config` 0x0A03 doesn't skip it (`kmutil load` rc 27 "not approved to load"); whether System Settings can approve an unsigned kext is open. kernelmanagerd refuses an aux KC holding an unapproved kext, deletes it and rebuilds it from approval history by itself |
| Q5 | open | needs option (c)'s core |
| Q6 | **done** | the bench is a separate installation with its own aux KC and approvals; same NVRAM, SIP and GPU |
| Q7 | **split** | **Q7a** (is a `DeviceProperties` gate on the nub at matching) by OpenCore injection: the next Identify code PR reports it, one "rung 1C" boot answers it (approved in principle). **Q7b** (does an aux personality beat IONDRV by score) needs an approved aux kext: parked until the approval question is the owner's decision |
| Q7a (2026-12-10) | **open** | Ryzentosh-GPU PR #55 (identify kext 0.1.1): rung 1C-a passed on 2026-12-06 (negative control: no property, no gated object); **rung 1C-b (with the `rgpu-gate` property) has not been booted**, so Q7a has no answer yet |

**What this changes for the options:** (b) and (c) both put code into the aux KC, so both need one approval of our kext
(a real Mac needs the same for a third-party kext, which is signed there). Without it neither can be tested end to end.
Rung 1 (injection only) is unaffected: rungs 1A and 1B passed.

**Decision 1 stays open (2026-12-10)** until Q7a (rung 1C-b, PR #55) and Q7b are answered. Q7b needs an approved aux kext, so the approval question (Q4) has to be the owner's call first; see "Owner decision points".

**Lead's leaning (not a recommendation):** no option is ready. (b) is the smaller design and, if Q7 says yes, needs neither the EFI core nor the hand-back. (c) is the fallback. Both put our kext into the same collection as the known-good's, so neither closes the open hole, and nothing that touches `/Library/Extensions`, the auxiliary KC or `DeviceProperties` runs on the installation the known-good boots from. Q6 comes first.

### In plain words (for the owner)

Apple's graphics base classes sit in a part of macOS that our bootloader can't link against. A driver that uses them has to be installed on the Mac itself, in a collection of extra kexts. The USB known-good's display driver lives in that same collection. If we change the collection and something goes wrong, the known-good can lose its picture too. Today an NVRAM setting makes the known-good switch off the plain firmware display, and its own driver isn't available in Recovery. So Recovery through the USB is probably dark already, before we change anything. The only way I know to get the firmware display back removes that setting, and it can only be put back from Linux. So I'm not asking you to choose how the driver is installed yet. What would make it safe is a second macOS installation, used only for tests, so that a mistake there stays out of the installation you work on. It isn't a perfect wall: both use the same Mac, the same NVRAM and the same graphics card, and macOS security stays partly switched off as it is today. Until then the work that needs no kext goes on.

Rules for every later option: the driver does nothing unless the candidate EFI asks for it. For (b) and (c) the request is an EFI property that is part of the matching rules (`IOPropertyMatch`), and `probe` checks only the kill switch. Rung 1, which comes before Decision 1, is the exception: its kext is injected by the candidate EFI and loaded, and `probe` checks a boot-arg and returns NULL without it. In every case a kill switch (not designed yet) is checked before any register access; no hardware access happens before `start()`; nothing is ever written to the ESP by the driver.

## Decision 2: IOFramebuffer shape

Follow the **responsibilities** of Apple's AMD stack (RB-0007 §2), with our own code and names:

1. **Wrangler** (`IOService`, PCI match on 0x744c and 0x164e): claims the device, sequences HW services → controller → accelerator through properties on the PCI node, as Apple does. [V] for the pattern. In option (c) it runs early, takes the `IOFramebuffer` match category by being first, and doesn't link against IOGraphicsFamily. In both options the personality carries the gate (`IOPropertyMatch` on the EFI property).
2. **Display controller** (one per GPU): owns DCN, DMUB, PSP/SMU clients, link training, HPD, EDID, and the mode list.
3. **One framebuffer object per physical output** (RX 7900 XTX: DP-1..3 and HDMI-A-1, the connectors in RB-0006 §9; iGPU HDMI and DP), each an `IOFramebuffer` subclass. [V] Apple's AMD framebuffer (`AMDRadeonX6000_AmdRadeonFramebuffer`) subclasses `IOFramebuffer` directly and overrides 70+ virtuals; its wrangler is an `IOService` on the `IOPCIDevice` in category `IOFramebuffer`, score 60000 (RB-0007 §2). [S] `IODisplayWrangler::makeDisplayConnects` attaches **one** `IODisplayConnect` per `IOFramebuffer` (loop bound 1, `registerService(kIOServiceSynchronous)`, IODisplayWrangler.cpp:236-251), and AppleDisplay reads the EDID from it through `hasDDCConnect`/`getDDCBlock` (IODisplay.cpp:869-907). So, by inference [I], each connector needs its own framebuffer for its own display and EDID; one object per output follows from that, and the DCN 3.2 limit of four OTGs matches the dGPU's four outputs [I for the OTG mapping]. [V live] The 0b tree is `.Display_boot` (IONDRVFramebuffer) → `display0` → AppleDisplay.

   **Required methods.**
   - The eight pure virtuals [S] (IOFramebuffer.h:516-629): `getApertureRange`, `getPixelFormats`, `getDisplayModeCount`, `getDisplayModes`, `getInformationForDisplayMode`, `getPixelFormatsForDisplayMode`, `getPixelInformation`, `getCurrentDisplayMode`. Without them the class can't be instantiated.
   - Methods the family calls and we implement [S]: `enableController`, `setDisplayMode`, `getTimingInfoForDisplayMode`, `validateDetailedTiming`, `setDetailedTimings`, `getAttribute`/`setAttribute`, `getAttributeForConnection`/`setAttributeForConnection`, `registerForInterruptType` (`'vbl '`, `'dci '`, `'dpir'`, see Decision 7), `hasDDCConnect`, `getDDCBlock`.
   - Also planned (from the earlier list, not re-checked in this pass [I]): `setCursorImage`/`setCursorState`, `connectFlags`, `getStartupDisplayMode`, the power-state methods.
   - **Not a method:** `IOFramebuffer` has no `connectionChange` virtual [S]. RB-0007's use of that name refers to an AMD-internal method [I]. Connection changes go through the `'dci '` interrupt proc (Decision 7).
   - The slot order of these virtuals on 25G241 is not established (open question R1, blocks rung 2). Rung 2 implements the full list above safely, including `setDetailedTimings`, because the slots exist from rung 2 on even if no mode set is done.
   - [P] RedNavi: `getAttributeForConnection` may get a NULL value pointer; our code never writes through it, whether or not the claim holds.

   **How user space reaches each framebuffer** (all three paths have to work):
   - [S] The `IOFramebufferUserClient`: `newUserClient(kIOFBServerConnectType)` is exclusive, waits for quiet and calls `open()` (IOFramebuffer.cpp:3985-4024); 21 selectors (IOFramebufferUserClient.cpp:318-358) plus `extSetProperties`.
   - [V] IOPresentment/AGDC, selector 0x713 (Decision 3, EDR).
   - [V live] Direct registry reads: CoreDisplay reads `IOFBNeedsRefresh`, `FB_Triage`/`Triage` and `AAPL,IOGraphics_LER*` from the framebuffer; AppleMCCSControlModule and AppleUpstreamUserClientDriver match `IOProviderClass=IOFramebuffer`.

   **Display identity.** [S, V live] `IODisplayPrefsKey` is the `IOPCIDevice` path plus `-vendor-product-edidHash` (IODisplay.cpp:409-451): saved display preferences follow the PCI device and the EDID, not the framebuffer class.

   **Class name: not chosen yet.** [P] RedNavi says CoreDisplay classifies a GPU by its framebuffer's class name and gives a name without "AMD" software composition (`RedNaviFB/kern_fb.cpp:38-39`). Not checked in CoreDisplay 25G241 (open question R3, blocks rung 2). No `IOFramebuffer` subclass name is fixed before that check.
4. The **accelerator** object is separate and not part of M1.

## Decision 3: modes, VRR, HDR and EDR

**Modes** come from the parser and planner of PR #18 and the variant builder of PR #24: the monitor's EDID (all blocks, also DisplayID) → mode list → link plan per output. The mode list published to IOFramebuffer holds only modes that the planner proves to fit the trained link and that pass `validateDetailedTiming`. EDID bytes are passed through **unpatched** [parity]; the 60 Hz VRR floor is an EDID question, see below.

**Path to WindowServer (2026-12-10).**
- [V] CoreDisplay builds the mode list itself (`IOFBBuildModeList` 0x7ff80535f9e2, `_IOFBInstallMode` 0x7ff805362713). Bit 31 of a mode ID is Apple's and bit 30 marks an alias, so our IDs keep both clear (INTERFACES "Mode IDs in user space").
- [S] CoreDisplay writes back `IOFBConfig{IOFBModes, IOFBDetailedTimings, IOFBScalerUnderscan}` through `extSetProperties` → `doSetDetailedTimings` → the driver's `setDetailedTimings(OSArray*)` (IOFramebuffer.cpp:11650-11680); selector 17 calls `validateDetailedTiming`. [V live] IONDRV carries `IOFBConfig.IOFBModes{ID,AID,DM,DF}`. Whether this write-back already reaches the driver at the first `open()` is not known [I] (open question R5).
- [S] The family has no VRR or HDR logic (`'vrr?'` is unused). VRR travels as data: `IODetailedTimingInformationV2.verticalBlankingExtension` (with stretch and shrink) per mode, and `IODisplayTimingRangeV2.supportedSyncFlags & kIORangeSupportsVRR` (0x10) for the connector.
- **Open: how the timing range reaches CoreDisplay.** The family never uses the `IOFBTimingRange` key [S]. The earlier plan ("the framebuffer publishes `IOFBTimingRange`") is withdrawn until the path is found; whatever carries it must come from the same planner data, so macOS does not invent modes outside the plan.

**VRR (DP).** [V] (RB-0007 §3): macOS offers a variable mode when the mode has a non-zero `verticalBlankingExtension`, the timing range has `kIORangeSupportsVRR`, and the EDID says DisplayPort with continuous frequency. The plan: fixed modes as they are (extension 0) plus one **variable twin** per (resolution, max refresh) that carries the extension. The extension is `floor(line rate / min refresh) − vtotal` (PR #18 `verticalBlankingExtension`: 1440p240 gives 4856 for 60 Hz, 6474 for 48 Hz). Hardware side: DRR via OTG V_TOTAL_MIN/MAX and the DMUB DRR path, as Linux does (RB-0006 §7).

**VRR floor: 48 Hz, as the EDID reports it** (owner, 2026-12-04: option (o), what a Mac does). Code default: `PublishPolicy.vrrFloorHz` 0 = the display's own minimum (#43). Background of the choice: the EDID says 48 Hz; the owner had wanted 60 (OLED flicker near 48 [O in Vermilion notes]). The label in System Settings comes from the EDID, and changing the EDID makes macOS treat the display as new. Options: (o) 48 Hz as the EDID says, which is what a Mac would do; (i) advertise `verticalBlankingExtension` for 60 only, without touching the EDID (the label may still say 48: where the label comes from is not verified, and whether macOS then paces 60 is not either); (ii) patch the EDID copy macOS sees (Vermilion's way; it creates a new display identity). 60 would have been a deliberate deviation from what the display declares. Advertising 48 and stopping the hardware at 60 is not offered: macOS would pace 48 to 60 Hz that the panel never follows.

**HDMI.** [V] CoreDisplay's HDMI VRR and FRL switches are off by default. We don't flip a system preference (parity). So HDMI offers fixed modes only until Apple's side enables them; VRR on HDMI is not promised. **Open:** what exactly `enableHDMIFRL` gates is not established. Linux used FRL for 1440p@240 SDR, 4K@120 and 1440p@120 HDR over HDMI, so with the switch off macOS may never show those modes. That would also remove the 120 Hz HDR twins below.

**HDR/EDR.** [V] (RB-0007 §3): macOS offers HDR when `supportedDynamicRangeModes` has HDR10 and a **different mode ID** for the HDR10 version exists; [I] that it then calls `setDisplayMode(twin, depth)`. Apple's AMD driver has a `kIOFBHDRMetaDataAttribute` handler, but nothing Apple ships in 25G241 was found sending it, and the handler answers "unsupported" even after storing the block (#31; INTERFACES "HDR metadata from macOS"). CoreDisplay's only packet is Apple's EDR packet; its parity for non-Apple displays is open (ownback/Ryzentosh#45, moved from #42). Plan: for every mode on a 10-bit-capable link an **HDR10 twin** (same timing, `dynamicRange = HDR10`, 10 bpc BT.2020 RGB); the driver writes the HDR static metadata (from the EDID's CTA HDR block and the display's luminance) into the DP SDP / HDMI DRM infoframe at mode set. The packet's EOTF follows from the twin (PQ for HDR10). Our `setAttribute('hdrm')` answers as Apple's driver does (BadArgument for 0, else Unsupported) but never reads the value; the PR that adds it needs a host test showing a poisoned value returns Unsupported without a dereference (Orchestrator, 2026-12-04). CoreDisplay hides HDR-only modes from its list, so twins don't clutter System Settings. EDR headroom is CoreDisplay's work from the display's luminance data; the driver supplies those capabilities and the 10-bit (later 16F) formats [I].

**EDR needs an AGDC/IOPresentment path (2026-12-10).** [V] (INTERFACES "HDR metadata from macOS") CoreDisplay sends EDR metadata as Apple's own packet, not CTA-861.3: `CoreDisplay::Display::SetEDRMetaDataAttributes` (0x7ff805384d2a) → `_IOPresentmentSetSDP`, selector 0x713 (0x7ff81598ee24) → AMDSupport `vendor_doDeviceAttribute` → `setAttributeForConnection(0, 'dsdp', pkt)` → `processSdpInfoPacket` (0x36924). The EOTF goes through IOPresentment pipe gamma. So EDR parity needs something that answers IOPresentment's selector 0x713 for our GPU, the job AMDSupport does for Apple's AMD stack, and a `'dsdp'` handler in our framebuffer. Facts around it:
- [V live] On 0b (IONDRV), WindowServer logs `(IOPresentment) Error: Unable to acquire map`; GPUWrangler records `pci`, `agdc 0`, `gpuc 0`, `agdpclient 0`, `accel 0` and `fb0=IONDRVFramebuffer`.
- [S] IOGraphics has no IOPresentment code. It reaches AGDC as `copyMatchingService("AppleGraphicsControl")` (IOFramebuffer.cpp:4645); on a tunnelled PCI device it attaches only if an AppleGraphicsDeviceControl descendant exists (4724-4753).
- What IOPresentment needs from the kernel for its "map", and the AGDC user client, are not established (open question R6, blocks rung 7). This affects ownback/Ryzentosh#45 (EDR packet parity) and ownback/Ryzentosh#52 (HDR10 output, rung 7). Whether HDR10 modes send CTA-861.3 at all is open too.
- **DP:** HDR10 to 1440p@240 (DSC), per RB-0006.
- **HDMI:** HDR10 twins only up to 120 Hz and FRL 6G x3 (code defaults, #43). **1440p@240 HDR twins are off by default on HDMI** (owner, 2026-12-04: off until a capture shows a picture): the only evidence is a black screen, cause unknown (RB-0006 §5), and an untested 10G×4 link would give the owner a black screen they can't see to undo. Enabling it is a later opt-in after a capture (bridge 0006) shows a picture at 4:2:2 or another cable.

**Bit depth and formats.** First milestone: 32-bit BGRA (SDR, 8 bpc). 30-bit and 64-bit half float follow with HDR; the modes list them only when the pipe is programmed for them.

## Decision 4: firmware

- M1 rungs 0–4 below need **no firmware upload**: they reuse the VBIOS/GOP state (DMUB running, link up).
- Later display work (own DMCUB, DSC/FRL at rates GOP doesn't train, power) needs DMCUB, PSP SOS/TA and SMU firmware, from the user's system, not from our repo or release. On the ladder that is rung 8 ("firmware upload") at the latest; whether rung 6's DSC or FRL rates already need it depends on what the GOP has trained [I]. **OWNER:** which source and which delivery; the options and the recommendation are under "Owner decision points" (point B). Source: (i) Ryzentosh-POST downloads linux-firmware from kernel.org and checks SHA-256 against a list in the repo, or (ii) the user supplies the files. **How the files reach the kernel is open:** `OSKextRequestResource` is exported (RB-0007) but whether it works under kernelmanagerd is not verified, and files inside an approved kext's bundle change that kext (a rebuild of the auxiliary KC) or have to be shipped with it (not from our repo). A root-only user client fed by a helper is the other route; a helper that runs at boot needs a justification under rule 2. This question, not the source, depends on Decision 1.
- Every blob is checksummed against an allow-list (name, size, SHA-256) **before** any upload. Wrong hash, or no firmware: log once, stay on the firmware/GOP state, never half-initialise. The PSP is the only party that validates signatures; we never bypass it.
- The exact upload order (PSP bootloader → SOS → TA → SMU → DMUB) is unresearched for this card in macOS: research issue, no code from amdgpu.

## Decision 5: be there before IOKit goes quiet

WindowServer picks its compositor once per launch after `IOKitWaitQuiet` (60 s then 240 s, RB-0004a). Our framebuffer must exist and have a current mode **before** the first WindowServer wait ends. Firmware loading must not block matching: do it asynchronously after the framebuffer is registered, with the GOP mode as the current mode until then. No boot script, no WindowServer restart (that is the defect `phxboot`). T-0002 checks the software compositor; T-0003 checks the one-launch rule.

Evidence so far: the auxiliary KC is loaded 4.9 to 5.8 s after the kernel starts (six boots), and the first WindowServer opened a framebuffer that appeared about 7 s later [V for the order; that it waited is I] (Decision 1). Whether a framebuffer that arrives then always beats the wait is not proven. **From the dev bench (2026-12-06, three boots):** kernelmanagerd loads the system KC (IONDRV) and the aux KC together, after its aux activation, 4.4 to 5.4 s after boot; when it first had to rebuild the aux KC, both came at 6.1 s and WindowServer waited 4.7 s instead of 3.1 s for its framebuffer. So a slow or failed aux activation delays every framebuffer, IONDRV's included; a framebuffer from the aux KC can't be earlier than IONDRV's [I].

**Publish point (2026-12-10).** The once-per-launch compositor choice after `IOKitWaitQuiet` is [V] in WindowServer (RB-0004a: `WSWaitForIOKitReady`, `WSSystemCanCompositeWithMetal`, each a once-block). On the kernel side:
- [S] `IOFramebuffer::start` runs `PMinit`, `joinPMtree`, a path-sorted insert, then `registerService()` at its end (IOFramebuffer.cpp:4833-4874). Plan [I]: our subclass calls the base `start` only when the framebuffer is complete (aperture, one current mode, the pixel format).
- [S] `open()` comes later, from WindowServer's `newUserClient`. In order it runs `probeAccelerator`, `enableController`, and `registerForInterruptType` for `'vbl '`, `'dci '` and `'dpir'` (8940-9300). So [I] `enableController` must not depend on an accelerator (`probeAccelerator` finds none in M1), and the interrupt registrations must succeed (or fail cleanly) before rung 8 has interrupts.
- [S] GPUWrangler probes the accelerator once the PCI or AGDC anchor is quiet, so `IOAccelIndex` is set before `open()` (4555-4570). That matters for rung 9, not for M1.
- [V live] On 0b: IOGraphics init at 21:05:50.011, "Creating FB 1 of 1" at .720, "opened" at .736.
- [I] RB-0007 §6's picture about 14 s after WindowServer's start, on a third-party stack, shows neither when that framebuffer registered nor how WindowServer found it.
- **Open: how WindowServer finds a framebuffer that registers after its first scan** (open question R2, blocks rung 2). Until it is known, the rule stays "registered before IOKit goes quiet", and rung 2 measures it.

## Decision 6: coexistence with the live Vermilion stack (test boots only)

Vermilion boots from the same Data volume, so it is the main hazard during development:
- **The auxiliary KC is shared with the known-good** (Decision 1, "the open hole"). Nothing of ours is added to it on the known-good's installation.
- **`phxboot` loads the auxiliary kext in the known-good's boots** [V, log of 2026-12-01: `kmutil load` by the daemon, pid of a bash under `local.phxboot`]. In a candidate boot without VermilionBoot the installed script, as read [O, not tested], waits up to 60 s for a property VermilionBoot publishes and exits before its `kmutil load`; whether the kernel loads the kext from the auxiliary KC by itself is not known. Either way its personalities stay unmatched (next point).
- **Never two drivers on one device.** The candidate EFI removes `VermilionBoot.kext` (and the other Vermilion EFI kexts) and has our entry. Vermilion's auxiliary kext stays installed: its accelerator personality needs the property `nmxgpu-claimed`, which only VermilionBoot sets; its framebuffer needs a nub (`PhxDisplay`) that the accelerator publishes. So it stays inert [I, from its Info.plist and source].
- **Known-good and NVRAM:** the firmware variable `phxfb-squat` stays set for every boot (macOS can't clear it). A candidate without VermilionBoot ignores it.
- **The `local.phxboot` LaunchDaemon still runs in every boot.** It waits for Vermilion state, then may restart WindowServer and rewrite WindowServer preferences [from its script: it reads `debug.phxfb0_offer` and imports `com.apple.windowserver`]. A candidate boot must not be disturbed by it. It has an off switch file (`phxboot-off`), but the daemon reads it from the installation's data volume, so it also changes the next known-good boot (what that boot shows hasn't been read; per the notes it is not the firmware display while `phxfb-squat` is set). **It isn't used.** A separate test installation (Q6) doesn't have the daemon at all, so it needs no switch. Until Q6 exists, no candidate boot that needs the auxiliary KC or gives macOS a new framebuffer on purpose is run. Rung 1 removes the squatter too (it's in VermilionBoot), so IONDRV may take the card and WindowServer may store settings for it on the known-good's installation: the exposure that moved 0b to the test installation. It needs the owner's and the Orchestrator's agreement to that, and a full read-through of what the daemon does without VermilionBoot, which hasn't been done. A first read [O] shows it would remove its stuck-squat marker (present today; the known-good's next failure then costs one extra automatic restart), change two login-window keys, and, if its `phxboot-desktop` flag existed, delete `phxfb-squat` and restart. Before any of that its pre-start hook (present today) runs as root: it mounts every EFI partition, takes `phxboot-*` flag files staged under `vermilion/flags` (deleting them there) and runs a staged `vermilion/run-once.sh` [O, not tested]. So the candidate EFI must keep `DisableVariableWrite`, and before such a boot the `phxboot-desktop` flag, the in-progress mark and anything staged under `vermilion/` on an EFI partition must be checked absent.
- The candidate uses its own log/identifier prefix `RyzentoshGPU`, its own properties, and reads no Vermilion state. Vermilion's user-space bundles (`/Library/GPUBundles`) are untouched.
- Dual-GPU: a later test with the iGPU as the boot GPU must not hold a Vermilion-driven dGPU at the same time.
- **Since 2026-12-06** (dev bench, Q6 done): candidate boots run on the separate test installation, booted by the dev EFI without any Vermilion kext; it has no `phxboot` daemon and its own aux KC and approvals. NVRAM (`phxfb-squat` included), SIP and the GPU are still shared with the known-good. Rung 1A ran next to VermilionBoot on the known-good's installation (RB-0009, variant A); rungs 1B and 1C on the bench. Everything above still holds for any boot on the known-good's installation.

## Decision 7: hot-plug and multi-monitor

- HPD through the IH interrupt ring (MSI) when the HW-services component has interrupts; until then, polling is not used: hot-plug simply does not work in rungs 1–5 and the docs say so (a polling loop would be a defect). The same holds for the VBL interrupt: it needs interrupt-ring writes, so it comes with rung 8, not earlier.
- A hot-plug runs EDID → parser → planner on the affected framebuffer, then tells IOGraphics through the family's own path (below); a mode set on one output never touches another output's OTG/PHY. Plan [I]: every connector keeps its framebuffer whether or not a sink is attached (one framebuffer per connector, Decision 2); a connector with no sink, or a sink without an EDID, reports that through `connectFlags`/`'cena'` and publishes no modes from an EDID. Rung 2 is the exception by design: it adopts the GOP scanout and publishes no EDID, like IONDRV (TEST-INSTALL-CHECKLIST §6 item 11).
- **The family's hot-plug path without a mux** (2026-12-10; replaces the earlier `connectionChange()`/`handleEvent`, which is not an `IOFramebuffer` method [S]):
  1. [S] The driver calls the `'dci '` interrupt proc it got from `registerForInterruptType`. `connectChangeInterruptImpl` increments `fConnectChange` and starts the family's thread (IOFramebuffer.cpp:8860-8876).
  2. [S] `checkConnectionWork`: a captured display gets a DisplayPort force-retrain instead; the suspend and async branch runs only with `fMuxNeedsBgOn||fMuxNeedsBgOff` (mux only). Otherwise `messageConnectionChange` sends `AppleGraphicsControl->message(kIOFBMessageConnectChange)` (`kIOReturnOffline` discards the change), then `messageClients(kIOMessageServiceIsSuspended, {regID, count})` (1755-1925).
  3. [S] `extGetAttribute('wsch')` → `extProcessConnectionChange`: when `lastProcessedChange ≠ fConnectChange` it runs `destroyDisplayConnects`, then `processConnectChange` (`'chng'`, then `'cena'` and `getDisplayModeCount`, then a search for offline timing 550) (7530-7830). `makeDisplayConnects` runs only on an offline→online change (`displaysOnline(true)`, 7852).
  4. [S] `'wsed'` → `extEndConnectionChange` sends EndConnectChange to AppleGraphicsControl (7476-7514).
  5. [I] WindowServer is the caller of `'wsch'`/`'wsed'`; the source only handles them (selector 18).
  So our side is [I]: answer `'chng'` and `'cena'` from the controller's HPD state, have the new mode list ready before calling the `'dci '` proc, and never block in that proc. Whether this runs as written on 25G241 and on this hardware is open question R7 (blocks rung 8).
- Multi-monitor only after single-output mode set is proven; the planner's bandwidth model then needs the second pipe's budget (not modelled yet: that is a gap in PR #18, recorded as an issue).

## Decision 8: component split inside RyzentoshGPU (the same for (b) and (c))

`src/framebuffer/` (modes, EDID, link; done in PR #18), `src/hwservices/` (PSP/SMU/DMUB, VBIOS, clocks, IH, power), `src/controller/` (wrangler, PCI, display controller, HPD), `src/accelerator/` (later), `src/common/` (logging, MMIO accessors with a register allow-list, locks), and one adapter per option: `src/iofb/` holds **all** the IOFramebuffer code and nothing else, so (b) and (c) differ only in `iofb`, the nub between core and adapter, and the build.
- The IOPresentment/AGDC side that EDR needs (Decision 3) is a separate piece next to `iofb`, not inside the controller: it only translates selector 0x713 into `'dsdp'` on the right framebuffer. Its shape waits for open question R6 [I]; it is not part of M1.0.
- Lock order: workloop (`IOWorkLoop` per controller) → controller lock → link lock; `IOFramebuffer` calls never call back into WindowServer paths while a lock is held.
- MMIO accessor has an explicit allow-list per block; reads of gated blocks are forbidden ([P] RedNavi reports a hang from such reads, and that a full DCN register dump froze the machine; we keep dumps narrow either way).
- Register **writes** go through a recorder (sequence log persisted through the kernel log before the write) so that the last line before a hang survives in `log show` (there is no serial console).
- Kernel stack budget 1 KB per frame; host tests include the frame check (`make kextcheck`, PR #18).

## Decision 9: test ladder (each rung one candidate boot unless noted; every rung is F8 → internal, USB first in the BIOS)

| Rung | What happens | Writes hardware? | Fails safely because |
|---|---|---|---|
| 0 | Host tests, `make show`, `make live` (PR #18 and the PRs on it) | no | no boot needed |
| 0b | **Candidate EFI without Vermilion's kexts and without ours, on the test installation (Q6).** Does IONDRV give a desktop on this card under 25G241? (Not observed by us; Vermilion's notes have a registered firmware framebuffer [O].) No code of ours. On the test installation because WindowServer may store settings for a framebuffer it hasn't seen | no | power-cycle to the USB (settings on the test volume stay there) |
| 1 | **Read-only identification.** Match the PCI device, read the VBIOS from the ACPI `VFCT` table (no register access) and the GOP framebuffer layout, log them. No `IOFramebuffer`; its own `IOMatchCategory` (neither `IOFramebuffer` nor the default one, which a personality without a category gets), so IONDRV is untouched. Reading BAR5 registers uses an allow-list. **IP discovery is not part of this rung:** its table sits at the top of VRAM, and if macOS maps only part of BAR0, reaching it needs index/data register writes; that source has to be settled first | register reads only, allow-listed | no desktop is promised (see 0b); IONDRV untouched; a hang comes from a gated-block read and is a bug of our allow-list. Before Q6 it would run on the known-good's installation: Decision 6's exposure and conditions apply; power-cycle to the USB |
| 2 | **Adopt the GOP framebuffer:** publish one `IOFramebuffer` over the existing scanout, one mode, software compositor (T-0002). No mode set. IONDRV is kept off as in Decision 1, never by a static property. WindowServer may store settings for the new framebuffer on the installation's data volume, so this rung runs only on the test installation (Q6) | no | power-cycle to the USB (settings on the test volume stay there) |
| 3 | Software cursor, gamma as no-op. **No VBL** (see Decision 7): how WindowServer behaves without one is to be measured | no | as 2 |
| 4 | Full EDID through AUX/DDC (first writes: AUX/I2C engines only) | yes, AUX block | link and scanout unchanged |
| 5 | Same-timing mode set (re-program the current mode, then go back), one resolution change at 60 Hz SDR | yes, OTG/plane/PHY | auto-revert, below |
| 6 | Link training modes, SDR up to 120 Hz, then 1440p@240 DSC | yes | auto-revert |
| 7 | HDR10 twin, VRR twin, HDMI TMDS, HDMI FRL; EDR metadata through the IOPresentment/AGDC path (Decision 3) | yes | auto-revert; HDMI HDR@240 is off by default |
| 8 | VBL and HPD interrupts, hot-plug, second output, sleep/wake ×3, firmware upload | yes | power-cycle |
| 9 | Accelerator (separate ADR) | - | - |

**Where the ladder stands (2026-12-10).** Rung 0 runs in CI. Rung 0b passed (T-0011). Rung 1 passed as 1A (T-0010, known-good installation, next to VermilionBoot) and 1B (T-0012, bench). Rung 1C (T-0014, PR #55) is rung 1 again with a gated second personality to answer Q7a: 1C-a passed on 2026-12-06, **1C-b has not been booted**. Rung 2 needs the 13 items of TEST-INSTALL-CHECKLIST §6, Decision 1 first, and open questions R1 to R3 below.

**Safe first rungs.** Rungs 0 to 3 write no GPU register. Rung 1 reads only the registry, ACPI and boot-console data (no BAR access in 1A to 1C); rungs 2 and 3 publish over the scanout the GOP already set up. Each runs on the test installation (rung 1A excepted, as above), with one change per boot and the USB known-good one F8 away.

**Prior art for the ladder** ([P], RedNavi's ladder docs, study-only): one opt-in boot-arg per rung; an NVRAM breadcrumb with the last step before a hang; narrow DCN register dumps. We use the first only for rung 1 (the end state is gated by the EFI property, below) and the third as a rule (Decision 8). The breadcrumb would need NVRAM writes from macOS, which the candidate EFI blocks with `DisableVariableWrite` (Decision 6) [I]; our hang evidence is the write recorder's kernel-log lines instead (Decision 8).

**Where the rungs run.** Before Q6 only rung 0 runs freely. Rung 1 is EFI-injected only (nothing in `/Library/Extensions`), so it installs nothing, but it has the exposure described in Decision 6 and waits for that agreement and the read-through of the daemon, or for Q6. Rung 0b runs on the test installation. Rungs 2 and up are also blocked on Decision 1 and run on the test installation.

**Auto-revert (test-only, rungs 5 to 7).** Before a mode set the driver saves the current register state. It then waits 15 s for a confirmation and otherwise applies the saved state. The confirmation can't depend on the screen. `efi-and-boot.md` says there is no SSH or second machine, so this needs the owner's choice; **not decided**, options and recommendation under "Owner decision points" (point C). The absence of a confirmation always means revert. Both this timer and the boot-arg gate below are test-only: they get a feature flag and a removal issue under rule 2 when they are written. The revert uses the same write path as the mode set, so it can fail too; then a power-cycle is the answer, and the rung is failed.

**Boot-arg gate.** Safe only because `boot-args` is in `NVRAM/Delete`. That holds in the Ryzentosh-EFI repository's config; the USB copy has not been checked (precondition for the Orchestrator). It is for rung 1 only (checked in `probe`; a boot-arg can't be an `IOPropertyMatch` on the PCI device): the end state has empty boot-args, and (b) and (c) are gated by the EFI property alone.

Rules: one change per boot; a rung is passed only with a boot report and an owner statement; a failed rung stops the ladder until the evidence is in the PR; rungs 4+ need a Fable-reviewed register-write list first. Nothing is ever written to the ESP by the driver.

## Open questions from the bench RE that couldn't run (2026-12-10)

The read-only RE planned for ownback/Ryzentosh#41 could not run: the bench timed out on 2026-12-10, the KDK GPU kexts and the shared cache are not on the Dell, and Apple's update server returned no assets for 25G241. Nothing in the 25G241 GPU binaries was newly disassembled. Each item stays open and blocks the rung named; the rung numbers are this ADR's ladder (Decision 9). All of it is read-only (`nm -m`, `tools/re/kext_superclass.py`, `ipsw kernel cpp` on a **copy** of the system KC, `ioreg`, `log stream`).

| # | Open question | How to answer it | Blocks |
|---|---|---|---|
| R1 | `IOFramebuffer` vtable order on 25G241 (our overrides must land in the right slots) | `ipsw kernel cpp` on a copy of `SystemKernelExtensions.kc` | rung 2 |
| R2 | How WindowServer finds a framebuffer that registers after its first scan (Decision 5) | `nm -m` and disassembly of CoreDisplay/SkyLight for the discovery path; the rung-2 boot measures it | rung 2 |
| R3 | Does CoreDisplay classify a GPU by a framebuffer class name containing "AMD" ([P] RedNavi)? Decides the class name (Decision 2) | CoreDisplay strings and the code that reads the class name | rung 2 |
| R4 | SkyLight's compositor choice: RB-0004a [V] shows it once per WindowServer launch; [P] RedNavi says "once, at first use". Open: whether a Metal device that appears after the choice is ever picked up without a restart | SkyLight disassembly around `WSSystemCanCompositeWithMetal` | rung 9 |
| R5 | `extSetProperties` → `doSetDetailedTimings` → `setDetailedTimings` on the KDK binary ([S] today), and whether the write-back reaches the driver at the first `open()` | `nm -m` on KDK IOGraphicsFamily, then the call site | rung 5 |
| R6 | "Unable to acquire map": what IOPresentment needs from the kernel, and the AGDC user client; superclasses of AppleGraphicsDeviceControl and AMDSupport (Decision 3, EDR) | `nm -m` on IOPresentment; `kext_superclass.py` on AGDC and AMDSupport | rung 7 |
| R7 | `connectChangeInterrupt`/`processConnectChange` in the 25G241 binary ([S] today), and what really happens on an unplug and replug (Decision 7) | `nm -m` on KDK IOGraphicsFamily; `ioreg -lw0 -c IOFramebuffer` and `log stream` (GPUWrangler, CoreDisplay) across a cable replug | rung 8 |
| R8 | Is there an IOMobileFramebuffer image in the x86_64 shared cache? (unverified, not shown absent) | list the cache's images | nothing |

Also open, outside the bench list: how the VRR timing range reaches CoreDisplay (Decision 3; blocks rung 7's VRR twin); whether HDR10 modes send CTA-861.3 (rung 7); [P] RedNavi's claim that terminating the boot framebuffer through `IOFramebuffer::terminate` panics (`kern_fb.cpp:159-199`), relevant only if a design ever removes IONDRV after it attached (none does: Decision 1 keeps IONDRV off by matching). IOGraphics-600 needs an `upstreams.yaml` entry in the control plane (APSL-2.0, study-only).

## Options considered and rejected

- **DriverKit:** no graphics family (RB-0004a); kernel kext only.
- **Reuse IONDRVFramebuffer or IOBootFramebuffer:** single mode, no mode set, no VRR/HDR. Fine as the current desktop and as the baseline to fall back to.
- **Copying or shipping IOGraphicsFamily:** Apple-owned, and it would duplicate the classes.
- **Building custom boot/system KCs on disk** (`kmutil create`): breaks the sealed system volume; forbidden by the pipeline rules.
- **Patching or resolving private symbols in the running kernel (Lilu-style):** a workaround and a parity violation. This is also what option (a) of the earlier version amounted to (Decision 1).
- **IONDRV as a host for our driver:** `AAPL,iokit-ndrv` is a marker that IONDRV sets on the device, not a hook [V, KDK].
- **Vermilion's approach of replaying recorded register sequences per mode:** not clean, not general; we derive registers from modes and use captures only as tests.

## Owner decision points

**Open decisions (2026-12-10).** Three points need the owner. Each has its options and a recommendation; the owner decides.

**A. Decision 1: (b) or (c).** Not asked yet: it stays open until Q7a and Q7b are answered.
- (b) One kext in the auxiliary KC (`/Library/Extensions`), matched on the GPU by score above IONDRV's 20000, gated by the EFI property in its personality. Smaller: no EFI core, no hand-back, no timeout.
- (c) An early core in the EFI (boot KC) that holds the `IOFramebuffer` category, plus a framebuffer adapter in the auxiliary KC; the core gives the device back with `kIOServiceTerminateWithRematch` if the adapter never comes. Two parts of it are shown by the known-good, the rest isn't.
- What decides it: **Q7a** (is the `DeviceProperties` gate on the nub when matching runs) comes from rung 1C-b (PR #55, not booted). **Q7b** (does an aux personality beat IONDRV by score) needs the Q7 probe kext approved in the test installation's aux KC (TEST-INSTALL-CHECKLIST §6 item 7), so it waits for the **approval question** (Q4): may our unsigned, reviewed probe kext be approved once, on the test installation only?
- **Recommendation:** answer the approval question first, with "yes, on the test installation only, for the reviewed Q7 probe". Then choose **(b) if Q7a and Q7b both say yes**, and **(c) if Q7b says no**. If Q7a says the property arrives late, both options lose their gate as written, and this ADR comes back for review before anything is chosen. The Q4 row leaves open whether System Settings can approve an unsigned kext at all; if it can't, Q7b has no route as planned, and Decision 1 needs another way to answer it and comes back for review.

**B. Firmware: source and delivery.** Needed by rung 8 at the latest (Decision 4); nothing before rung 5 needs it.
- Source: (i) Ryzentosh-POST downloads the files from linux-firmware on kernel.org and checks name, size and SHA-256 against a list in our repo; (ii) the user supplies the files, checked against the same list. In both cases no blob is in our repo or release.
- Delivery to the kernel, all unverified on 25G241: (d1) `OSKextRequestResource` (exported, RB-0007; whether it works under kernelmanagerd is not known). It reads a resource from a kext bundle on disk [I, from xnu's documentation], so the files sit either in our driver's bundle, which changes the approved kext and rebuilds the auxiliary KC, or (d1') in a separate data-only bundle, if the request can name one (not known). (d2) A root-only user client fed by a helper, which needs a justification under rule 2 if it runs at boot. Which delivery works depends on Decision 1.
- **Recommendation:** choose the source now: **(i), with (ii) as the offline fallback** against the same allow-list. The licence terms of the linux-firmware AMD files are to be read before POST ships the download [I]. Leave delivery until Decision 1 is made, then check (d1)/(d1') read-only on the bench first, and use (d2) only if neither works.

**C. Auto-revert for rungs 5 to 7.** Before each test mode set the driver saves the register state, waits 15 s for a confirmation, and otherwise restores it; no confirmation always means revert (Decision 9). The open point is the confirmation channel.
- (c1) **No channel:** always revert after N seconds. The evidence (write recorder, the mode reached, timestamps) is persisted to disk before the revert, and the owner reports what the screen showed. A mode can't stay set, so long tests (VRR, HDR) need a later option.
- (c2) **Blind keyboard confirmation:** a test-only helper takes a fixed key sequence the owner types without seeing the screen and tells the driver through a root-only user client. It needs a login that works blind, and a feature flag plus a removal issue under rule 2.
- (c3) **ssh confirmation from the Dell.** **Conflict for the owner:** `efi-and-boot.md` (failure handling) says there is no serial console, SSH or second machine, while the dev bench is reached over ssh from the Dell for read-only steps (STATE, "Dev bench"). Whether ssh may count as a confirmation channel is the owner's call; this ADR doesn't settle it.
- **Recommendation:** start rung 5 with **(c1)**: it needs no channel and its failure mode is the safe one. Decide between (c3) and (c2) before rungs 6 and 7, which need a mode to stay set; that choice depends on how the owner settles the ssh conflict.

**Answered earlier** (kept for the record):
- **Test installation (Q6):** planned by the EFI Lead (EFI PR #22, 2026-12-04) and in use as the dev bench since 2026-12-06.
- **VRR floor: 48 Hz as the display says** (2026-12-04, as a Mac would). The alternatives were 60 Hz without touching the EDID, or an EDID copy with 60.
- **HDMI HDR@240 off by default** until a capture shows a picture (confirmed 2026-12-04). Over HDMI the driver also doesn't offer HDR that would need FRL faster than 6G x3.

**Optional ask, unchanged:** look once at Recovery through the USB known-good (Q1). If the screen stays dark, hold the power button. Don't try Safe Mode (expected dark too, and it tells us nothing more) and don't use Reset NVRAM.

Not yet: any change to `/Library/Extensions` or the auxiliary KC, and any `DeviceProperties` entry other than rung 1C-b's reviewed gate on the dev bench.

## Consequences

- EFI-END-STATE's RyzentoshGPU row stays provisional until Decision 1 is made.
- INTERFACES.md gets a "published interface" section once the nub/interface between core and adapter exists (c).
- M1.2 (parser, planner, mode variants, packets, VBIOS tables) stays valid for every option; PRs #18 and #24 to #27 don't depend on Decision 1.
- EDR parity needs an IOPresentment/AGDC path (Decision 3), which widens ownback/Ryzentosh#45 and #52 beyond the framebuffer.

## Open questions

- Decision 1, Q1 to Q7 (Q7a and Q7b open); why Vermilion's kext sometimes does not load; what `enableHDMIFRL` gates.
- R1 to R8 (bench RE that couldn't run on 2026-12-10, with the rung each blocks) and the other items listed with them.
- Whether CoreDisplay accepts our 30-bit/HDR twins on a display it already knows (display identity).
- EDR headroom source; brightness control (DDC/CI) routing.
- The IP discovery source for rung 1; firmware sequence; IH/HPD; MST (not planned). FRL rates: PR #26. VBIOS objects: PR #27.
- Who owns the display sleep/wake vs the SMU power state in ADR-0005 option B.

## Review record

**First pass (claude-fable-5-2 / high, at 17b7925 plus fe9c637): "not yet".** Blocking: G2 not inert; option (a) not possible and not what G1 tested; boots without the auxiliary KC missing. All three are fixed by withdrawing (a), G1 and G2 and rewriting Decision 1. Should-fix items applied: rung 1 sources, rung 2 by score, rung 3 without polled VBL, defined auto-revert, boot-arg precondition, marks downgraded to [I], the FRL switch, the VRR floor options. The reviewer re-verified the kernel-collection lists, OpenCore's dependency rule, the IONDRV and AMD personalities, the CoreDisplay rules, and about 30 RB-0006 numbers.

**Second pass (claude-fable-5-2 / high, at c3ba106, 2026-12-01): "not yet".** Two fact errors, both fixed: "marked loadable" isn't when the auxiliary KC becomes available (it's Vermilion's `kmutil load`, B1); option (b) rested on an inference the cited source contradicts, and is now redefined by score (B2). The should-fix and nit items are applied (replacement rule, (c)'s wording and hand-back conditions, IONDRV never observed, `phxboot` loads the auxiliary kext, owner points, VRR floor, auto-revert channel, firmware delivery, ladder scope, gate in the personality). The live facts about the known-good (squat boot, RB-0007 §6) were added after that pass.

**Third pass (claude-fable-5-2 / high, at e9694c0, 2026-12-01): "not yet".** Two blockers, both fixed: a leftover of B1 in Decision 5, and Reset NVRAM described as a way back (their rule forbids it, it can't be undone from macOS, and the cited Recovery use was before the variable existed). Should-fix and nit items applied: owner point 1 narrowed to Recovery, rung 0b moved to the test installation, one gate per case, "two parts of option (c)", publisher of `PhxDisplay`, the off switch, rung 1's match category, the plain words, references. The author re-read the cited Vermilion notes, the daemon log line and the xnu passages before applying. B2 of the second pass was confirmed fixed; the six boots' times were re-measured by the reviewer and agree.

**Fourth pass (claude-fable-5-2 / high, at 550b3ce, 2026-12-01): "ready after small fixes".** No blocker; all 15 items of the third pass fixed. Eight should-fix and five nit wordings, applied as proposed after the author read the cited script lines: rung 1's conditions in one form, what the daemon does without VermilionBoot, the Safe Mode reason, the failure outcomes, Q2, the gate property's timing (Q7), what the test installation takes. Fit to go to the owner as "Decision 1 is not ready, two asks, three independent decisions".

**Fifth pass (claude-fable-5-2 / high, at 64a6fde, 2026-12-01): "ready for 64a6fde"**, meaning fit to be shown to the owner with that status. Its five optional additions (the daemon's pre-start hook, the [O] legend, three wordings) are applied after it; the reviewer said they need no further check.

**Amendment of 2026-12-10 (claude-opus-5-5, Developer for PR #19): not reviewed.** Rebased on main; RE findings of ownback/Ryzentosh#41 folded into Decisions 2, 3, 5, 7, 8 and 9 with their tags ([S] and [P] added to the legend); open questions R1 to R8 with the rung each blocks; one owner-decision section (A: Decision 1, B: firmware, C: auto-revert). The claude-fable-5-2 pass is pending; until it passes, nothing added on this date is more than proposed text.
