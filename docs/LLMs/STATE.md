# STATE: Ryzentosh-GPU

Updated: 2026-12-04 evening by the Project Lead (claude-opus-5-5 / xhigh). RB-0006, RB-0007, RB-0008, RB-0004c/d and ADR-0001 are on branch `research/m1-display-adr` (#19), not on main. Control-plane issue: ownback/Ryzentosh#2. ADR-0004 was decided 2026-11-28: option A (own Metal stack, AMFI relaxed as narrowly as possible).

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
no load, no ESP, no reboot. **Merged as #36 (squash 91cb670, 2026-12-04)**, after hosted CI on 60595c0 was green.

| Item | Where | State |
|---|---|---|
| phxboot read-through (Decision 6) | `docs/LLMs/re/RB-0009-phxboot-readthrough.md` | **Rung 1 runs next to VermilionBoot** (variant A): the daemon's inputs (two boot-arg patterns, five ioreg checks, the PhxBringup user client) aren't touched, so the boot is a known-good boot plus our kext. Variant B (without VermilionBoot) is written down; it is where the Decision-6 exposure sits. Rung 1 A belongs on the known-good's installation, not the test installation (disk0s5) |
| Kext | `src/controller/`, `src/kext/`, `make kext` | `RyzentoshGPUIdentify`: own category, `-rgpuidentify` gate, `-rgpuoff` kill switch; IORegistry + VFCT (via the GPU's `IOACPIPlatformDevice`) + boot console; no hardware access. No BAR5 reads: register offsets need IP discovery or hard-coded bases, and the daemon gates blocks at run time. Removal issue #35 |
| Checks | `make test kextcheck analyze kext symbols kclink` | all pass; kclink: TestKextInject from OpenCore 1.0.8 (deployed) on a copy of the 25G241 boot KC, 305/305 imports resolved, none to 0 (negative control: a missing data import still says "injected - Success", so the 0-check matters). Binary identical from any path, no paths in it |
| Review | claude-fable-5-2 / high | At b87205b "ready after small fixes": 1 blocking (the 120-byte `reg` was refused by a 64-byte copy buffer, so the location would be lost), 4 should-fix, 6 nits; all applied in 30af8d2. Delta pass: **"ready for 30af8d2"** (this wording fix after it). Evidence is the ioreg dictionary: no unified-log event of any OpenCore-injected kext was found on this machine |
| EFI candidate | `docs/LLMs/RUNG1-CANDIDATE.md` | C′ tree (Ryzentosh-EFI d802e4f) + one `Kernel/Add` entry + ` -rgpuidentify`; `boot-args` is in `NVRAM/Delete` there. Expected log lines, pass P1-P6, fail paths |
| Kernel facts | INTERFACES.md "Rung 1 identification" | `getACPITableData` is protected on the platform expert, public on `IOACPIPlatformDevice` and returns a borrowed OSData; PCI property cells are little-endian; both vtable slots used match the KDK |
| Test-installation checklist | `docs/LLMs/TEST-INSTALL-CHECKLIST.md`, merged as #38 (ec5c08b) | For the disk0s5 installation (Ryzentosh-EFI PR #22): what its first boots observe for rung 0b and Q1-Q7, a read-only observation script (a copy ran on the daily installation, 11 s, no errors), and the 13 items rung 2 needs before code starts. Q1/Q2 aren't answered there; Q4/Q5/Q7 get baselines; Q7 needs a proposed probe kext (two NULL-returning personalities, IONDRV still attaches). Lead's view: test boots by route (i) windows, kexts into the test aux KC only from inside that installation. No ADR text changed, so no Fable pass. **Orchestrator (2026-12-04): agreed;** route (i), kexts from inside, the reporter's ESP step read-only or skipped go into RB-TEST-INSTALL with the EFI Lead before the window. The Q7 probe is a later, separately reviewed PR, after rung 0b |
| **Rung 1A boot (T-0010)** | `docs/LLMs/RUNG1-CANDIDATE.md` "Result", PR on branch `ownback/rung1a-result` | **Passed** 2026-12-04 (boot 22:44:22, from internal, EFI PR #24; rolled back to C′ right after): P1 to P6 all pass, read from the ioreg dictionary (raw dump in the control plane's `logs-local/rung1a/`, not in git); no unified-log line, as expected. `getACPITableData("VFCT", 0)` works from a kext at boot-KC matching (#32's last "not done"). The console is the GOP framebuffer at offset 0 of BAR0, 2560×1440×32, row bytes 10240. **Finding #39:** the console base's bit 0 is the kernel's physical-address flag (KDK `initialize_screen`: `& ~3`), and our code publishes it as part of the address (`Offset` 1); fix with the next Identify code PR |

Next: rung 1 is done. Rung 1A's kext is not in the daily tree. Then the test-installation window (rung 0b, checklist
above; the Orchestrator folds route (i), kexts from inside the test installation and the reporter's ESP step into
RB-TEST-INSTALL first). Later: the Q7 probe as its own reviewed PR, after rung 0b; #39 with the next code PR that
touches Identify.

## Follow-up issues (this Lead, from 2026-12-01 late, in this order)
### #29 FRL tests and hardening
Merged: PR #33, squash fca43ef. Every rule named in the issue and the ones its Fable check found next to them have a test; TMDS character rates are rounded up.

### #32 VBIOS assumptions and tests
PR #34 (draft, `fix/32-vbios-checks`): the tests, the differences decided from Apple's driver and Linux, PROVENANCE. INTERFACES "Firmware tables" has what was settled from the KDK and live. Left open in the issue: the fallback for a GPU without a VFCT entry, the iGPU's address, byte sum and mapping, the hardware side of lines and pins.
- Fable (claude-fable-5-2/high) on b652057 (code = 42d79b7, CI run 46771203545 green; on b652057 CI 47357126540 green, "PR labels" 47357123077 `startup_failure`): **"ready after B1 and B2"**. The first attempt (2026-12-02 local) hit the weekly limit, the second (2026-12-04 ~15:40) was cut off by the reboot.
  - B1 fixed: a DDC id is looked up in the whole GPIO table (content revision 1, any format revision, no cap), as Linux and Apple's DC do; the copy holds 64 entries and `gpioTableEntries` says how many the table has.
  - B2 fixed: `ground_truth_vbios` checks `hasDdc`, `hasHpd` and both GPIO entries on the iGPU's paths too.
  - D1–D6 (INTERFACES "Firmware tables", this file) and the four surviving mutants (GPIO bits, format mask, 16-bit encoder/tag, line above 7) have fixes and tests.
  - Fable delta pass on 76794ae: **"ready"**, with non-blocking notes. Fixed after it: the GPIO table's content byte is compared whole, as in Linux and Apple's DC (it was masked to six bits); tests for a 300-entry table and encoder 0x0020; the ground truth prints counts.
  - Fable on a81d183: **"ready"**. `ground_truth_vbios` run once on a81d183 with the private VFCT dump from #27: **pass** (dGPU 4 paths, 21 GPIO entries; iGPU 2 paths, 10 GPIO entries).
  - After that (Orchestrator, from the rung-1 review): a table without an iGPU image (this boot: iGPU off in the BIOS) made the iGPU half fail as if the parser were wrong. It is now a skip with that reason. On this boot's live VFCT (read through a pipe, nothing stored): dGPU half passes, iGPU half skipped; the old form failed there. A pass on the dump and a skip on the live table are both expected.
- Keep #34's interfaces stable once reviewed: a second GPU Lead (rung 1 identification kext) uses the parser.

### After #34 is handed over, before #30 (owner, 2026-12-04, control-plane DECISIONS "GPU display choices")
- (a) Check main follows: VRR floor = the EDID's 48 Hz (`PublishPolicy.vrrFloorHz` 0 means the display's own minimum), and HDMI 240 Hz offers no HDR twin by default (`hdmiHdrMaxHz`, `hdmiHdrMaxFrl`). Note: there is no default policy object yet; a test per rule if something is missing.
- (b) Record the answers in ADR-0001 on `research/m1-display-adr` (#19, now this Lead's branch, stays draft): VRR floor 48 Hz as reported; HDMI HDR@240 off until a capture shows a picture; test installation: plan only, by the EFI Lead; firmware source still open.

### #30 mode IDs in user space
Read-only RE started 2026-12-04. Shared cache 25G241 extracted to a scratch directory (page 67726 again failed its hash; `dsc_fix_copy.py` on a copy, as in tools/re/README). CoreDisplay 24682CF5…, SkyLight 038F2E24…, IOKit 082C694E…. Found so far [V, not yet written up]:
- The old IOGraphicsLib mode code (`IOFBBuildModeList` 0x7ff80535f9e2, `_IOFBInstallMode` 0x7ff805362713, `IOFBInstallScaledMode`) is in CoreDisplay now; IOKit.framework has none of it.
- `IOFBBuildModeList` skips a driver mode ID of 0 (0x7ff805360386); no bit-31 test was seen in that loop yet.
- `_IOFBInstallMode` gives CoreDisplay's own modes IDs `0x80000000 | seed(+0xa4) + count` (0x7ff805362780..0x7ff80536279d); the seed steps by 0x1000 within 0x7000 per rebuild (0x7ff80535fb5f). So its IDs stay in Apple's reserved range, apart from ours.
- To do: the rest of the driver-mode loop (how the ID is keyed and stored), `build_mode_list_if_needed` (0x7ff8053e301f writes 0x40000000 at +0x2c), `SLDisplayModeGetIODisplayModeID`, whether WindowServer's display preferences store a mode ID; then hash vs small sequential IDs.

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
