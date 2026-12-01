# STATE: Ryzentosh-GPU

Updated: 2026-12-01 ~13:00 by the Project Lead (claude-opus-5-5 / xhigh). Control-plane issue: ownback/Ryzentosh#2. ADR-0004 was decided 2026-11-28: option A (own Metal stack, AMFI relaxed as narrowly as possible).

## Now
Research + first host code (M1.0/M1.2). Nothing is built or loaded as a kext yet.

| Item | Where | State (2026-12-01) |
|---|---|---|
| EDID/CTA/DisplayID parser, mode list, link planner, host tests (#17) | PR #18, branch `feat/17-edid-mode-list`, head 1f413f5 | CI green; Fable review "not yet", all findings applied; re-check running |
| RB-0006 display ground truth (#15), RB-0007 25G241 facts (#16) | `docs/LLMs/re/` | done; review findings applied |
| ADR-0001 display driver (#16), RB-0004c/d, RB-0008, FairPlay checklist | PR #19 (docs), branch `research/m1-display-adr` | Decision 1 rewritten as **not ready for a decision** (option (a), G1 and G2 withdrawn after the review); fresh Fable re-check running. RB-0004c/d, RB-0008 reviewed ("ready after small fixes"), fixes applied |
| PR #24 (#20) VRR/HDR10 variants, Apple timing structures | `feat/20-timing-twins`, base #18, head 56606bc | draft; Fable review running |
| PR #26 (#21) FRL rate selection | `feat/21-frl-rate`, base #24, head 273d918 | draft; Fable review running; 60/60 captured HDMI rows match |
| PR #25 (#22) HDR metadata packets | `feat/22-hdr-metadata`, base #18, head ffda79b | draft; Fable review running |
| PR #27 (part of #23) VBIOS path parser | `feat/23-vbios`, base #18, head 7ff8ef1 | draft; Fable review running; IP discovery half needs a capture |
| Bridge task 0006 (HDMI HDR@240 4:2:2, measured bpc, GravityMark repeats) | control plane `tools/bridge/inbox/0006` | drafted by this Lead; the owner decides when |

## Facts that change the plan
- [V] IOGraphicsFamily and IOAcceleratorFamily2 are in the **system** KC; OpenCore injects against the **boot** KC only. So a kext in `EFI/OC/Kexts` can't be an IOFramebuffer/IOAccelerator subclass by normal linking. Options (b) auxiliary KC and (c) split (EFI core + auxiliary-KC adapter) remain; (a) is withdrawn. **No option is ready** (ADR-0001 Decision 1); EFI-END-STATE is provisional.
- [V] The live known-good is (c)-shaped: an EFI class holds the dGPU's IOFramebuffer category while NVRAM `phxfb-squat` is set, its framebuffer comes from the auxiliary KC. Recovery/Safe Mode through it are probably dark then [I]; Reset NVRAM in the picker is the way back per Vermilion's notes [O]. A change to the auxiliary KC can take the known-good's picture with it.
- [V] macOS shows VRR when a mode has `verticalBlankingExtension > 0` and the timing range has `kIORangeSupportsVRR` (DisplayPort EDID, continuous frequency); shows HDR when a different-ID HDR10 twin of the mode exists; HDMI VRR/FRL are off in CoreDisplay by default (what `enableHDMIFRL` gates is open).
- HDMI HDR at 1440p@240 is black on the owner's setup (RB-0006); not offered by default in the ADR.

## Next step (exact)
1. Wait for the Fable results (ADR re-check; #18 delta + #24 + #26; #25 + #27); apply findings, push, report to the Orchestrator.
2. Merge order: #18, #24, #26, then #25 and #27 (both based on #18). #25, #26 and #27 each add a "Studied, nothing copied" table to `PROVENANCE.md`: join them when merging.
3. RB-0004d Step 0 (owner playback checklist, no boot) when the owner has time.
4. Owner decisions that don't depend on Decision 1: VRR floor, HDMI HDR@240 off by default, firmware source.
5. Q1 of the ADR (what Recovery via the known-good shows) and a separate macOS installation for tests (Q6) need the owner.
6. For the next bridge task: a read-only IP-discovery capture for #23 (not asked for yet).

## Rules for resuming
- No kext build, load, ESP write or reboot without the Orchestrator. EDID bytes and serials never enter the repo. The captures in `logs-local/bridge/0005` are read-only and private.
- Clean-room: amdgpu driver logic is study-only; RedNavi (BSD-3-Clause) may be copied with attribution; Vermilion findings are study-only facts.

## Earlier results (merged)
RB-0004a (PR #6), RB-0004b/c gate (PR #13), rename (PR #11), one-repo-one-kext docs (PR #14). RE helpers are in `tools/re/`.
