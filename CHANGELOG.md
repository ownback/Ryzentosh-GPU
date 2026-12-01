# Changelog

Format: [Keep a Changelog](https://keepachangelog.com/). Release stages: research → alpha → beta → stable.

## [Unreleased]
- ADR-0001 Decision 1 rewritten as not ready for a decision (option (a) and the probes G1/G2 withdrawn); RB-0004c, RB-0004d, RB-0006, RB-0007, RB-0008 and the FairPlay checklist corrected after independent review (2026-12-01).
- RB-0008: display paths stated by this machine's video BIOS images (2026-12-01).
- ADR-0001 (proposed): display driver shape, firmware, test ladder and the kernel-collection options; RB-0006 (Linux display ground truth) and RB-0007 (25G241 display facts) (2026-12-01).
- EDID, CTA-861 and DisplayID parser, mode-list builder and link planner for the framebuffer component: kext-safe C++, host tests with fuzzing under ASan/UBSan, and the `edid-modes` tool (`make show`) that prints our modes, HDR and VRR capabilities next to the Linux ground truth (#17, 2026-12-01).
- Repository created from the Ryzentosh skeleton (2026-11-27).
- Renamed to Ryzentosh-GPU, with Ryzentosh-iGPU merged in: one RyzentoshGPU.kext for the RX 7900 XTX and the Raphael iGPU (2026-11-27).
- RB-0004b/c gate check: Apple's AMD stack has no gfx11 path, and the paravirt guest stack would need a full Metal implementation plus an AIR compiler as its host (`docs/LLMs/re/RB-0004bc-gate.md`, 2026-11-27).
- RB-0004a research findings, user-space and kernel halves: the Metal driver loading chain and library validation on 25G241 (`docs/LLMs/re/RB-0004a-metal-loading-chain.md`). Also adds RE helpers in `tools/re/` (including `kext_superclass.py` and `dsc_fix_copy.py`), TESTPLAN T-0001 to T-0003, and the Metal plugin contract in INTERFACES.md (2026-11-27).
