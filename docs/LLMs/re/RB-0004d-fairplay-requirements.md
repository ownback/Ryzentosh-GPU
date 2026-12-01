# RB-0004d: what AMFI relaxation breaks in FairPlay (part 1: what is known and the minimal test matrix)

Status: **part 1 done 2026-12-01** (desk research, no boot, no test). Issue ownback/Ryzentosh-GPU#4. Brief: control plane `docs/Research/briefs/RB-0004d-what-breaks-fairplay.md`. Part 2 needs the owner's playback checks and test boots.

**Rules for this file (ADR-0003, the brief):** it maps *requirements and behaviour*; it never describes how to bypass or weaken DRM, never reads or handles keys, certificates or device identity, and nothing here forges any of them. A path that needs Secure Enclave keys is recorded as "unavailable" and dropped (stop condition).

## 1. What is claimed, and by whom

| Claim | Source | Status |
|---|---|---|
| "AMFI relaxation (`amfi=0x80`) breaks FairPlay" | nullarc's docs (third-party, Phoenix hardware); repeated in the research snapshot and ADR-0004 | **Unmeasured here.** nullarc's combination also had `amfi_get_out_of_my_way=0x1` and `-amfipassbeta`, so it does not separate the variables |
| FairPlay needs a T2/SEP for some paths | RB-0003b row 12 (Ryzentosh-EFI): the SEP HDCP endpoint driver is in no x86_64 KC; MediaToolbox has a `hw.model` list equal to the Intel T2 set near the FairPlay 4K/HDR strings | [V] for the list and the KC; which path it gates is [I] |
| FairPlay needs HDCP from the GPU driver | RB-0003b row 12 | [I]; our display driver has no HDCP yet |
| AirPlay of DRM video fails with "device not supported" | owner test 2026-11-27 (COMPATIBILITY_MATRIX) | [O], one test, on MtkWirelessWifi; it was with today's relaxed stack |

## 2. The live state that could matter (read-only facts, 2026-12-01)

- `csr-active-config` 0x0A03; boot-args `-v keepsyms=1 debug=0x100 pci=0x8000000 amtk_awdl_offchan=0 ipc_control_port_options=0 phxdebug=1`; no `amfi=` argument today. AMFIPass and VermilionTrust are the live relaxations (RB-0004a §5).
- `fairplayd` (from CoreFP) and `fairplaydeviceidentityd` start on demand after login on the 2026-12-01 boot and were in "running" state; no error line from them appears in the default-level log of this boot (`log show`, only launch lines and xpc registration). **That proves only that the daemons launch, not that any key request succeeds.**
- No T2 (`system_profiler SPiBridgeDataType` is empty, no bridge). No SEP service (RB-0003f).
- [V] `codesign -dv`: `fairplayd` and `fairplaydeviceidentityd` carry a platform identifier (Apple platform binaries). The AMFI relaxations that exist affect *loading of third-party code into LV-enforced processes* (RB-0004a §2). Whether any such process takes part in FairPlay playback is the first thing to measure. [I] Playback processes that use the GPU decode path run in VTDecoderXPCService, WindowServer and the app; WindowServer is one of the six LV-enforced processes and loads the Metal bundle here.

## 3. Working hypotheses (to be separated by tests)

| H | Hypothesis | Predicts |
|---|---|---|
| H0 | FairPlay works today and is not affected by the relaxations (AMFI/AMFIPass) | audio and SD/HD work; 4K fails for T2/HDCP reasons |
| H1 | FairPlay is refused because a relaxed AMFI state is detected somewhere | differences appear with `amfi=` or AMFIPass removed |
| H2 | It is refused because the GPU path has no HDCP/hardware decode | fails on video, works on audio, independent of AMFI |
| H3 | It is refused because the SMBIOS says T2 and no T2 exists | fails regardless of AMFI and GPU |
| H4 | `debug=`, `-v`, csr bits or a loaded unsigned kext matter | differences when those are dropped one by one |

## 4. Test plan

### Step 0 (no boot, no change; the owner can do it in the current session)
Playback checklist, ~15 minutes, on the booted known-good system. Record for each line: plays / black / error text / no sound.
1. Apple Music: a FairPlay song from the subscription catalogue (audio).
2. TV app: an owned or subscribed movie, SD (Settings → Quality), then HD, then 4K if offered.
3. Safari: Apple TV+ in the browser, 30 s.
4. Safari: Netflix, the quality the site picks (Control-Option-Shift-D shows the resolution).
5. A non-DRM 4K H.264/HEVC file in QuickTime as a control (GPU decode path on its own).
6. FaceTime/Screen share is out of scope.
After the run: `log show --last 30m --predicate '(subsystem BEGINSWITH "com.apple.coremedia") OR (process == "VTDecoderXPCService")' --style compact`, redacted; keep the error strings and codes only. No credentials, account names or URLs are collected.

### Step 1 (one boot, X1 of RB-0004a: known-good minus VermilionTrust and AMFIPass)
AMFI intact as far as this setup allows, everything else unchanged; the whole Vermilion display stack would be gone, so this boot has no Metal (software compositor) and may fail for GPU decode reasons. It separates H1 from H2. Repeat Step 0.

### Step 2 (one boot, only if Step 1 differs from Step 0)
X1 plus one variable back: `VermilionTrust` only. This separates trust-cache relaxation from AMFIPass.

### Not planned
- Removing SIP bits or `-v`/`debug=` one by one: only if Steps 0–2 leave the result unexplained; each is one owner-assisted boot.
- Anything that touches keys, device identity or HDCP keys.

Total: 0–3 boots, all owner-assisted F8 (ADR-0006), batched with other EFI work.

## 5. Conditions a shipped Ryzentosh build would have to meet (from what is known; unmeasured)

| Condition | Status | Owner |
|---|---|---|
| AMFI relaxed only for our signed bundle, not for FairPlay processes | Ryzentosh-AMFI/GPU target (ADR-0004 A) | G-AMFI |
| HDCP on the display path, where a path needs it | not started; GPU driver has none | Ryzentosh-GPU |
| Hardware H.264/HEVC decode visible to VideoToolbox | RB-0003g | Ryzentosh-GPU M4 |
| SMBIOS and T2 story | ADR-0003; no forged identity | Ryzentosh-EFI |
| SEP-dependent paths | **unavailable** (stop condition) | - |

## 6. Limits
- Nothing here was tested. The Step 0 results decide whether H1 is worth boots at all.
- Absence of error lines in the default log is weak evidence: log levels and private data hide much.
