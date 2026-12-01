# STATE: Ryzentosh-GPU

Updated: 2026-12-01 ~13:20 by the Project Lead (claude-opus-5-5 / xhigh). Control-plane issue: ownback/Ryzentosh#2. ADR-0004 was decided 2026-11-28: option A (own Metal stack, AMFI relaxed as narrowly as possible).

## Now
Research + first host code (M1.0/M1.2). Nothing is built or loaded as a kext yet. Orchestrator deadlines today: ADR status by 16:15, stop at 16:30 with everything pushed; a reboot around 17:00 is likely.

| Item | Where | State (2026-12-01) |
|---|---|---|
| EDID/CTA/DisplayID parser, mode list, link planner, host tests (#17) | PR #18, branch `feat/17-edid-mode-list`, head e887c38 | CI green, 49 tests. Fable: "ready" at 1f413f5; a delta check of 1f413f5..e887c38 is running (the Orchestrator merges only the reviewed head). Still draft |
| RB-0006 display ground truth (#15), RB-0007 25G241 facts (#16) | `docs/LLMs/re/` | done; two rounds of review findings applied. RB-0007 §5 (auxiliary KC timing, six boots) and §6 (live known-good topology) are new |
| ADR-0001 display driver (#16), RB-0004c/d, RB-0008, FairPlay checklist | PR #19 (docs), branch `research/m1-display-adr` | ADR: two Fable passes "not yet" (option (a), G1, G2 withdrawn; then two fact errors), both fixed in e9694c0; re-check 3 running. The conclusion is "Decision 1 is not ready". RB-0004c/d, RB-0008, FairPlay checklist: "ready after small fixes", applied |
| PR #24 (#20) VRR/HDR10 variants, Apple timing structures | `feat/20-timing-twins`, base #18, head ed464e4 | Fable "ready after small fixes", applied; CI green; 63 tests |
| PR #26 (#21) FRL rate selection | `feat/21-frl-rate`, base #24, head 9b9455a | Fable "ready after small fixes", applied; 65 tests; HDR over FRL capped at 6G x3; CI running |
| PR #25 (#22) HDR metadata packets | `feat/22-hdr-metadata`, base #18, head c60221a | Fable "ready after small fixes", applied; 55 tests |
| PR #27 (part of #23) VBIOS path parser | `feat/23-vbios`, base #18, head 0b32abc | Fable "ready after small fixes", applied; 58 tests, `ground_truth_vbios` skipped. **Not re-run against the private VFCT table since the fixes: ask the Orchestrator first** |
| Bridge task 0006 (HDMI HDR@240 4:2:2, measured bpc, GravityMark repeats) | control plane `tools/bridge/inbox/0006` | drafted by this Lead; the owner decides when |

## Facts that change the plan
- [V] IOGraphicsFamily and IOAcceleratorFamily2 are in the **system** KC; OpenCore injects against the **boot** KC only. So a kext in `EFI/OC/Kexts` can't be an IOFramebuffer/IOAccelerator subclass by normal linking. Options (b) auxiliary KC, matched by score with the gate in the personality, and (c) split (EFI core + auxiliary-KC adapter) remain; (a) is withdrawn. Whether (b) beats IONDRV on the installed kernel is open (Q7). **No option is ready** (ADR-0001 Decision 1); EFI-END-STATE is provisional.
- [V] The live known-good shows two parts of (c): an EFI class holds the dGPU's IOFramebuffer category while NVRAM `phxfb-squat` is set, and its framebuffer comes from the auxiliary KC. Recovery/Safe Mode through it are probably dark today already [I]. **Reset NVRAM is not a way back and must not be recommended** (daemon log [V] and Vermilion's rule [O]: only Linux can set the variable again). Don't try Safe Mode through it. A change to the auxiliary KC can take the known-good's picture with it.
- [V] macOS shows VRR when a mode has `verticalBlankingExtension > 0` and the timing range has `kIORangeSupportsVRR` (DisplayPort EDID, continuous frequency); shows HDR when a different-ID HDR10 twin of the mode exists; HDMI VRR/FRL are off in CoreDisplay by default (what `enableHDMIFRL` gates is open).
- HDMI HDR at 1440p@240 is black on the owner's setup (RB-0006); not offered by default in the ADR.

## In flight (delegated Fable reviews, claude-fable-5-2 / high; they wake the Lead)
- #18 delta 1f413f5..e887c38: task id ends in `d0e79664-cab3-409f-9a4a-75742b1e6ba3`.
- ADR-0001 re-check 3 (e9694c0): task id ends in `2e17be48-d169-4943-93af-28939abb1b45`.
If a child hit the usage limit, read it with `task_status`; it may resume by itself, otherwise start a new one with the same brief.

## Next step (exact)
1. #18 delta result: if "ready", put the one-paragraph check into PR #18's text, take it out of draft, then send the Orchestrator the squash message (no private data) and the rebase plan. It merges with `--match-head-commit e887c38`. A push to #18 after the check voids it.
2. ADR re-check 3: apply findings; send the Orchestrator the ADR status **by 16:15** either way. If it says "not yet" again: the owner gets "the design isn't ready for a decision yet" plus the independent items (VRR floor, HDMI HDR, firmware source).
3. Rebase plan after #18 is merged: each child onto `main` after its parent, with `git rebase --onto origin/main <the old base head> <branch>` and `gh pr edit --base main`: #24 (old base head e887c38), then #26 (old base head is #24's old head), then #25, then #27. Expected conflicts: `Makefile` SRCS, the PROVENANCE and CHANGELOG rows, tests/host/link_test.cpp in #26. Each needs its own Fable "ready" on the final head before the Orchestrator merges it.
4. RB-0008 ground truth (private VFCT) and the FairPlay Step 0 (owner checklist): need an OK or the owner.
5. Owner decisions that don't depend on Decision 1: VRR floor (48, 60, or EDID copy), HDMI HDR@240 off by default, firmware source. Asked of the owner: look at Recovery via the known-good (Q1), a separate macOS installation for tests (Q6).
6. For the next bridge task: a read-only IP-discovery capture for #23 (not asked for yet).

## Blockers
- Anything that touches `/Library/Extensions`, the auxiliary KC or `DeviceProperties` waits for Decision 1 and Q6. The known-good is a "squat boot" and its picture depends on the auxiliary KC (RB-0007 §6).
- No feature PRs beyond #24 to #27 today (Orchestrator).

## Rules for resuming
- No kext build, load, ESP write or reboot without the Orchestrator. EDID bytes and serials never enter the repo. The captures in `logs-local/bridge/0005` are read-only and private.
- Clean-room: amdgpu driver logic is study-only; RedNavi (BSD-3-Clause) may be copied with attribution; Vermilion findings are study-only facts.

## Earlier results (merged)
RB-0004a (PR #6), RB-0004b/c gate (PR #13), rename (PR #11), one-repo-one-kext docs (PR #14). RE helpers are in `tools/re/`.
