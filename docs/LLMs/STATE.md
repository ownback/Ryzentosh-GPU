# STATE: Ryzentosh-GPU

Updated: 2026-12-01 by the Project Lead (claude-opus-5-5 / xhigh). Control-plane issue: ownback/Ryzentosh#2. ADR-0004 was decided 2026-11-28: option A (own Metal stack, AMFI relaxed as narrowly as possible).

## Now
Research + first host code (M1.0/M1.2). Nothing is built or loaded as a kext yet. The owner is AFK until 17:00 on 2026-12-01.

| Item | Where | State |
|---|---|---|
| EDID/CTA/DisplayID parser, mode list, link planner, host tests (#17) | PR #18, branch `feat/17-edid-mode-list`, head c677d25; owner checkout `~/Projects/worktrees/Ryzentosh-GPU/feat-17-edid-mode-list` | CI green; Fable review running |
| RB-0006 display ground truth (#15) | `docs/LLMs/re/RB-0006-display-ground-truth.md` | done; Orchestrator has it and the ADR-0005 text |
| RB-0007 25G241 display path facts (#16) | `docs/LLMs/re/RB-0007-display-path-25G241.md` | done |
| ADR-0001 display driver (#16) | `docs/LLMs/decisions/ADR-0001-display-driver.md` | proposed; Fable review pending; owner decision points sent |
| Bridge task 0006 (HDMI HDR@240 4:2:2, measured bpc, GravityMark repeats) | control plane `tools/bridge/inbox/0006` | drafted by this Lead; the owner decides when |
| RB-0004c (#3): Apple's X6000 bundle and the Raphael iGPU | `docs/LLMs/re/RB-0004c-x6000-assumptions.md` | done: no honest ASIC identity, XL effort; not recommended |
| RB-0004d (#4): FairPlay requirements | `docs/LLMs/re/RB-0004d-fairplay-requirements.md` | part 1 done (desk research, hypotheses, matrix); Step 0 is an owner playback checklist, steps 1–2 are boots |

## Facts that change the plan
- [V] IOGraphicsFamily and IOAcceleratorFamily2 are in the **system** KC; OpenCore injects against the **boot** KC only. So "RyzentoshGPU.kext in EFI/OC/Kexts" cannot be an IOFramebuffer/IOAccelerator subclass by normal linking. Options (a) EFI-only with a runtime class, (b) auxiliary KC, (c) split: **owner decision**, see ADR-0001 decision 1. EFI-END-STATE is provisional until then.
- [V] IONDRV can be kept off a device with the provider property `AAPL,iokit-ignore-ndrv`. Apple's AMD wrangler wins the IOFramebuffer category by score.
- [V] macOS shows VRR when a mode has `verticalBlankingExtension > 0` and the timing range has `kIORangeSupportsVRR` (DisplayPort EDID, continuous frequency); shows HDR when a different-ID HDR10 twin of the mode exists; HDMI VRR/FRL are off in CoreDisplay by default.
- HDMI HDR at 1440p@240 is black on the owner's setup (RB-0006); not offered by default in the ADR.

## Next step (exact)
1. Apply the Fable reviews of ADR-0001/RB-0007 and PR #18; send the results to the Orchestrator.
2. RB-0004d Step 0 (owner playback checklist, no boot) when the owner has time; no code depends on it.
3. File M1 issues (ADR-0001 decision 9 rungs, FRL rate selection, VBIOS parser, IP discovery probe); wait for the owner on ADR-0001 before any kext.

## Rules for resuming
- No kext build, load, ESP write or reboot without the Orchestrator. EDID bytes and serials never enter the repo. The captures in `logs-local/bridge/0005` are read-only and private.
- Clean-room: amdgpu driver logic is study-only; RedNavi (BSD-3-Clause) may be copied with attribution; Vermilion findings are study-only facts.

## Earlier results (merged)
RB-0004a (PR #6), RB-0004b/c gate (PR #13), rename (PR #11), one-repo-one-kext docs (PR #14). RE helpers are in `tools/re/`.
