# STATE: Ryzentosh-GPU

Updated: 2026-12-01 ~14:00 by the Project Lead (claude-opus-5-5 / xhigh). Control-plane issue: ownback/Ryzentosh#2. ADR-0004 was decided 2026-11-28: option A (own Metal stack, AMFI relaxed as narrowly as possible).

## Now
Research + first host code (M1.0/M1.2). Nothing is built or loaded as a kext yet. Orchestrator deadlines today: ADR status by 16:15, stop at 16:30 with everything pushed; a reboot around 17:00 is likely.

| Item | Where | State (2026-12-01) |
|---|---|---|
| EDID/CTA/DisplayID parser, mode list, link planner, host tests (#17) | PR #18, squash 2d3cb13 on main | **merged 2026-12-01**; #17 closed. Branch `feat/17-edid-mode-list` may be deleted: all four children are retargeted |
| RB-0006 display ground truth (#15), RB-0007 25G241 facts (#16) | `docs/LLMs/re/` | done; two rounds of review findings applied. RB-0007 §4 (auxiliary KC timing, six boots) and §6 (live known-good topology) are new |
| ADR-0001 display driver (#16), RB-0004c/d, RB-0008, FairPlay checklist | PR #19 (docs, draft), branch `research/m1-display-adr` | Fable: "**ready for 64a6fde**" = fit to be shown to the owner as "Decision 1 is not ready for a decision" (five passes). After it: the reviewer's five optional additions and a merge of main (9a0120f, not reviewed as a whole; its merge commit has no co-author line). Status sent to the Orchestrator 13:35. **#19 stays draft today: the owner sees it first** (Orchestrator) |
| PR #24 (#20) VRR/HDR10 variants, Apple timing structures, follow-ups of #18 | squash d0f3689 on main | **merged 2026-12-01**; #20 closed. `feat/20-timing-twins` may be deleted. Its mode IDs had a real defect (#28), fixed in #26 |
| PR #26 (#21, #28) FRL rate selection; mode IDs below IOGraphics' alias bit | squash fb5bcec on main | **merged 2026-12-01**; #21, #28 closed. Open from it: #29 (FRL rules no test pins), #30 (user-space handling of mode IDs, first-framebuffer checklist) |
| PR #25 (#22) HDR metadata packets | `feat/22-hdr-metadata`, base main, head d054cfc | 83 tests; 34 mutations, 33 killed, 1 equivalent. **Fable check of exactly this head running.** Don't push. Draft until "ready". Open contract: #31 (`kIOFBHDRMetaDataAttribute`) |
| PR #27 (part of #23) VBIOS path parser | `feat/23-vbios`, base main, head 0e32210 | same tree as 0b32abc in one commit; 58 tests. `ground_truth_vbios` re-run once at this head with the Orchestrator's OK: passes (that permission is used up). **CI has not run on this head** (no run was triggered by the force-push/retarget); check that it runs on the next rebase. After #25: rebase, Fable check |
| Bridge task 0006 (HDMI HDR@240 4:2:2, measured bpc, GravityMark repeats) | control plane `tools/bridge/inbox/0006` | drafted by this Lead; the owner decides when |

## Facts that change the plan
- [V] IOGraphicsFamily and IOAcceleratorFamily2 are in the **system** KC; OpenCore injects against the **boot** KC only. So a kext in `EFI/OC/Kexts` can't be an IOFramebuffer/IOAccelerator subclass by normal linking. Options (b) auxiliary KC, matched by score with the gate in the personality, and (c) split (EFI core + auxiliary-KC adapter) remain; (a) is withdrawn. Whether (b) beats IONDRV on the installed kernel is open (Q7). **No option is ready** (ADR-0001 Decision 1); EFI-END-STATE is provisional.
- [V] The live known-good shows two parts of (c): an EFI class holds the dGPU's IOFramebuffer category while NVRAM `phxfb-squat` is set, and its framebuffer comes from the auxiliary KC. Recovery/Safe Mode through it are probably dark today already [I]. **Reset NVRAM is not a way back and must not be recommended** (daemon log [V] and Vermilion's rule [O]: only Linux can set the variable again). Don't try Safe Mode through it. A change to the auxiliary KC can take the known-good's picture with it.
- [V] macOS shows VRR when a mode has `verticalBlankingExtension > 0` and the timing range has `kIORangeSupportsVRR` (DisplayPort EDID, continuous frequency); shows HDR when a different-ID HDR10 twin of the mode exists; HDMI VRR/FRL are off in CoreDisplay by default (what `enableHDMIFRL` gates is open).
- HDMI HDR at 1440p@240 is black on the owner's setup (RB-0006); not offered by default in the ADR.

## In flight (delegated Fable reviews, claude-fable-5-2 / high; they wake the Lead)
- (ADR-0001: none running, done.)
- #25 at d054cfc (title "Fable check of #25 at d054cfc").
If a child hit the usage limit, read it with `task_status`; it may resume by itself, otherwise start a new one with the same brief.

## Next step (exact)
1. ADR-0001: wait for the owner (17:00 list: optional Recovery look, allow a test installation, VRR floor, HDMI HDR@240, firmware source). Before #19 merges its head needs a check as a whole.
2. #25: when "ready for head d054cfc" and CI is green, paste the paragraph into the PR, `gh pr ready 25`, send the Orchestrator head + squash message (closes #22). **New rule (Orchestrator): every unverified question about a kernel-facing contract is settled or named in the merge request.**
3. Then #27, only after #25 is merged: `git rebase --onto origin/main 2d3cb13 feat/23-vbios` (one commit on 2d3cb13), base is main already. Conflicts expected in CHANGELOG, PROVENANCE, Makefile (union; the Makefile needs every `src/framebuffer/*` folder). Rebuild and run all tests (git doesn't see semantic conflicts). Run mutations without the captures before the check. Needs its own Fable "ready" on its final head, and a CI run (it has none on 0e32210).
4. FairPlay Step 0 (owner checklist): needs the owner. Reading anything under `.private` again needs a new OK.
5. Owner decisions that don't depend on Decision 1: VRR floor (48, 60, or EDID copy), HDMI HDR@240 off by default, firmware source. Asked of the owner: an optional look at Recovery via the known-good (Q1; no Safe Mode, no Reset NVRAM), a separate macOS installation for tests (Q6).
6. For the next bridge task: a read-only IP-discovery capture for #23 (not asked for yet).

## Blockers
- Anything that touches `/Library/Extensions`, the auxiliary KC or `DeviceProperties` waits for Decision 1 and Q6. The known-good is a "squat boot" and its picture depends on the auxiliary KC (RB-0007 §6). Its daemon also runs in candidate boots on that installation and its pre-start hook looks for staged files on every EFI partition (ADR Decision 6); today's candidates keep VermilionBoot and nothing is staged (Orchestrator, read-only check 2026-12-01).
- No feature PRs beyond #24 to #27 today (Orchestrator).

## Rules for resuming
- No kext build, load, ESP write or reboot without the Orchestrator. EDID bytes and serials never enter the repo. The captures in `logs-local/bridge/0005` are read-only and private.
- Clean-room: amdgpu driver logic is study-only; RedNavi (BSD-3-Clause) may be copied with attribution; Vermilion findings are study-only facts.

## Earlier results (merged)
RB-0004a (PR #6), RB-0004b/c gate (PR #13), rename (PR #11), one-repo-one-kext docs (PR #14). RE helpers are in `tools/re/`.
