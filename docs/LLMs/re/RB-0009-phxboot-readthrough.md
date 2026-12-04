# RB-0009: what the phxboot daemon does in a rung-1 boot (ADR-0001 Decision 6)

Status: 2026-12-04, claude-opus-5-5; reviewed by claude-fable-5-2 / high (line numbers, variants and inputs confirmed;
the `vcn_up.sh` row added after that review). Read-only: nothing was run, no flag file was created or removed, no ESP was
mounted. Vermilion's files are study-only (read to understand coexistence, as in RB-0007; nothing copied).

**Sources read in full:** the LaunchDaemon `/Library/LaunchDaemons/local.phxboot.plist`; the script it runs,
`<install dir>/phxboot-navi31.sh` (1064 lines, 2026-11-25); its pre-start hook `<install dir>/phxboot-pre.sh`; the
bring-up `<install dir>/phxctl/navi31_up.sh`; the head of `phxctl/bringup_navi31.sh` (its writes go through `phxctl` and
`mesboot`, which open only the `PhxBringup` service). `<install dir>` is the desktop user's `~/gpu`. The scripts it
starts after its verdict (b15, idle DPM, VCN, audio, M7) were read for their triggers, not line by line; none of them
looks at boot-args, kexts or IORegistry entries other than Vermilion's own. **Live facts** (read-only `ioreg`, `cat`,
`grep` of `/var/log/phxboot.log`, 2026-12-04 15:57 boot).

## Answer

**Rung 1 does not need VermilionBoot removed.** With the known-good stack unchanged (VermilionBoot, VermilionTrust,
VermilionAudio in the EFI, `org.vermilion.accel` in the auxiliary KC, NVRAM `phxfb-squat`, the daemon), adding
RyzentoshGPU.kext and the boot-arg `-rgpuidentify` gives a boot in which the daemon does exactly what it does in every
known-good boot ("variant A" below). Its inputs that our kext could change, and why they don't change:

| Daemon input | Where | Our kext |
|---|---|---|
| `kern.bootargs`, matched for ` -phxhotplugoff ` and ` -phxdpwatchoff ` only | lines 615, 626, 642 | adds ` -rgpuidentify `: neither pattern matches |
| `ioreg -rc PhxFBSquatter` (squat boot) | 275 | not that class |
| `ioreg -rc IOFramebuffer` (any subclass) | 276, 357 | publishes no IOFramebuffer |
| `ioreg -l` for a `"phx-build"` property | 447, 451 | no such property |
| `ioreg -rc NMXAccel`, `ioreg -rc PhxAMDFB` | 796, 815 | other classes |
| `kmutil showloaded \| grep org.vermilion.accel` | 457 | other bundle id |
| `vcnup/vcn_up.sh` (flag `phxboot-vcn`, every boot): `"phx-build"` ≥ 59 from `ioreg -l`, and `nvram boot-args` must contain `phxdebug=1` | `vcn_up.sh` 141-143 | the candidate keeps `phxdebug=1` (only appends ` -rgpuidentify`); **rule: a rung-1 candidate must keep `phxdebug=1`**, or VCN stays off that boot |
| `phxctl` / `mesboot`: `IOServiceOpen` on `PhxBringup` | binaries' strings | we never open the provider; `PhxBringup` is its own client |
| sysctls `debug.phx*`, `debug.nvaccel*` | throughout | we register none |

The match categories on the GPU's nub (`VGA@0`, 3:0.0) are today `IOFramebuffer` (PhxFBSquatter, score 30000),
`PhxBringup`, `AMDSupport` (Apple), `IOAccelerator` (NMXAccel); the rung-1 personality uses its own category
`RyzentoshGPUIdentify`, so it competes with none of them. IONDRV stays where it is today: kept off by the squatter.

So the exposure that made ADR-0001 tie rung 1 to the owner's agreement (IONDRV taking the card and WindowServer storing
settings for it on the known-good's installation, "variant B") **does not arise in variant A**. What the candidate still
changes is boot-relevant EFI content, so the Orchestrator's restart rules apply (DECISIONS "Test reboots", "Agent
restarts, internal first").

ADR-0001 Decision 6 says "never two drivers on one device" and plans rung 1 without VermilionBoot. The rule protects
the GPU from two programmers; the rung-1 class programs nothing (no register, configuration-space or VRAM access, no
`open()`), so it isn't a second driver in that sense. Variant A is a deviation from that proposed text, and the ADR
should say so when it is next revised (PR #19, not this PR).

## Variant A: what the daemon does (= every known-good boot)

Order as in the script; checked against the 2026-12-04 15:57 boot's log.

1. **Pre-start hook** (as root, 30 s budget, before any flag is read): lists every `EFI` partition with `diskutil`,
   **mounts each unmounted one read-write** at `/private/tmp/phxesp.<pid>`, moves `vermilion/flags/phxboot-*` files into
   `<install dir>` (deleting them on the ESP; `<flag>.rm` deletes the flag), runs `vermilion/run-once.sh` as root after
   moving it to `/var/db/vermilion/`, unmounts. Since 2026-11-25 it has logged nothing; by its code that means a
   `vermilion/flags` directory without files exists on some EFI partition [I]. With the internal ESP and the USB stick
   both attached, both are mounted for that moment.
2. **Login window** (`/Library/Preferences/com.apple.loginwindow`): deletes `autoLoginUser` (also from the plist),
   sets `SHOWFULLNAME` true and records the user's value in `<install dir>/phxboot-b21guard.orig`. Drops an unshown
   notice (`/var/db/phxboot.notice`).
3. **Squat detection**: polls up to 60 s for `PhxFBSquatter` or an `IOFramebuffer`. Today: squat after 0 s.
4. Safe Mode check (`kern.safeboot`): exits early there; not our case.
5. **Markers**: reads `/var/db/phxboot.notice-next`, `/var/db/phxboot.pending` (in-progress mark),
   `<install dir>/phxboot-nvstuck` (holds `stuck`: a squat boot after a reboot that tried to clear `phxfb-squat`),
   `/var/db/phxboot.fails` (record; today `fails=0 … last=full`), `<install dir>/phxboot-off` (absent),
   `<install dir>/phxboot-desktop` (absent). A squat boot is a desktop-arm boot.
6. Waits up to 60 s for `"phx-build"` (VermilionBoot), then **`nvram phxfb-boot=1`** (never reaches the firmware:
   `DisableVariableWrite`), `kmutil load -p /Library/Extensions/VermilionAccel.kext` if `org.vermilion.accel` isn't
   loaded yet, writes `bringup` into the in-progress mark.
7. **GPU bring-up** (`navi31_up.sh` → `bringup_navi31.sh`): refuses on a warm GPU (PSP `C2PMSG_81` non-zero), else arms a
   **3-minute `shutdown -r +3` watchdog**, loads PSP/SMU/RLC/MES firmware from `<install dir>/fw/navi31` through
   `phxctl`, rewrites `<install dir>/fwaddr.log`, cancels the watchdog, sets up compute and gfx queues (`mesboot`).
8. SDMA idle, GFX clock gating, UCLK pin (flags present), head-0 sysctls (`p0modes`, `vrrmin`, `nohdr`), **claim**
   (`mesboot claim`), waits for NMXAccel and PhxAMDFB, probes Metal as the user (`metaltest`), writes the Metal allow
   list `/Library/GPUBundles/nvmtl-allow.txt`, `launchctl setenv CI_USE_MTL_DAG_FOR_CIKL_SRC 0`, refuses if a user is
   logged in, arms the display (`debug.phxagdc`, `debug.nvaccel_iop`, `debug.nvaccelfb`).
9. **WindowServer**: `launchctl setenv NVMTL_WS_PRESENT_CDCOPY 1` (flag `wscdcopy`), fence-wait sysctls, restores a v4
   `com.apple.windowserver` stash once if one is left (none today), opens the head-0 offer gate
   (`debug.phxfb0_offer=1`), sets `SHOWFULLNAME` back and **writes `autoLoginUser`** and removes
   `/private/var/run/com.apple.loginwindow.didRunThisBoot`, then **one `killall -9 WindowServer`**.
10. 120 s crash watch (counts `.ips` in `/Library/Logs/DiagnosticReports` and WindowServer pid changes; 3 → revert and
    restart), display-engine check (`/var/db/phxboot.darkrestart`, `/var/log/phxdark-*`), then **SUCCESS**, the record
    reset, and **`nvram phxfb-squat=1`** (`phxboot-auto` present; again not reaching the firmware). Today: SUCCESS at
    16:00:06.
11. After `done`: VCN bring-up (`<install dir>/vcnup/boot.log`), clock gating and UCLK again, idle DPM in the background,
    VRAM BOs (`bovram`), OpenGL (`debug.phxgl=1`), DP audio (`<install dir>/phxaudio.log`, AppleGFXHDA attach), then
    `watch_hangs` for the rest of the boot (2 WindowServer hangs → revert, `nvram -d phxfb-squat`, restart).

**Every restart path** in the daemon (`squat_reboot`, `m2_fail`, `disp_check`, `watch_hangs`, the bring-up watchdog)
exists in the known-good today and is triggered only by Vermilion's own failures. With `phxboot-nvstuck` = `stuck`
(today), `squat_reboot` doesn't reboot: a failure runs the safe desktop or stays headless instead.

**Variant A writes, in total:** NVRAM `phxfb-boot`, `phxfb-squat` (no effect on the firmware); files `/var/log/phxboot.log`,
`/var/db/phxboot.{pending,fails,notice,notice-next,darkrestart}`, `/var/log/phxhang-*`, `/var/log/phxdark-*`,
`<install dir>/{phxboot-nvstuck,phxboot-safe,phxboot-b21guard.orig,fwaddr.log,phxaudio.log,vcnup/boot.log}`,
`/Library/GPUBundles/nvmtl-allow.txt`, `/var/db/vermilion/run-once-*.sh`; the loginwindow keys above; launchd
environment (`CI_USE_MTL_DAG_FOR_CIKL_SRC`, `NVMTL_WS_PRESENT_CDCOPY`); the EFI partitions' `vermilion/` directory. All
of it is what the known-good writes at every boot. **Our kext writes nothing to disk**; its only output is the unified
log and its own IORegistry properties.

## Variant B: rung 1 without VermilionBoot (ADR-0001's original plan)

For comparison; not recommended now.

1. Hook, login window keys: as above.
2. No squatter: IONDRV can take the card. If it does, the squat detection sees an `IOFramebuffer` (`SQUAT=0`); if
   nothing appears in 60 s the boot still counts as a GOP boot.
3. `phxboot-nvstuck` exists and it isn't a squat boot: **deletes `phxboot-nvstuck` and `phxboot-safe`**. The next
   known-good boot then believes a reboot can clear the squat: after a Vermilion failure there it reboots once more
   (`squat_reboot`) before it learns again that it can't.
4. The record: `last=gop`, then after 60 s without `"phx-build"`: "PhxBringup not loaded", `last=skip`, exit. No NVRAM
   write, no bring-up, no WindowServer restart. If the in-progress mark were set, `oneshots_off` would run
   (`nvram -d` both variables, without effect on the firmware).
5. **WindowServer runs on IONDRV for the whole boot and may store display settings for that framebuffer in the
   installation's preferences** (the exposure ADR-0001 moved rung 0b to the test installation for). Vermilion's
   auxiliary kext stays loaded but unmatched (its accelerator needs `nmxgpu-claimed`, which only VermilionBoot sets).
6. **If `<install dir>/phxboot-desktop` existed** (absent today), the boot would be a desktop attempt: "PhxBringup not
   loaded" then goes through `m2_fail` (line 451), which counts a failure, runs `oneshots_off` (`nvram -d` both
   variables, deletes the flag) and, not being a squat boot, **restarts the machine** (`shutdown -r now`, line 205).

## Should rung 1 run on the test installation (disk0s5, "Ryzentosh-Test") instead?

**Variant A: no; it belongs on the known-good's installation, now.** It installs nothing there and its result depends
on the known-good stack being present (it shows that our class coexists with the squatter, PhxBringup and AMDSupport,
which is the situation every later rung on that installation starts from). On a fresh test installation the candidate
EFI would still inject VermilionBoot and NVRAM `phxfb-squat` is shared, so the squatter would hold the card with no
auxiliary-KC framebuffer and no daemon there: probably a dark screen [I].

**Variant B, rung 0b and rungs 2+ belong on the test installation** once macOS is installed there, with a candidate
EFI that does not inject VermilionBoot (`phxfb-squat` then has no reader). That EFI and the way the test installation
is selected are the test-install plan's business (EFI Lead), not rung 1's.

## Preconditions for a variant-A candidate boot

1. The candidate is today's internal tree plus exactly one kext entry and one boot-arg (`docs/LLMs/RUNG1-CANDIDATE.md`);
   the existing boot-args, `phxdebug=1` among them, stay.
2. `boot-args` stays in `NVRAM/Delete`, and `DisableVariableWrite` stays on (both true in Ryzentosh-EFI d802e4f).
3. Before the boot, on every EFI partition that will be attached: no files in `vermilion/flags/`, no
   `vermilion/run-once.sh` (the hook would run them as root at that boot). The Orchestrator checks this when it mounts
   the internal ESP for staging; the USB stick likewise if attached.
4. `<install dir>/phxboot-desktop` and `/var/db/phxboot.pending` absent (true now; not ours to touch).
5. A way back if the boot panics in a loop: since 2026-12-04 the internal EFI boots first and the USB stick is not the
   automatic fallback. The stick must be attached so the owner can press F8 → USB, after which the Orchestrator
   restores `EFI/OC.prev`.
