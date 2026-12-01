# Changelog

Format: [Keep a Changelog](https://keepachangelog.com/). Release stages: research → alpha → beta → stable.

## [Unreleased]
- HDMI FRL rate selection in the link planner, in integer arithmetic: it picks the FRL rate Linux used in all 60 captured HDMI rows (#21, 2026-12-01).
- Published modes for CoreDisplay: fixed, VRR, HDR10 and VRR+HDR10 variants with stable IDs, the timing range, and the code that fills Apple's two timing structures; host-tested and fuzzed (#20, 2026-12-01).
- EDID, CTA-861 and DisplayID parser, mode-list builder and link planner for the framebuffer component: kext-safe C++, host tests with fuzzing under ASan/UBSan, and the `edid-modes` tool (`make show`) that prints our modes, HDR and VRR capabilities next to the Linux ground truth (#17, 2026-12-01).
- Repository created from the Ryzentosh skeleton (2026-11-27).
- Renamed to Ryzentosh-GPU, with Ryzentosh-iGPU merged in: one RyzentoshGPU.kext for the RX 7900 XTX and the Raphael iGPU (2026-11-27).
- RB-0004b/c gate check: Apple's AMD stack has no gfx11 path, and the paravirt guest stack would need a full Metal implementation plus an AIR compiler as its host (`docs/LLMs/re/RB-0004bc-gate.md`, 2026-11-27).
- RB-0004a research findings, user-space and kernel halves: the Metal driver loading chain and library validation on 25G241 (`docs/LLMs/re/RB-0004a-metal-loading-chain.md`). Also adds RE helpers in `tools/re/` (including `kext_superclass.py` and `dsc_fix_copy.py`), TESTPLAN T-0001 to T-0003, and the Metal plugin contract in INTERFACES.md (2026-11-27).
