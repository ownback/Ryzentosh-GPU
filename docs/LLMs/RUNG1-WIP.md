# Rung 1 (ADR-0001) work in progress: where the Lead stopped

Saved 2026-12-04 before a reboot into Linux. Lead: claude-opus-5-5. Nothing is built yet; no code in this commit.
Base: main fca43ef. ADR-0001 lives on `research/m1-display-adr` (#19, 998e088).

## Step 1, daemon read-through (read fully, not yet written up as its own doc)
Read: `local.phxboot.plist`, `phxboot-navi31.sh` (all 1064 lines), `phxboot-pre.sh`, `phxctl/navi31_up.sh`,
`phxctl/bringup_navi31.sh` (head + grep). Nothing was run, no flag file touched.

Working answer: **rung 1 can run next to VermilionBoot (known-good stack unchanged)** if the rung-1 kext stays in its own
IOMatchCategory, publishes no IOFramebuffer and touches no registers. Then the daemon does exactly what it does in every
known-good boot. Its only inputs our kext could change:
- `kern.bootargs`: matched only for ` -phxhotplugoff ` and ` -phxdpwatchoff ` (lines 615/626/642). Our boot-arg must not be
  either; `rgpu*`-style names are safe.
- `ioreg` checks: `PhxFBSquatter`, any `IOFramebuffer` subclass (`class `), a `"phx-build"` property, `NMXAccel`, `PhxAMDFB`.
  A non-IOFramebuffer child with its own names changes none of them.
- `phxctl`/`mesboot` open only the `PhxBringup` service.
Still to write up: the full list of files, NVRAM variables (`phxfb-squat`, `phxfb-boot`), loginwindow keys
(`SHOWFULLNAME`, `autoLoginUser`, `didRunThisBoot`), WindowServer changes (one `killall -9`, `launchctl setenv`,
`debug.phxfb0_offer`, `com.apple.windowserver` v4 restore), the pre-hook's ESP mount and `vermilion/run-once.sh`, the
3-minute `shutdown -r +3` bring-up watchdog, and the variant without VermilionBoot (squat detection waits 60 s for an
IOFramebuffer; `nvstuck` removed; `wait_fb` 90 s; "PhxBringup not loaded" exit).

## Kernel facts found (for the kext)
- No `"ACPI Tables"` property on 25G241. `IOACPIPlatformExpert::getACPITableData("VFCT", 0)` (IOACPIFamily, boot KC) works:
  KDK `AppleACPIPlatformExpert::getACPITableData` builds the 4-char key and calls vtable slot 0x208 on its table
  dictionary, which is `OSDictionary::getObject(const char*)` (KDK kernel vtable read): **borrowed, don't release**;
  retain only while parsing.
- GOP layout: `IOPlatformExpert::getConsoleInfo(PE_Video*)` (KPI iokit).
- BAR layout without hardware access: `IOPCIDevice::getDeviceMemoryCount/WithIndex` (BAR0 size answers whether macOS maps
  all of VRAM, the IP-discovery question).
- Plan: **no BAR5 reads in the candidate.** Offsets need IP discovery or hard-coded bases (not settled), and next to
  Vermilion the daemon power/clock-gates blocks at runtime; zero hardware access keeps the rung software-only.

## Next steps on resume
1. Write `docs/LLMs/re/RB-0009-phxboot-readthrough.md` from the notes above (both variants).
2. Kext `src/controller/` (or `src/rung1/`): IOService subclass, personality IOPCIMatch 0x744c1002, own IOMatchCategory,
   probe returns NULL without boot-arg (name to pick; must not match `-phx*`), kill switch, os_log, depends only on
   com.apple.kpi.* + IOPCIFamily + IOACPIFamily. Uses `findVfctImage`/`parseVbios` from main (API compatible with #34:
   `connectorCaps` widens to uint32_t there).
3. KC link: `git clone --shared` OpenCorePkg (ebea824) into `~/Projects/Ryzentosh/temp/gpu-kclink/`, build
   `Utilities/TestKextInject`, run on a copy of `BootKernelExtensions.kc` there (it writes `out.bin` in cwd), delete copies.
4. EFI candidate description, Fable review, report to the Orchestrator.
