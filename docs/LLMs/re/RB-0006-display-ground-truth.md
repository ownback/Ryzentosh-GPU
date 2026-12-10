# RB-0006: display ground truth from bridge 0005 (modes, links, HDR, VRR)

Status: done 2026-12-01. Issue ownback/Ryzentosh-GPU#15. Input for ADR-0001 (display driver, #16) and the control plane's ADR-0005.

**Source:** the owner's Linux captures of 2026-11-29 to 2026-12-01, in the control plane's `logs-local/bridge/0005-display-outputs/` (private; never committed). Paths below are relative to that folder: `A` = `A-dgpu-dp`, `B` = `B-dgpu-hdmi`, `C` = `C-igpu-hdmi`. System: Linux 7.2.15 (Omarchy, Hyprland), Display Core 3.2.384, Mesa 26.2.5.

**Evidence marks:**
- [M] measured: read from a register dump, debugfs, SCDC/DPCD or the DRM state at capture time.
- [O] the owner watched the monitor.
- [G] GPU-side only: the driver accepted the mode and the DRM state is right; nobody checked the picture.
- [I] inferred.

**Privacy:** no EDID bytes, serial numbers or host identifiers are in this file.

## 1. Headlines, checked against the files

| Claim | Verdict | Evidence |
|---|---|---|
| dGPU DP: everything works, incl. 1440p@240 HDR and VRR+HDR@240 | **Holds, with limits.** SDR rows are [G]; HDR rows are [M]+[O] ("hdr at flicker 3, no problems mentioned"). HDR brightness and VRR behaviour below 240 Hz were not checked | `A/matrix/RESULT.txt`, `owner.txt`, `matrix.csv` |
| DP 1440p@240 = HBR3 x4 + DSC, ODM 2:1 | **Holds** [M] | `A/modes-tested.csv`, `A/link-caps.txt`, `A/dtn-2560x1440@239.97.txt` |
| HDMI: SDR up to 1440p@240 (FRL 8G x4) | **Holds** [G] for SDR; same on dGPU and iGPU | `B`/`C` `matrix/matrix.csv` (`scdc31=0x04`) |
| HDMI: HDR up to 120 Hz | **Holds** [M]+[O] on both GPUs | `B`/`C` `matrix/RESULT.txt` |
| HDMI 1440p@240 HDR black, 5 of 5 | **Holds**: dGPU 2 of 2, iGPU 3 of 3 | `B`/`C` `matrix/RESULT.txt`, `B/matrix/direct-3.txt` |
| VRR+HDR@240 over HDMI unstable | **Holds**: dGPU washed out, unclear, HDR with flickers; iGPU black, then HDR with flickers | same |
| Cause of the black picture | **Not isolated.** Common to both GPUs: the cable, the monitor's HDMI input, and the Linux driver | section 5 |
| VRR 48–240 Hz | **Holds** [M] (EDID) | `A/link-caps.txt` `vrr_range`, EDIDs (local) |
| dGPU as boot GPU never suspends, 43.5 W mean | **Holds as far as it goes**: 120 samples. The raw CSV is lost; the mean is from the report, min 40 and max 46 W are from the recovered transcript | `benchmarks/REPORT.md`, `C/recovered-from-transcript.txt` |
| dGPU suspends 6.3–7.0 s after last use, first use ~0.65 s | **Holds**: 3 cycles, 7.0 / 6.3 / 6.3 s; first use 0.646–0.649 s cold against 0.049–0.057 s warm | `benchmarks/linux/gpu-final/sleep-wake.csv` |
| Watts while suspended | **Not measured** | - |
| iGPU display costs "up to 26 % Vulkan FPS" | **Correction needed**, section 6 | `benchmarks/REPORT.md` |

## 2. Modes

The mode list that Linux builds from each EDID is the reference. `A/modes.txt` has 12 modes, `B/modes.txt` has 31; the iGPU EDID is byte-identical to B's. Full timings are in those files. PR #18 rebuilds both lists from the EDIDs: 12/12, 31/31 and 31/31 match under Linux's own rules (its scope is one monitor; see the PR's "Limits of the evidence").

What shapes a correct list:
- The preferred timing of the DP EDID is 2560x1440 at 59.95 Hz (241.5 MHz) in the base block. The **240 Hz timing (1056.75 MHz) exists only in the DisplayID 1.2 Type I block**, on DP and on HDMI. A parser that stops at base+CTA loses it (that is what Vermilion's 256-of-384-byte copy does on macOS today).
- 3840x2160 modes exist only on HDMI. DP has no mode above 2560x1440.
- The monitor's own DP range descriptor has a quirk: H range 390–390 kHz. The HDMI EDID has an out-of-range index in the YCbCr 4:2:0 capability map.
- 48, 40 and 30 Hz are **not** valid fixed modes for VRR-floor testing: 48 Hz showed half a picture, 40/30 Hz black. That test was invalid and says nothing about the VRR floor.

## 3. DP link ground truth (dGPU, DP-3)

[M] Sink: DPCD 1.4 extended caps, HBR3 x4, TPS4, FEC (0xbf), MSA_TIMING_PAR_IGNORED set, HDCP 1.4 and 2.2, no LTTPR. DSC 1.2 decoder: slices 1/2/4/6/8, 340 MP/s per slice, max slice width 2560, 8/10/12 bpc, bpp step 1/16. (`A/link-caps.txt`, `notes.txt`)

| Mode | SDR link | HDR (10 bpc) link | Other |
|---|---|---|---|
| 2560x1440@239.97 | HBR3 x4 + DSC 16.0 bpp | same | ODM 2:1, 4 slices of 640, dispclk 537.5 MHz |
| 2560x1440@143.99, 120.00 | HBR2 x4 | HBR2 x4 (120 tested) | no DSC |
| 2560x1440@59.95 | HBR x4 | HBR x4 | |
| 1920x1080@120.00, 119.88 | HBR x4 | HBR2 x4 (120 tested) | |
| 1920x1080@60.00 | RBR x4 | RBR x4 | |
| 1280x1024@75.03 | RBR x4 | - | |
| 1024x768@60 | RBR x2 | - | |
| 800x600@60.32, 640x480@60/59.94 | RBR x1 | - | |

Sources: `A/modes-tested.csv`, `A/matrix/matrix.csv`.

Why 240 Hz needs DSC: FEC is on in every mode (also with HBR, HBR2), and its overhead (× 0.976) brings HBR3 x4 from 25.92 to 25.30 Gbit/s, while 2560x1440@240 8 bpc needs 25.36 Gbit/s. At 10 bpc it needs 31.7. [M for the link state; I for the arithmetic]

**Not measured:** the actual bits per component and the pixel encoding. `output_bpc` prints only "Maximum: 12" on this kernel and DCN 3.2 has no OPP/FMT section in its log, so "8 bpc / 10 bpc RGB 4:4:4" on DP is inferred from the request and from the bandwidth.

## 4. HDMI link ground truth (dGPU HDMI-A-1 and iGPU HDMI-A-2, same cable)

| Mode class | Link [M] |
|---|---|
| pixel clock ≤ 340 MHz | TMDS, no scrambling (SCDC 0x20 = 0x00) |
| 340–600 MHz (4K60/59.94, 1440p120/144) | TMDS with scrambling (0x20 = 0x03) |
| 1440p@240 SDR; 4K@120/119.88 SDR | FRL 8G x4 (0x31 = 0x04), 8 bpc RGB 4:4:4, no DSC |
| 1440p@120 HDR | FRL 6G x3 (0x31 = 0x02, 3 lanes), 10 bpc |
| 1080p@120 HDR | TMDS with scrambling (0x20 = 0x03) |
| 1440p@240 HDR | FRL 10G x4 requested (0x31 = 0x05), 10 bpc, no DSC; **black** |

- HDMI 240 Hz runs on one pipe, no ODM: dispclk 1075 MHz (4K120: 1228.6 MHz). `B/dtn-2560x1440@239.97.txt`.
- The sink's HF-VSDB: FRL up to 12G x4, TMDS 600 MHz, SCDC, VRR 48–240, **no DSC over HDMI**, no ALLM; deep colour 30/36.
- The `HPO Link: Training` text in the display log is meaningless: Linux prints "Active" only when `HDMI_LINK_TRAINING_ENABLE == 1`, and every working FRL row shows "Training" too. Don't use it as a signal.
- 4K120 at 8 bpc over 8G x4 is above the naive FRL payload (28.44 Gbit/s), so the FRL fit needs the resource-compression rules of the specification, not a simple rate sum. PR #18 does not pick an FRL rate yet.
- 12G x4 was never requested, and the cable is unproven at 10G (only that 10G x4 was requested and the lanes locked). Its label is unknown.
- SCDC error counters were unusable: constant values and a lane-3 validity bit that dropped.

## 5. The black 1440p@240 HDR on HDMI

[M] Same end state on both GPUs: FRL 10G x4, lanes locked (0x40 = 0x5e), HDR metadata and 10-bit format set, no DSC. [O] Black. Two facts limit the diagnosis: the same monitor reached HDR at 120 Hz over HDMI and HDR at 240 Hz over DP (DSC), so the HDR path itself is fine; and neither a different cable nor a lower-rate HDR timing at 240 Hz (YCbCr 4:2:2) was tried. The candidates are cable margin at 10G, the monitor's HDMI input, and Linux's FRL choice. **The driver must not assume any of them.** Follow-ups F1 and F2.

[I] Consequence for macOS: if our driver offers HDR@240 on HDMI from the EDID alone, the owner gets a black screen. Offer it only on a link that was proven in our own validation boot, never from the EDID alone, and have a safe fallback (no HDR twin above 120 Hz on HDMI by default). ADR-0001 owns that decision.

## 6. The iGPU path cost (corrected)

| Case | Runs | GravityMark Vulkan 1440p | GravityMark OpenGL |
|---|---|---|---|
| Rendered on the 7900 XTX, monitor on the iGPU HDMI | 3, median | 355.1 | 461.7 |
| Monitor on the 7900 XTX (HDMI) | 1 | 448.2 | 438.7 |

- The change from the first row to the second is +26 % Vulkan and −5 % GL. The loss of the iGPU path against the direct path is 355.1/448.2 = **20.8 % Vulkan**, not 26 %.
- **Unequal sample sizes (3 against 1), different sessions.** No significance claim is possible from this; treat the numbers as an order of magnitude. GL going down while Vulkan goes up is unexplained.
- [M] The iGPU was 92–95 % busy during those runs, and the dGPU 87–89 % busy in Vulkan, 82–84 % in Valley, ~98–100 % in GL and Heaven. So the copy is not always the limit.
- The `benchmarks/linux/NOTE.txt` line "1–2 runs each" is stale: the run logs and `runs.csv` hold 3 runs for the dGPU-through-iGPU GravityMark rows.

## 7. VRR

[M] `A/dtn-vrr.txt`, `A/dtn-hdrvrr.txt`, `B/dtn-vrr.txt`: in the OTG table `vmin` = `vmax` = 4423, 2943 and 4880 while `vtot` stays 1618 in all three dumps and `vmin_sel`=`vmax_sel`=1. In the non-VRR dumps (for example `dtn-2560x1440@239.97.txt`) `vmin` = `vmax` = `vtot` = 1618 with the same select bits, so what marks VRR here is `vmin` = `vmax` ≠ `vtot`. [I] that V_TOTAL is rewritten per frame: these are single snapshots. The line rate is 388.511 kHz (1056.75 MHz / 2720).

| Target | V_TOTAL | Extension over 1619 |
|---|---|---|
| 60 Hz floor (the owner's earlier wish; decided 48 Hz on 2026-12-04) | 6475 | 4856 |
| 48 Hz (EDID; the decided floor) | 8093 | 6474 |

- `B/dtn-hdrvrr.txt` shows vmin=vmax=1618, so that window ran without VRR. The label in `features-run1.txt` (`vrr=0`) is also wrong: it ran with VRR on. A mode change is needed for `vrr=1` to take effect.
- VRR behaviour below 240 Hz is not captured: no row samples low refresh, flicker or brightness.

## 8. HDR

- [M] EDID: PQ, BT.2020 RGB and YCC, desired peak 603.7 nits, frame average 276.8 nits, DC30/36.
- [M] Metadata blob sent by Linux for HDR: EOTF PQ, max luminance 603, MaxCLL 603, MaxFALL 276, colorspace BT2020_RGB (9), max bpc 10. Pixel format ARGB2101010 (HUBP format 0xa, swizzle mode 0x1f, DCC on; SDR uses 0x8 ARGB8888).
- [O] HDR on HDMI looked washed out on 11-29: iGPU with the monitor's HDR popup, dGPU without it (so whether that dGPU run entered HDR is unknown). The 2026-11-30/12-01 matrix rows at 60 and 120 Hz were judged HDR, without washed-out reports. Cause unknown; HDR brightness was never measured.

## 9. Identity and clocks useful to the driver

- dGPU at 03:00.0: 1002:744c rev c8, subsystem 1eae:7901. BAR0 32 GB, BAR2 256 MB (doorbell), BAR5 1 MB (registers), MSI. VBIOS 113-31XFSHBS1.L04. IP: GMC 11, IH 6, PSP 13, SMU 13, DCN 3.2, GFX 11, SDMA 6, VCN 4, MES 11. DMUB 0x07003300, SMC 78.135.0 (driver if 0x3d against firmware if 0x41), PSP SOS 0x00310036, PSP TMR 0x1300000. amdgpu uses BACO for runtime power management.
- iGPU at 0e:00.0: 1002:164e rev ca. GMC 10, GC 10.3, SDMA 5.2, PSP 13, SMU 13, DCN 3.1.5, VCN 3.0; DMUB 0x05003500, 512 MB carve-out, VBIOS 102-RAPHAEL-008, MALL not supported.
- iGPU connectors in Linux: HDMI-A-2 and **DP-4**. The board's USB-C display output is therefore likely DP-4 [I]; whether its DP version and lanes allow HBR3 x4 is unknown.
- dGPU mclk and idle power: 43.5 W mean as boot GPU with a 240 Hz display (mclk 456 MHz). Bridge 0004 headless idle: 10–14 W at mclk 96 MHz, ~37–38 W at 456 MHz.
- Firmware: the display path needs `dcn_3_2_0_dmcub`, `psp_13_0_0_{sos,ta}` and `smu_13_0_0` (the non-kicker file for this card), linux-firmware 20260916-1; hashes of the compressed files are in bridge 0003.

## 10. Gaps and follow-up captures

Ordered by value for the display driver. All are Linux-only; nothing here needs macOS.

| ID | Capture | Why | Effort for the owner |
|---|---|---|---|
| F1 | 1440p@240 HDR over HDMI with a certified Ultra High Speed (48G) cable | splits cable from monitor and driver | needs a cable, 10 min |
| F2 | 1440p@240 HDR over HDMI with `force_yuv422_output` (4:2:2 10-bit fits 25.36 Gbit/s, i.e. FRL 8G x4) | shows whether a rate below 10G avoids the black picture | 10 min |
| F3 | iGPU USB-C (DP-4) to the monitor's DP input, modes and HDR/VRR@240 | decides whether option B can keep HDR@240 | needs a USB-C to DP cable, 20 min |
| F4 | dGPU suspended power at the wall (meter) or through BACO telemetry | ADR-0005 decides on this number, which is missing | wall meter, 10 min |
| F5 | FRL and link register dump for SDR 240, HDR 120, HDR 240 | link training state instead of a log label | 15 min |
| F6 | VRR floor: real low-refresh content at 48 and 60 Hz, HDR brightness, whether washed-out HDR appears again | checks the decided 48 Hz floor (ADR-0001, 2026-12-04) on this panel | 15 min |
| F7 | GravityMark GL/Vulkan ≥ 3 runs with the monitor on the dGPU, same session as the iGPU runs | equal sample sizes | 20 min |

Recommended for **one** more Linux boot: F4, F2, F5, F6 (no purchase needed), plus F7 in the same session if the cable is on the dGPU. F1 and F3 need parts.

## 11. What the captures cannot tell us
- Anything about macOS.
- The real bpc/encoding on DP; brightness and gamma in HDR; anything picture-level on SDR rows.
- Sleep/wake, hot-plug, multi-monitor, HDCP.
- Whether Linux's own quirk handling masks an EDID defect that macOS would hit.
