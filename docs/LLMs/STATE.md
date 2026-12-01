# STATE: Ryzentosh-GPU

Updated: 2026-12-02 by the Project Lead (claude-opus-5-5 / xhigh). RB-0006, RB-0007, RB-0008, RB-0004c/d and ADR-0001 are on branch `research/m1-display-adr` (#19), not on main. Control-plane issue: ownback/Ryzentosh#2. ADR-0004 was decided 2026-11-28: option A (own Metal stack, AMFI relaxed as narrowly as possible).

## Now
Research + first host code (M1.0/M1.2/M1.3a). Nothing is built or loaded as a kext yet; ADR-0001 Decision 1 waits for the owner.

| Item | Where | State |
|---|---|---|
| CI on main | run 46657071279 (#27) | Attempt 1 had no runner: the job was never picked up (0 steps). No code was involved. Attempt 2 (2026-12-01): **success** |
| EDID/CTA/DisplayID parser, mode list, link planner, host tests (#17) | PR #18, squash 2d3cb13 on main | **merged 2026-12-01**; #17 closed |
| RB-0006 display ground truth (#15), RB-0007 25G241 facts (#16), ADR-0001, RB-0004c/d, RB-0008, FairPlay checklist | PR #19 (docs, draft, head 998e088), branch `research/m1-display-adr` (#19) | Fable: "**ready for 64a6fde**" = fit to be shown to the owner as "Decision 1 is not ready for a decision". Its head needs a check as a whole before a merge. **Stays draft: the owner sees it first** |
| PR #24 (#20) VRR/HDR10 variants, Apple timing structures, follow-ups of #18 | squash d0f3689 on main | **merged 2026-12-01**; #20 closed. `feat/20-timing-twins` may be deleted. Its mode IDs had a real defect (#28), fixed in #26 |
| PR #26 (#21, #28) FRL rate selection; mode IDs below IOGraphics' alias bit | squash fb5bcec on main | **merged 2026-12-01**; #21, #28 closed. Open from it: #29 (FRL rules no test pins), #30 (user-space handling of mode IDs, first-framebuffer checklist) |
| PR #25 (#22) HDR metadata packets | squash 16ba8d1 on main | **merged 2026-12-01**; #22 closed. `feat/22-hdr-metadata` may be deleted. Open contract: #31 |
| PR #27 (part of #23) VBIOS path parser, tests | squash 1bea4e7 on main | **merged 2026-12-01**; #23 stays open. Follow-ups: #32 |
| Bridge task 0006 (HDMI HDR@240 4:2:2, measured bpc, GravityMark repeats) | control plane `tools/bridge/inbox/0006` | drafted by this Lead; the owner decides when |

## ADR-0001 rung 1 (second GPU Lead, 2026-12-04, claude-opus-5-5)
Brief from the Root Orchestrator (thread a7693a13…): get rung 1 ready for a candidate boot; build and host checks only,
no load, no ESP, no reboot. Branch `ownback/adr-0001-rung1-readonly-probe`, draft PR (see the PR list).

| Item | Where | State |
|---|---|---|
| phxboot read-through (Decision 6) | `docs/LLMs/re/RB-0009-phxboot-readthrough.md` | **Rung 1 runs next to VermilionBoot** (variant A): the daemon's inputs (two boot-arg patterns, five ioreg checks, the PhxBringup user client) aren't touched, so the boot is a known-good boot plus our kext. Variant B (without VermilionBoot) is written down; it is where the Decision-6 exposure sits. Rung 1 A belongs on the known-good's installation, not the test installation (disk0s5) |
| Kext | `src/controller/`, `src/kext/`, `make kext` | `RyzentoshGPUIdentify`: own category, `-rgpuidentify` gate, `-rgpuoff` kill switch; IORegistry + VFCT (via the GPU's `IOACPIPlatformDevice`) + boot console; no hardware access. No BAR5 reads: register offsets need IP discovery or hard-coded bases, and the daemon gates blocks at run time. Removal issue #35 |
| Checks | `make test kextcheck analyze kext symbols kclink` | all pass; kclink: TestKextInject from OpenCore 1.0.8 (deployed) on a copy of the 25G241 boot KC, 305/305 imports resolved, none to 0 (negative control: a missing data import still says "injected - Success", so the 0-check matters). Binary identical from any path, no paths in it |
| Review | claude-fable-5-2 / high | At b87205b "ready after small fixes": 1 blocking (the 120-byte `reg` was refused by a 64-byte copy buffer, so the location would be lost), 4 should-fix, 6 nits; all applied in 30af8d2. Delta pass: **"ready for 30af8d2"** (this wording fix after it). Evidence is the ioreg dictionary: no unified-log event of any OpenCore-injected kext was found on this machine |
| EFI candidate | `docs/LLMs/RUNG1-CANDIDATE.md` | C′ tree (Ryzentosh-EFI d802e4f) + one `Kernel/Add` entry + ` -rgpuidentify`; `boot-args` is in `NVRAM/Delete` there. Expected log lines, pass P1-P6, fail paths |
| Kernel facts | INTERFACES.md "Rung 1 identification" | `getACPITableData` is protected on the platform expert, public on `IOACPIPlatformDevice` and returns a borrowed OSData; PCI property cells are little-endian; both vtable slots used match the KDK |

Next: the Orchestrator decides the candidate boot with the owner (any agreement is for variant A specifically, a
deviation from ADR-0001 Decision 6 as proposed); after the boot, record T-0010 here. The ESP-side preconditions are the
Orchestrator's to check when it mounts the ESP. Risks for the known-good: a panic loop has no automatic fallback since the internal EFI boots
first (the USB stick must be attached); the daemon's pre-start hook runs staged ESP files as root (check
`vermilion/flags/` and `run-once.sh` absent). Nothing changes on the installation.

## Follow-up issues (this Lead, from 2026-12-01 late, in this order)
### #29 FRL tests and hardening
Merged: PR #33, squash fca43ef. Every rule named in the issue and the ones its Fable check found next to them have a test; TMDS character rates are rounded up.

### #32 VBIOS assumptions and tests
PR on `fix/32-vbios-checks`: the tests, the differences decided from Apple's driver and Linux, PROVENANCE. INTERFACES "Firmware tables" has what was settled from the KDK and live. Left open in the issue: the fallback for a GPU without a VFCT entry, the iGPU's address, byte sum and mapping, the hardware side of lines and pins.

### #30 mode IDs in user space
After #32 (read-only RE).

### #31 HDR metadata contract
After #30 (read-only RE).

## Facts that change the plan
- [V] IOGraphicsFamily and IOAcceleratorFamily2 are in the **system** KC; OpenCore injects against the **boot** KC only. So a kext in `EFI/OC/Kexts` can't be an IOFramebuffer/IOAccelerator subclass by normal linking. Options (b) auxiliary KC, matched by score with the gate in the personality, and (c) split (EFI core + auxiliary-KC adapter) remain; (a) is withdrawn. Whether (b) beats IONDRV on the installed kernel is open (Q7). **No option is ready** (ADR-0001 Decision 1, #19); EFI-END-STATE is provisional.
- [V] The live known-good shows two parts of (c): an EFI class holds the dGPU's IOFramebuffer category while NVRAM `phxfb-squat` is set, and its framebuffer comes from the auxiliary KC. Recovery/Safe Mode through it are probably dark today already [I]. **Reset NVRAM is not a way back and must not be recommended** (daemon log [V] and Vermilion's rule [O]: only Linux can set the variable again). Don't try Safe Mode through it. A change to the auxiliary KC can take the known-good's picture with it.
- [V] macOS shows VRR when a mode has `verticalBlankingExtension > 0` and the timing range has `kIORangeSupportsVRR` (DisplayPort EDID, continuous frequency); shows HDR when a different-ID HDR10 twin of the mode exists; HDMI VRR/FRL are off in CoreDisplay by default (what `enableHDMIFRL` gates is open).
- HDMI HDR at 1440p@240 is black on the owner's setup (RB-0006); not offered by default in the ADR.

## In flight
- Nothing delegated.

## Next step (exact)
1. #29, #32, #30, #31 in that order, one small PR each, Fable review on each final head; the Orchestrator merges. Then stop and report. No kext, no ADR-0001 Decision 1, no new milestone.
2. ADR-0001 (#19): waits for the owner (list in #19's STATE: Recovery look, test installation, VRR floor, HDMI HDR@240, firmware source).
3. Rule (Orchestrator): every unverified question about a kernel-facing contract is settled or named in the PR. Privacy rule: no image bytes, table checksums or unit identity; a VBIOS build name is fine. Reading anything under `.private` needs a new OK.
4. For the next bridge task: a read-only IP-discovery capture for #23 (not asked for yet).

## Blockers
- Anything that touches `/Library/Extensions`, the auxiliary KC or `DeviceProperties` waits for Decision 1 and Q6. The known-good is a "squat boot" and its picture depends on the auxiliary KC (RB-0007 §6). Its daemon also runs in candidate boots on that installation and its pre-start hook looks for staged files on every EFI partition (ADR Decision 6); today's candidates keep VermilionBoot and nothing is staged (Orchestrator, read-only check 2026-12-01).

## Rules for resuming
- No kext build, load, ESP write or reboot without the Orchestrator. EDID bytes and serials never enter the repo. The captures in `logs-local/bridge/0005` are read-only and private.
- Clean-room: amdgpu driver logic is study-only; RedNavi (BSD-3-Clause) may be copied with attribution; Vermilion findings are study-only facts.

## Earlier results (merged)
RB-0004a (PR #6), RB-0004b/c gate (PR #13), rename (PR #11), one-repo-one-kext docs (PR #14). RE helpers are in `tools/re/`.
