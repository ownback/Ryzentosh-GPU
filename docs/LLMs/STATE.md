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
| RB-0004c (#3): Apple's X6000 bundle and the Raphael iGPU | `docs/LLMs/re/RB-0004c-x6000-assumptions.md` | draft, unreviewed: no honest ASIC identity, XL effort; not recommended |
| RB-0004d (#4): FairPlay requirements | `docs/LLMs/re/RB-0004d-fairplay-requirements.md` | draft, unreviewed; part 1 only (desk research). Step 0 checklist: `docs/Humans/FAIRPLAY_CHECK.md` |
| RB-0008 (#23): display paths in the VBIOS images | `docs/LLMs/re/RB-0008-vbios-display-paths.md` | draft, unreviewed; firmware statements only |
| PR #24 (#20) VRR/HDR10 variants, Apple timing structures | `feat/20-timing-twins`, base #18 | draft, unreviewed, tests pass |
| PR #25 (#22) HDR metadata packets | `feat/22-hdr-metadata`, base #18 | draft, unreviewed, tests pass |
| PR #26 (#21) FRL rate selection | `feat/21-frl-rate`, base #24 | draft, unreviewed; 60/60 captured HDMI rows match |
| PR #27 (part of #23) VBIOS path parser | `feat/23-vbios`, base #18 | draft, unreviewed; IP discovery half needs a capture |

## Facts that change the plan
- [V] IOGraphicsFamily and IOAcceleratorFamily2 are in the **system** KC; OpenCore injects against the **boot** KC only. So "RyzentoshGPU.kext in EFI/OC/Kexts" cannot be an IOFramebuffer/IOAccelerator subclass by normal linking. Options (a) EFI-only with a runtime class, (b) auxiliary KC, (c) split: **owner decision**, see ADR-0001 decision 1. EFI-END-STATE is provisional until then.
- [V] IONDRV can be kept off a device with the provider property `AAPL,iokit-ignore-ndrv`. Apple's AMD wrangler wins the IOFramebuffer category by score.
- [V] macOS shows VRR when a mode has `verticalBlankingExtension > 0` and the timing range has `kIORangeSupportsVRR` (DisplayPort EDID, continuous frequency); shows HDR when a different-ID HDR10 twin of the mode exists; HDMI VRR/FRL are off in CoreDisplay by default.
- HDMI HDR at 1440p@240 is black on the owner's setup (RB-0006); not offered by default in the ADR.

## Next step (exact)
1. Fable reviews (claude-fable-5-2): #18 and #19 are running (delegated tasks, they wake the Lead). Apply findings. Then one review for #24+#26 and one for #25+#27, then RB-0004c/d, RB-0008. **No new feature PRs today** (Orchestrator).
2. Merge order: #18, #24, #26, then #25 and #27 (both based on #18). #25, #26 and #27 each add a "Studied, nothing copied" table to `PROVENANCE.md`: join them when merging.
3. RB-0004d Step 0 (owner playback checklist, no boot) when the owner has time.
4. The owner's ADR-0001 decisions (kext location, G1/G2, VRR floor, HDMI HDR) before any kext.
5. For the next bridge task: a read-only IP-discovery capture for #23 (not asked for yet).

## Rules for resuming
- No kext build, load, ESP write or reboot without the Orchestrator. EDID bytes and serials never enter the repo. The captures in `logs-local/bridge/0005` are read-only and private.
- Clean-room: amdgpu driver logic is study-only; RedNavi (BSD-3-Clause) may be copied with attribution; Vermilion findings are study-only facts.

## Earlier results (merged)
RB-0004a (PR #6), RB-0004b/c gate (PR #13), rename (PR #11), one-repo-one-kext docs (PR #14). RE helpers are in `tools/re/`.
