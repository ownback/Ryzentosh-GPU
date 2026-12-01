# Changelog

Format: [Keep a Changelog](https://keepachangelog.com/). Release stages: research → alpha → beta → stable.

## [Unreleased]
- HDR metadata from macOS: nothing Apple ships in 25G241 was found sending `kIOFBHDRMetaDataAttribute`; CoreDisplay's only packet is Apple's EDR packet. Our framebuffer takes HDR static metadata from the EDID and will answer `'hdrm'` as Apple's driver does without reading the value (read-only RE of the KDK kexts and the shared cache, #31, 2026-12-04).
- Display defaults follow the owner's choices: `defaultPublishPolicy` keeps the display's own VRR floor and offers HDMI HDR10 twins up to 120 Hz and FRL 6G x3, so HDMI HDR above 120 Hz (1440p@240 among them) or above 6G x3 (4K60 and 4K120) stays off (#43, 2026-12-04).
- ADR-0001 rung 1A passed on hardware (2026-12-04): the identify kext ran next to the known-good stack, P1 to P6 pass; the console base's low bit is a kernel flag (#39) (`docs/LLMs/RUNG1-CANDIDATE.md`, T-0010).
- Test-installation checklist for ADR-0001: what the first boots on disk0s5 observe for rung 0b and Q1 to Q7, a read-only observation script, and what rung 2 needs before code starts (`docs/LLMs/TEST-INSTALL-CHECKLIST.md`, 2026-12-04).
- Mode IDs stay hashed and stable: CoreDisplay restores a saved display mode by matching its saved `IODisplayModeID` first (read-only RE of CoreDisplay and SkyLight on 25G241, #30, 2026-12-04).
- Video BIOS parser: a display path needs an encoder, a DDC record needs its full size and an entry in the GPIO table (all of it is searched, whatever its format revision), the speed record its full size, connector capabilities come from record 23 in table revision 4, table revisions have six bits, and HDMI type B is unknown: as in Apple's driver and Linux. Missing tests added (#32, 2026-12-02).
- TMDS character rates are rounded up in the link planner, so a clock half a hertz above a limit counts as above it (#33, 2026-12-02).
- ADR-0001 rung 1: RyzentoshGPU.kext with the test-only `RyzentoshGPUIdentify` (own match category, `-rgpuidentify` gate, `-rgpuoff` kill switch) that identifies the RX 7900 XTX from IORegistry, ACPI VFCT and boot-console data without touching the GPU; host tests; `make kext`, `make symbols`, `make kclink` (OpenCore's injector on a copy of the boot KC). RB-0009 reads the phxboot daemon through for a rung-1 boot; `docs/LLMs/RUNG1-CANDIDATE.md` describes the EFI candidate (2026-12-04).
- FRL planner: tests for the rules the check of #26 could break unnoticed (3G x3, depths, tri-byte rounding, compression savings, the blanking's own time) and for the TMDS limits; `freePublishedModeId` accepts any number (#29, 2026-12-02).
- Published mode IDs stay below 0x40000000: IOGraphics treats a higher ID as an alias and never calls the driver (#28, found by the check of #24). The planners refuse a depth of 0 bits, and the HDMI VRR minimum is read from 9 payload bytes on (both in #24) (2026-12-01).
- HDMI FRL rate selection in the link planner, in integer arithmetic: it picks the FRL rate Linux used in all 60 captured HDMI rows (#21, 2026-12-01).
- Published modes for CoreDisplay: fixed, VRR, HDR10 and VRR+HDR10 variants with stable IDs, the timing range, and the code that fills Apple's two timing structures; host-tested and fuzzed (#20, 2026-12-01).
- HDR static metadata: builder and parser for the HDMI DRM infoframe and the DisplayPort SDP, byte-identical to the payload KWin sent in bridge 0005 (#22, 2026-12-01).
- Video BIOS parser (connectors, transmitters, AUX/DDC lines, HPD pins, clocks) and the VFCT lookup, with synthetic tests and fuzzing (part of #23, 2026-12-01).
- EDID, CTA-861 and DisplayID parser, mode-list builder and link planner for the framebuffer component: kext-safe C++, host tests with fuzzing under ASan/UBSan, and the `edid-modes` tool (`make show`) that prints our modes, HDR and VRR capabilities next to the Linux ground truth (#17, 2026-12-01).
- RB-0008: display paths stated by this machine's video BIOS images (draft, 2026-12-01).
- ADR-0001 Decision 1 rewritten as not ready for a decision (option (a) and the probes G1/G2 withdrawn); RB-0004c, RB-0004d, RB-0006, RB-0007, RB-0008 and the FairPlay checklist corrected after independent review (2026-12-01).
- RB-0008: display paths stated by this machine's video BIOS images (2026-12-01).
- ADR-0001 (proposed): display driver shape, firmware, test ladder and the kernel-collection options; RB-0006 (Linux display ground truth) and RB-0007 (25G241 display facts) (2026-12-01).
- Repository created from the Ryzentosh skeleton (2026-11-27).
- Renamed to Ryzentosh-GPU, with Ryzentosh-iGPU merged in: one RyzentoshGPU.kext for the RX 7900 XTX and the Raphael iGPU (2026-11-27).
- RB-0004b/c gate check: Apple's AMD stack has no gfx11 path, and the paravirt guest stack would need a full Metal implementation plus an AIR compiler as its host (`docs/LLMs/re/RB-0004bc-gate.md`, 2026-11-27).
- RB-0004a research findings, user-space and kernel halves: the Metal driver loading chain and library validation on 25G241 (`docs/LLMs/re/RB-0004a-metal-loading-chain.md`). Also adds RE helpers in `tools/re/` (including `kext_superclass.py` and `dsc_fix_copy.py`), TESTPLAN T-0001 to T-0003, and the Metal plugin contract in INTERFACES.md (2026-11-27).
