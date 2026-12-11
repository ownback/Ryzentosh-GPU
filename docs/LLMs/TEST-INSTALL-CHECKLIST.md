# Test installation (disk0s5): what the first boots must observe

Written by the GPU Lead for the Root Orchestrator, 2026-12-04. For each ADR-0001 Decision-1 question (Q1 to Q7) and
for rung 0b this file lists what the first boots of the test installation must observe, with exact commands. It ends
with what rung 2 needs before code starts. **Nothing here has been run.** Every command is read-only, except that the
script in §3 writes its own output directory on the test installation.

Sources: the installation plan [RB-TEST-INSTALL](https://github.com/ownback/Ryzentosh-EFI/pull/22) (Ryzentosh-EFI PR
#22, head 455d8db; its section numbers are used below); ADR-0001 on `research/m1-display-adr` (PR #19; Decision 1 and
the Q table, Decisions 5, 6 and 9); [RB-0009](re/RB-0009-phxboot-readthrough.md); [RUNG1-CANDIDATE](RUNG1-CANDIDATE.md).
Marks as in the ADR: [V] verified, [I] inferred, [O] from Vermilion's notes, not checked by us. ADR text is not changed
by this file.

## 1. The boots, and who observes what

The installation runs through the test-install EFI (T-EFI): the live tree minus `VermilionBoot`, `VermilionTrust` and
`VermilionAudio`, `Timeout 0`, `AllowSetDefault` false, the daily entry hidden (RB-TEST-INSTALL §2.3). Its boot-args
keep `-v`, so the kernel's text console is drawn on the GOP framebuffer before any graphics driver runs.

| Boot | Through | What can observe | Questions it answers |
|---|---|---|---|
| **B1–B3**, installer phases (1 to 3 restarts) | T-EFI | the owner's eyes only; the installer writes `/var/log/install.log` on disk6 | 0b (first look) |
| **C**, first boot of the new installation, Setup Assistant | T-EFI | the owner's eyes; **with a picture**, the owner runs the script of §3 once at the end of O6, in this same boot | 0b, Q3, Q6, baselines for Q4, Q5, Q7 |
| **C′**, only if C was dark: the auto-login boot of O7′ | T-EFI (second window) | the script of §3, started at login next to the boot reporter (no owner input), with the start date of boot C so it reads both boots | the same as C |
| **D**, every later boot (rung 1B, the Q7 probe, rung 2) | a route-(i) window (§7) | the script of §3 plus that rung's own evidence | Q4, Q5, Q7, rungs |

**What the owner reports at each of B1–B3 and C** (by phone or afterwards; this is rung 0b's first result):

1. Which entry was picked, and whether the hidden daily entry stayed hidden.
2. After the picker: verbose text on the screen, yes or no.
3. After the text: one of
   - a graphical screen (Apple logo with progress bar, installer, Setup Assistant), at what resolution it looks like;
   - **dark** (backlight on or off), and roughly how many seconds after the text started;
   - the text stays and nothing else happens for more than 10 minutes.
4. Any restart that wasn't expected, any error screen.

The text alone says nothing about IONDRV: the kernel console draws it without a graphics driver. A graphical screen after
it does: WindowServer then has a framebuffer, and in this boot only IONDRV can provide one [I].

## 2. Running the commands, and reading them back

- **Where they run:** inside the test installation, as its admin user. No `sudo`, no mount, no NVRAM or ESP write. Output
  goes to `/Users/Shared/rgpu-observe/<time>/` on disk6's Data volume.
- **How the script gets there** (proposal; the Orchestrator decides):
  - With a picture in boot C: the Orchestrator copies the script to the scratch volume `Ryzentosh-Installer` on disk6 at
    O4, before phase A. That volume is in disk6, so it is mounted in boot C, and it is removed only at §6.A [I]. The
    owner opens Terminal (Cmd+Space, "Terminal") and types one line: `sh /Volumes/Ryzentosh-Installer/rgpu-observe.sh`.
  - Dark (boot C′): the Orchestrator places the script on disk6 together with the offline account and the boot reporter
    (RB-TEST-INSTALL §5), started by a LaunchAgent at login with the argument `<date of boot C>`.
- **Reading back** in the daily installation (booted F8 → USB), as RB-TEST-INSTALL §5 already plans:

  ```
  diskutil apfs list                               # find disk6's Data volume (partition offset 616562688000)
  diskutil mount readOnly <disk6 Data volume>
  ditto "/Volumes/<mount>/Users/Shared/rgpu-observe" <control plane>/logs-local/test-install/
  diskutil unmount <disk6 Data volume>
  ```

- **Privacy:** the output holds volume UUIDs, display identifiers (vendor, product, serial in the WindowServer
  preferences and `system_profiler`), the host and user name. It stays in `logs-local/`. The PR gets a summary with the
  values the questions need, never the raw files.
- **zsh note:** in zsh, `log` is a builtin. Single commands typed in zsh use `/usr/bin/log` (the script runs under `sh`,
  where plain `log` works, but it uses the full path too).

## 3. The observation script

Read-only. A copy with only `OUT` moved to a temporary folder ran on the daily installation (25G241) in 11 s with no
error output [V, 2026-12-04]. There it gives the known-good's picture, which doubles as a control: `vermilion-traces.txt`
has 109 lines, `ioreg-iondrv.txt` is empty, `kmutil-aux.txt` lists `org.vermilion.accel`, `kernel-kc.txt` has both KC
lines, and `ws-pids.txt` lists two WindowServer instances (consistent with the daemon's one restart, RB-0009). The test
output was deleted afterwards.

```sh
#!/bin/sh
# SPDX-License-Identifier: BSD-3-Clause
# Ryzentosh-GPU: read-only observations in the test installation (docs/LLMs/TEST-INSTALL-CHECKLIST.md).
# Writes only below $OUT. No sudo, no mount, no NVRAM or ESP write.
# Usage: sh rgpu-observe.sh [start-date]    no argument: this boot; "2026-12-05": every boot since then
set -u
START="${1:-}"
OUT="/Users/Shared/rgpu-observe/$(date +%Y%m%d-%H%M%S)"
mkdir -p "$OUT" && cd "$OUT" || exit 1
logq() {
    if [ -n "$START" ]; then /usr/bin/log show --start "$START" --style compact --predicate "$1"
    else /usr/bin/log show --last boot --style compact --predicate "$1"; fi
}

# This boot (Q6)
{ sw_vers -buildVersion; sysctl -n kern.boottime; sysctl -n kern.bootargs; csrutil status; } > boot.txt 2>&1
nvram phxfb-squat > nvram-squat.txt 2>&1        # read; NVRAM is shared, expected: still set
diskutil info / > root-volume.txt 2>&1
mount > mounts.txt

# Kexts and collections (Q4, Q6, Q7)
kmutil showloaded --list-only > kmutil-loaded.txt 2>&1
kmutil showloaded --collection aux --list-only > kmutil-aux.txt 2>&1
ls -l /Library/KernelCollections /Library/Extensions > collections.txt 2>&1

# Graphics in the IORegistry (0b, Q5, Q7)
ioreg -l -w0 -r -c IONDRVFramebuffer > ioreg-iondrv.txt
ioreg -l -w0 -r -c IOFramebuffer > ioreg-iofb.txt
ioreg -l -w0 -r -d2 -n VGA@0 > ioreg-vga.txt     # two nubs have this name; the GPU is "pcidebug" = "3:0:0"
ioreg -l -w0 -r -c IODisplayConnect > ioreg-display.txt
ioreg -l -w0 | grep -E 'Phx|NMX|vermilion' > vermilion-traces.txt   # expected: empty
system_profiler SPDisplaysDataType -json > displays.json 2>&1

# WindowServer and kernel timing (0b, Q3; baselines for T-0002 and T-0003)
logq 'process == "WindowServer"' > ws-all.txt
logq 'process == "WindowServer" AND (eventMessage CONTAINS "GPU: FB" OR eventMessage CONTAINS[c] "compositor")' > ws-key.txt
sed -nE 's/.* WindowServer\[([0-9]+):.*/\1/p' ws-all.txt | sort -un > ws-pids.txt
logq 'process == "kernel" AND eventMessage CONTAINS "Darwin Kernel Version"' > kernel-banner.txt
logq 'process == "kernel" AND (eventMessage CONTAINS "Loading Aux KC" OR eventMessage CONTAINS "Loading Pageable KC")' > kernel-kc.txt
logq 'process == "kernel" AND (sender == "IONDRVSupport" OR sender == "IOGraphicsFamily")' > kernel-iographics.txt
logq 'process == "kernel"' | head -n 40 > kernel-first.txt

# Installation, crashes, stored display settings (phase C, rung 2 comparison)
tail -n 200 /var/log/install.log > install-tail.txt 2>&1
ls -l /var/db/.AppleSetupDone > setup-done.txt 2>&1
ls -l /Library/Logs/DiagnosticReports > diagnostics.txt 2>&1
cp /Library/Preferences/com.apple.windowserver*.plist . 2>/dev/null
cp "$HOME"/Library/Preferences/ByHost/com.apple.windowserver*.plist . 2>/dev/null
echo "$OUT"
```

With a start date, `ws-pids.txt` and `kernel-first.txt` cover every boot since then; `kernel-banner.txt` gives each
boot's start, so the lines can be split per boot.

## 4. Rung 0b: IONDRV on GOP without VermilionBoot

**Question.** Does IONDRV give a desktop on this card under 25G241 when nothing squats the `IOFramebuffer` category?
Never observed by us [V]; Vermilion's notes describe a registered firmware framebuffer before the squat existed [O]. The
installation answers it (RB-TEST-INSTALL §2.4, §5).

**Facts it rests on.** The GPU nub's `IOName` is `display` [V, live ioreg], so IONDRV's name personality (score 20000) is
the one that should match, not the PCI-class one (score 0) [I]. NVRAM `phxfb-squat` stays set; without VermilionBoot
nothing reads it [I, RB-0009].

| # | Observation | Where (§3 file, or the owner) | Pass |
|---|---|---|---|
| 0b.1 | A graphical screen after the verbose text in B1–B3 and C | owner report (§1) | yes, in C at least |
| 0b.2 | Exactly one `IONDRVFramebuffer`, a child of the GPU nub (`pcidebug` 3:0:0), with `IOMatchCategory` = `IOFramebuffer` | `ioreg-iondrv.txt`, `ioreg-vga.txt` | present |
| 0b.3 | Which IONDRV personality won: `IONameMatched` = `display` and `IOProbeScore` 20000, or the class match with 0 | `ioreg-iondrv.txt` | recorded (needed for Q7) |
| 0b.4 | IONDRV's mode: width, height, row bytes, depth (properties of the `IONDRVFramebuffer` and its display) | `ioreg-iondrv.txt`, `ioreg-display.txt`, `displays.json` | equal to rung 1A's `Console` (or recorded, if 1A hasn't run) |
| 0b.5 | No Vermilion: no `Phx*` or `NMX*` object, no `org.vermilion.*` kext | `vermilion-traces.txt` (empty), `kmutil-loaded.txt` | none |
| 0b.6 | WindowServer: `GPU: FB: 1 of 1 opened`, `Software compositor activated.` once, one WindowServer PID | `ws-key.txt`, `ws-pids.txt` | all three |
| 0b.7 | One display in `system_profiler`, at the GOP resolution, one mode offered | `displays.json` | recorded |
| 0b.8 | Anything IONDRV or IOGraphics logs in the kernel (may be nothing) | `kernel-iographics.txt` | recorded |

**If it's dark.** Record at which point (0b.1). Boot C′ then tells the failing layer: no `IONDRVFramebuffer` (IONDRV didn't
attach), or one exists but WindowServer logs no `GPU: FB` line (WindowServer didn't take it), or both are there and the
screen is still dark (scanout). Each is a finding for ADR-0001. GPU work then continues only blind (RB-TEST-INSTALL §5),
which also blocks rung 2 (§6).

**Optional, when time allows in boot C:** the 30-minute use of T-0002 (which apps fail or degrade, the poster and
wallpaper extensions, the modes offered). With IONDRV this is the software-compositor baseline that rung 2 is compared
against.

## 5. Decision-1 questions Q1 to Q7

### Q1: does Recovery via the known-good show a picture?

**Not observed in the test installation.** Q1 is about the known-good's Recovery (USB EFI with VermilionBoot, and
`phxfb-squat` set). The test installation's Recovery (on disk6) is not started through the T-EFI either (RB-TEST-INSTALL
§8: never Recovery from the T-EFI; ADR-0001: never Recovery from a candidate). Q1 stays the owner's optional look of
ADR-0001 owner decision point 1: USB → Recovery, look, hold the power button if dark. The only record is the owner's
"picture" or "dark" (Recovery keeps no log that the daily installation can read).

### Q2: what does the known-good show when its auxiliary kext doesn't load?

**Not observed here.** Answered from Vermilion's notes [O] (dark, reachable over the network). The test installation has
no Vermilion stack, so it can't reproduce that case.

### Q3: how long does WindowServer wait for a framebuffer?

**Observed in C (or C′) as a control measurement.** In six known-good boots the first WindowServer opened one framebuffer
8.0 to 9.4 s after its first log line [V], and that it was waiting is [I]. With IONDRV the framebuffer exists from the
system KC's matching on, before WindowServer starts [I]. If the gap then shrinks to near zero, the known-good's gap was
waiting, and Decision 5's deadline is the first WindowServer's wait.

| Observation | From |
|---|---|
| Time of the kernel banner (boot start) | `kernel-banner.txt`, `kernel-first.txt` |
| WindowServer's first line, and its `GPU: FB: n of m opened` line, per PID | `ws-all.txt`, `ws-key.txt` |
| Compositor line and its time | `ws-key.txt` |

There is no aux KC in a fresh installation, so `kernel-kc.txt` should show only the pageable (system) KC line [I]. The
aux KC time is measured again in the Q7 probe boot (§6).

### Q4: can a saved auxiliary KC be put back, and from where?

**First boots record the baseline; the restore itself is tried once in a later boot (§6, item 6).**

| Observation | From | Expected |
|---|---|---|
| No auxiliary KC yet | `collections.txt` | no `AuxiliaryKernelExtensions.kc` |
| Nothing in the aux collection | `kmutil-aux.txt` | empty |
| Nothing in `/Library/Extensions` but Apple's | `collections.txt` | recorded |

On the daily installation the auxiliary KC is one file on the Data volume, `/Library/KernelCollections/AuxiliaryKernelExtensions.kc`;
Preboot holds only the boot KC [V, read-only `ls`/`find`, 2026-12-04]. So "put back" is plausibly a file copy plus
whatever kernelmanagerd and the approval database keep [I]. Where from: (1) inside the test installation when it boots to
a session; (2) offline from the daily installation, writing only to disk6 (the same kind of write as the fstab and the
offline account, owner-approved) [I]. `kmutil trigger-panic-medic` needs Recovery, which the rules above exclude.

### Q5: does a core that gives the device back let IONDRV attach again?

**Not observed by the first boots;** it needs option (c)'s core. The first boots give its precondition: 0b.2 and 0b.3
(IONDRV can drive this card at all, and with which personality). **Before any Q5 boot:** read IOPCIFamily's detach path
in the KDK. The rung-1 review found that IOPCIFamily marks a nub for a hardware reset when a terminated client detaches
and resets it at the next matching pass if the nub has no client then (`IOPCIDevice::detachFromChild`, `getResources`).
Whether a `kIOServiceTerminateWithRematch` hand-back hits that reset before IONDRV attaches decides whether Q5 can be
tried on this GPU at all. Q5 matters only if Q7 rules out option (b).

### Q6: a separate test installation

**The first boots verify it.**

| Observation | From | Expected |
|---|---|---|
| macOS 25G241 | `boot.txt` | `25G241` |
| Booted from disk6's group | `root-volume.txt`; from the daily: `diskutil apfs list` | the container on disk0s5 (offset 616562688000) |
| Shared SIP state | `boot.txt` (`csrutil status`) | as the daily (`csr-active-config` 0x0A03) |
| Effective boot-args | `boot.txt` (`kern.bootargs`) | the T-EFI's (no `-rgpuidentify` in B/C) |
| No Vermilion | `vermilion-traces.txt`, `kmutil-loaded.txt`, `collections.txt` | none; no `local.phxboot` |
| The daily volumes stay unmounted | `mounts.txt` | from the first boot after O7 (fstab `noauto`) no disk1 volume; in B and C they are mounted (not covered, RB-TEST-INSTALL §4) |
| Shared NVRAM untouched | `nvram-squat.txt` | still set |
| Evidence reaches the daily | the read-back of §2 | the script's directory and the boot reporter's report are readable |

### Q7: does an aux-KC personality with a higher score beat IONDRV in the first pass, and is the EFI gate property there when matching runs?

**Not observed by the first boots:** a fresh installation has no auxiliary KC and the T-EFI has no `DeviceProperties`.
They record the baseline: 0b.3 (IONDRV's score, so ours has to beat 20000 if the name personality won) and the boot timing
of Q3. The answer needed the **Q7 probe** (§6, item 7): **Q7b answered yes on 25G241 (T-0015, 2026-12-11), see §10.**

## 6. Rung 2: what must be in place before code starts

Rung 2 (ADR-0001 Decision 9): publish one `IOFramebuffer` over the existing GOP scanout, one mode, software compositor
(T-0002), no mode set, IONDRV kept off as in Decision 1, only on the test installation.

| # | Needed | From | State |
|---|---|---|---|
| 1 | **Decision 1 decided by the owner**, (b) or (c), with the ADR text updated and reviewed | items 7 and 8 below, Q6 | waits |
| 2 | **Rung 0b passed** (§4): IONDRV gives a desktop. Without it, rung 2 has no picture to fall back to, and the test installation can only be driven blind | boot C | waits for the installation |
| 3 | **Rung 1A passed** (RUNG1-CANDIDATE): the GOP console's base, size, row bytes and depth, and its place in BAR0. Rung 2 publishes exactly that scanout. 0b.4 must agree | rung-1 boot | **passed 2026-12-04**: 2560×1440, depth 32, row bytes 10240, at offset 0 of BAR0 (0xC80000000; the console base's bit 0 is a flag, #39) |
| 4 | **The boot route for test boots** chosen: (i) candidate windows or (ii) Kernel Flags | Orchestrator; the Lead's view in §7 | open |
| 5 | **How kexts reach the test installation's aux KC**, and the approval with `0x200` checked once | RB-TEST-INSTALL §10; the Lead's view in §7 | open |
| 6 | **Q4 tried once:** install a harmless kext into the test installation's aux KC, boot, then put the saved state back and boot again; compare `kmutil-aux.txt` and `collections.txt` with the baseline. The rung-1 kext fits: it is reviewed, has its own category and needs a boot-arg | a route-(i) window | after 5 |
| 7 | **Q7 answered**, for option (b). **Q7a: yes for the boot-KC pass** (rung 1C-b, T-0014). **Q7b**, the **Q7b probe** as built: `RyzentoshQ7Probe.kext` (`com.ryzentosh.gpu.q7probe`, `src/q7probe/`, `make q7probe`), its own unsigned bundle with no `OSBundleRequired`, never part of RyzentoshGPU.kext. Two personalities on the GPU's `IOPCIDevice` (`IOPCIPrimaryMatch` 0x744c1002), both in the `IOFramebuffer` category at score 30000; `gated` adds an `IOPropertyMatch` `rgpu-gate` = `<01>`, `plain` doesn't. Their `probe` touches no hardware, always returns NULL, and stores one bounded record per call: the personality, the time since boot, the score passed in, whether `rgpu-gate` is on the nub (and its length), its own and the nub's registry IDs, and whether the nub already has another client in `IOFramebuffer` (and its class). IONDRV is the next candidate and attaches as in 0b, so the picture stays. A third personality, `RyzentoshQ7Recorder` on `IOResources` in its own category, stays started and publishes its own start time since boot (boot-time aux-KC load a few seconds after boot (T-0015: 5.4 s; RE's earlier figure was 36.9 s), or a live load after the approval), the records, the overflow count, and after about 120 s a snapshot of the nub found by matching: its `IOFramebuffer` client (class, registry ID, `IOProbeScore`) and its `rgpu-gate`; one `IOLog` line per record and one for the snapshot (`ioreg -l -w0 -r -c RyzentoshQ7Recorder`). The outcomes O1 to O4 are in ownback/Ryzentosh#85's plan; the judging preconditions and the exact H1 and H4 commands are in "The Q7b probe run" below this table. **Kill switch:** boot-arg `-rgpuq7off`: the probes return NULL without recording and the recorder publishes `RGPUQ7State` = "disabled" (else "enabled"). **Recovery order:** (1) the kill switch through OpenCore's boot-args (editable from the USB macOS); (2) delete the bundle (from the USB macOS: `ls -d /Volumes/*/Library/Extensions/RyzentoshQ7Probe.kext`, zsh prints "no matches found" if the dev volume isn't mounted, then `sudo rm -rf "<the path printed>"`; a plain `rm` of `/Library/Extensions/...` there would target the USB's own folder and silently do nothing) and reboot: kernelmanagerd rebuilds the aux KC from history [V, Q4; also after a granted approval, T-0015 H4] when done from within the dev install, [I] when done from the USB macOS after a boot panic (RE of #85 §6); (3) `auxKCAtBoot=false` [I: kernelmanagerd logs "Proceeding without AuxKC" for it; where it is read from is not traced]. A safe boot drops personalities without `OSBundleRequired` [S]; whether it skips the aux KC file itself is unknown. The candidate EFI for it is exactly rung 1C-b's tree (Ryzentosh-EFI PR #28), whose gate entry is under `DeviceProperties/Add` for the GPU's device path, derived from `acpi-path` `_SB/PCI0@0/GPP0@10001/SWUS@0/SWDS@0/VGA@0` as `PciRoot(0x0)/Pci(0x1,0x1)/Pci(0x0,0x0)/Pci(0x0,0x0)/Pci(0x0,0x0)` **[V: verified in H0 against Ryzentosh-EFI `feat/gpu-rung1C-b:EFI/OC/config.plist:315` and H2's live `VGA@0` gate]** | the owner's one approved install (A0), after 6 | **run 2026-12-11 (T-0015): O1; H3 matched** (ADR-0001 Q7b); H4 pending |
| 8 | **Q5** (only if item 7 rules out (b)): the IOPCIFamily read of §5 Q5 first | KDK | open |
| 9 | **Decision 5 timing:** the Q3 control (§5) and the aux KC load time from the Q7 probe boot, so rung 2 knows how early its framebuffer must exist | boots C and item 7 | waits |
| 10 | **T-0002 and T-0003 baselines** from 0b: the compositor line, the number of WindowServer instances, the apps that work on IONDRV | boot C | waits |
| 11 | **Display identity:** IONDRV has no EDID (expected [I], 0b.7 and `ioreg-display.txt` show it). Rung 2 has no AUX/DDC either (that is rung 4). Decide that rung 2 publishes no EDID, like IONDRV, and compare the WindowServer preferences of 0b with those after rung 2 | boot C, the copied `com.apple.windowserver*` files | waits |
| 12 | **Gate and flags:** the test-only gate for rung 2 is the EFI property (Decision 1); a feature flag and a removal issue under rule 2, as #35 does for rung 1 | Lead | when writing the code |
| 13 | **The way back for a rung-2 boot:** power-cycle (full power-off after a failed GPU test, RB-TEST-INSTALL §4), F8 → USB; settings stay on disk6 | runbook | in place |

### The Q7b probe run (item 7): H1, judging preconditions, H4

**H1 (owner, dev install, once).** The frozen build is `/Users/ryzentosh/bench/q7probe/freeze-95111f0/RyzentoshQ7Probe.kext`
(built once from 95111f0, reviewed at 95111f0, no rebuild; `SHA256SUMS` and `BUILDINFO.txt` sit next to it).
Binary `Contents/MacOS/RyzentoshQ7Probe` SHA-256 `a8f75af1c54230b143c2471076d38951bebf0b4bd7b574c2feca2273f7dc2def`,
`Contents/Info.plist` SHA-256 `70b7d4304f7f782cae0ea311662c527f4d15a4ba06c7e9f34a47adbfeaa2c1d6`, LC_UUID `02446395-2D3A-3454-9A29-212BF298A034`.

1. **Dev-install pre-check.** Expected value after each arrow. If any differs, stop: you are on the wrong install
   (the USB daily macOS has its own `/Library/Extensions`).
   - `whoami` -> `ryzentosh`
   - `sw_vers -buildVersion` -> `25G241`
   - `diskutil info / | grep "Volume Name"` -> `Ryzentosh`
   - `sysctl -n kern.bootargs` -> contains `-rgpuidentify` (the internal EFI holds the 1C-b tree; if absent, this is not a boot of that tree: stop and report)
2. `sudo /usr/local/libexec/ryzentosh-priv kext status`. Record the output for the log.
3. **Backup before H1, whatever the helper state:**
   - `sudo cp -n -p /Library/KernelCollections/AuxiliaryKernelExtensions.kc ~/bench/q7probe/auxkc-pre-H1.kc`
   - `shasum -a 256 /Library/KernelCollections/AuxiliaryKernelExtensions.kc ~/bench/q7probe/auxkc-pre-H1.kc` (the two must be equal)
   - `ls -l /Library/KernelCollections/AuxiliaryKernelExtensions.kc` (the mtime baseline)
4. **Install, with a hash check:**
   - `sudo cp -R /Users/ryzentosh/bench/q7probe/freeze-95111f0/RyzentoshQ7Probe.kext /Library/Extensions/`
   - `sudo chown -R root:wheel /Library/Extensions/RyzentoshQ7Probe.kext`
   - `sudo chmod -R go-w /Library/Extensions/RyzentoshQ7Probe.kext`
   - `echo "a8f75af1c54230b143c2471076d38951bebf0b4bd7b574c2feca2273f7dc2def  /Library/Extensions/RyzentoshQ7Probe.kext/Contents/MacOS/RyzentoshQ7Probe" | shasum -a 256 -c`
   - `echo "70b7d4304f7f782cae0ea311662c527f4d15a4ba06c7e9f34a47adbfeaa2c1d6  /Library/Extensions/RyzentoshQ7Probe.kext/Contents/Info.plist" | shasum -a 256 -c`
   - both must print `OK`; if either prints `FAILED`, stop.
5. **In a second Terminal window** (RE of #85 §1's predicate):
   `/usr/bin/log stream --info --predicate 'subsystem == "com.apple.syspolicy.kext" OR process == "kernelmanager_helper" OR process == "kernelmanagerd"' > ~/bench/q7probe/H1-log.txt`
6. `sudo kmutil load -p /Library/Extensions/RyzentoshQ7Probe.kext; echo "rc=$?"` (rc=27 and an alert are expected). Observed: rc 27 is the rebuild flow; after the System Settings approval the aux KC is rebuilt within the same minute (17:51:14, mtime 17:51).
7. Allow it in System Settings -> Privacy & Security. The wording for an unsigned kext is unknown; note it. If it offers Restart, choose Not Now until step 8 is done.
8. **Post-approval check:**
   - `ls -l /Library/KernelCollections/AuxiliaryKernelExtensions.kc`: the mtime must be newer than the baseline of step 3.
   - `kmutil inspect -A /Library/KernelCollections/AuxiliaryKernelExtensions.kc --show-fileset-entries | grep -i q7probe`:
     it must list `com.ryzentosh.gpu.q7probe`.
   If either check fails, stop: do not restart, and report (a restart with an unapproved bundle in place is the open case of §9 answer 2).
9. **Leave the bundle in place**, stop the log stream, restart. After the restart, log in and leave the machine alone for about 3 minutes (the recorder publishes its final snapshot about 125 s after boot).

**Judging preconditions (H2).** O1 to O3 count only if all of these hold; otherwise the result is O4:
- `RGPUQ7State` = "enabled";
- `RGPUQ7SymbolsReady` is true;
- `RGPUQ7Overflow` = 0;
- the snapshot (`RGPUQ7Nub`, `SnapshotNsSinceBoot`) was taken about 120 s after `RGPUQ7RecorderStartNs`;
- the recorder start time falls in the boot-time aux-KC load (seconds after boot, before login; T-0015: 5.431 s, with 'Loading Aux KC' at 17:58:29.872 against `kern.boottime` 17:58:26);
- the boot is validated: no boot reporter is installed on the Mac, so (a) the newest `opencore-*.txt` on the internal ESP
  (read only) matches this boot's time, and (b) `kern.bootargs` contains `-rgpuidentify`.

**H4 (removal): done, pass (T-0015, 2026-12-11).** The owner deleted the bundle after the granted approval and restarted once; the tester verified the probe absent, the EFI at the pre-H0 tree, the lock released.
1. EFI rollback and lock release (tester).
2. **Primary route:** `sudo rm -rf /Library/Extensions/RyzentoshQ7Probe.kext`, then restart; kernelmanagerd rebuilds from
   history [V, Q4] (from within the dev install; from the USB macOS after a boot panic it is [I], RE of #85 §6).
   From the USB macOS: `ls -d /Volumes/*/Library/Extensions/RyzentoshQ7Probe.kext` (zsh prints "no matches found" if the dev volume isn't mounted), then `sudo rm -rf "<the path printed>"`. A plain `rm` of `/Library/Extensions/...` there would target the USB's own folder and silently do nothing.
3. **Second route** ([I], only after a granted approval): delete the bundle by hand first, then put back
   `~/bench/q7probe/auxkc-pre-H1.kc` as Q4 answer 1 describes (root, SIP filesystem protection off). The helper's
   `kext restore-stock` is not a substitute: it removes only the bundles in its table, which names
   `RyzentoshGPUQ7Probe.kext`, not this bundle, and it restores the stock KC saved on 2026-12-06 (T-0013).
4. **Verification (tester, read only):** `kmutil showloaded --collection aux` and
   `kmutil inspect -A /Library/KernelCollections/AuxiliaryKernelExtensions.kc --show-fileset-entries | grep -i q7probe`
   no longer list the probe.

## 7. The Lead's view on the open items of RB-TEST-INSTALL (proposal; the Orchestrator decides)

- **Boot route: (i) candidate windows.** Route (ii) loads all three Vermilion kexts into the test installation with
  VermilionBoot disabled by a flag. Decision 6 says never two drivers on one device, and nobody has checked what
  VermilionBoot still publishes with that flag; with `phxfb-squat` set, its squatter might still take the
  `IOFramebuffer` category and leave the screen dark. (ii) could only be considered after one check boot shows no `Phx*`
  object on the GPU nub, and that needs an ADR-0001 change to Decision 6. (i) needs neither and uses the known
  mechanism. Its cost is that internal holds the candidate for the window, and the daily installation boots F8 → USB
  meanwhile.
- **Kexts into the test installation's aux KC: from inside the test installation only** (its own `kmutil`, its own
  volume root). From the daily installation, a `kmutil` with `--volume-root` pointing at disk6 is one wrong argument
  away from the daily's aux KC, which holds the known-good's framebuffer ("the open hole"). With a picture, the owner
  types one command. Without one, a reviewed one-shot LaunchDaemon on disk6, placed offline, would do it. It writes
  only to disk6, but it is the same pattern as Vermilion's run-once hook, so it gets its own review. The commands are
  written and reviewed with item 6 of §6, not here.
- **The boot reporter in the test installation:** its OpenCore-log step mounts the EFI partitions with `diskutil mount`,
  i.e. read-write, as root (`tools/boot-report`, `oc_logs`). In the test installation that conflicts with "test
  scripts never mount other volumes" (RB-TEST-INSTALL §4). Proposal: there, mount read-only (`diskutil mount readOnly`)
  or skip that step.

## 8. Result on the dev bench (boot of 2026-12-06 21:05:44): rung 0b passed

**What changed since §1 was written.** The test installation became the permanent **dev bench**: macOS "Ryzentosh",
25G241, booted by the internal dev EFI (Ryzentosh-EFI PR #25, head d079c0c: the C′ tree minus `VermilionBoot`,
`VermilionTrust` and `VermilionAudio`, 13 kexts, no `DeviceProperties`, `boot-args` in `NVRAM/Delete`,
`DisableVariableWrite` true), which is the BIOS default. The daily installation boots only F8 → USB. The disks were
renumbered: the bench's container is on **disk0s3** (offset 616562688000, as RB-TEST-INSTALL planned for "disk0s5"),
the daily one on disk0s4. The Lead ran the §3 script unchanged over ssh, 50 minutes after boot (21:55:54; 11 s, no
error output). It changes nothing but its own output directory, `/Users/Shared/rgpu-observe/` on the bench, where the
output still is; a copy is in the control plane's `logs-local/test-install/20261206-215554/`, not in git. Values
below are [V] from that output unless marked.

| # | Observation | Seen | |
|---|---|---|---|
| 0b.1 | Graphical screen after the verbose text | the owner saw a picture without acceleration (Orchestrator, 2026-12-06) | pass |
| 0b.2 | One `IONDRVFramebuffer`, child of the GPU nub 3:0:0, category `IOFramebuffer` | `.Display_boot`, class `IONDRVFramebuffer`, under `VGA@0` (`pcidebug` 3:0:0), `IOMatchCategory` `IOFramebuffer` | pass |
| 0b.3 | Which personality won | the name personality: `IONameMatched` `display`, `IOProbeScore` 20000 | recorded |
| 0b.4 | IONDRV's mode | one mode, ID 100: 2560×1440 (`IOFBConfig` `DM`), `IOFBMemorySize` 14,745,600 = 2560 × 1440 × 4, 32-bit (`system_profiler`): **equal to rung 1A's `Console` in width, height, depth and size**; row bytes 10240 follows from the size [I], the base isn't published | pass |
| 0b.5 | No Vermilion | no `Phx*`, `NMX*` or `org.vermilion.*`; `phxfb-squat` is still 1 in NVRAM (shared; nothing reads it here) | pass |
| 0b.6 | `GPU: FB: 1 of 1 opened`, `Software compositor activated.`, one WindowServer | all three; one PID. The compositor line appears twice: two calls from the same call site 2.5 µs apart (same thread and trace ID); that it is one activation is [I], and "once" passes on that [I] | pass |
| 0b.7 | One display | "Unknown Display", vendor `unkn` (0x756e6b6e), product 0x717, 2560×1440, main, online: **IONDRV has no EDID** (§6 item 11) | recorded |
| 0b.8 | IONDRV/IOGraphics kernel lines | `IOG flags 0x3 (0x51)` at 21:05:50.011 and GTrace synchronization points; nothing from IONDRVSupport | recorded |

**Q3 (WindowServer and the framebuffer).** Times are wall-clock seconds of 21:05. Kernel start 44.563
(`kern.boottime`). WindowServer's first line at 47.447, **2.5 s before** the system KC (IONDRV's collection) was loaded at
49.971; the aux KC 18 ms later (49.989); `GPU: FB: 1 of 1 opened` at 50.736, i.e. 0.77 s after the system KC and 3.3 s
after WindowServer's first line (known-good: 8.0 to 9.4 s); software compositor at 52.044. So **the first WindowServer
starts 2.5 s before any framebuffer can exist** [V: IOGraphicsFamily and IONDRVSupport come from the system KC]. It logs
nothing between "Server is starting up" at 47.605 and its next line at 50.509; that it waits for a framebuffer in that
gap, and that the wait ends because IONDRV attached, is [I]. For Decision 5: a framebuffer matched from the aux KC in the
same pass would be there about 0.7 s before WindowServer opens one [I].

**Q4 baseline.** The fresh installation already has an auxiliary KC (917,504 bytes, built at installation): Apple's
three default third-party kexts, `com.highpoint-tech.kext.HighPointIOP`, `…HighPointRR` and
`com.apple.driver.AppleMobileDevice`. kernelmanagerd logs "performing auxiliary activation for the first time this boot"
and "No fileset UUID for auxKC" (an error line in a working boot). The Q4 restore test starts from this state, not from
"no aux KC" as §5 expected.

**Q6.** 25G241; root volume "Ryzentosh" on the container on disk0s3; SIP as on the daily (custom configuration,
`csr-active-config` 0x0A03 in the dev EFI); boot-args the dev EFI's (`-v keepsyms=1 debug=0x100 pci=0x8000000
ipc_control_port_options=0 phxdebug=1`, no `-rgpuidentify`; `phxdebug=1` is a leftover, unused here); no Vermilion;
the daily's volumes unmounted; NVRAM `phxfb-squat` untouched. **Pass.**

**Also seen (not in the checklist):**
- **`AMDSupport` attaches to the GPU**: Apple's `com.apple.kext.AMDSupport` 7.0.1, category `AMDSupport` (its own),
  score 65050, matched by vendor 0x1002 and display class. It doesn't compete with IONDRV and is also on the daily. It
  will sit next to our driver too [I]; what its `start` does to the nub (open, memory enable, interrupts) isn't known,
  which matters from rung 2 on.
- **AGDC/AGDP:** `AppleGraphicsDeviceControl` 8.1.12 and its `AGDCPluginDisplayMetrics` are loaded;
  `AppleGraphicsDevicePolicy` ships but isn't loaded, and no AGDP object exists. SMBIOS model MacPro7,1.
- **No accelerator, no Metal:** no `IOAccelerator` object, no Metal line in `system_profiler`; VRAM shows as 14 MB
  (IONDRV's framebuffer).
- **The iGPU isn't visible:** the second `VGA@0` nub is 1022:14de, class 0x130000, at 14:0.0 (a PCIe dummy function);
  no 1002:164e anywhere in the registry. So the iGPU is off in the BIOS [I] (#46 needs it on).
- **PCIe link:** Gen4 x16 at the GPU function and at the card's upstream port (link status 0x1104 on both); the root
  port reads Gen4 x16 too.
- **Sleep:** `pmset` sleep 10, displaysleep 10, hibernatemode 0. In this boot the display went off and on under IONDRV
  several times (off 21:25, on 21:37, off 21:58, on 22:07) and the bench stayed reachable; the system itself hasn't slept
  (`kern.sleeptime` 0). System sleep and wake under IONDRV are untested.
- **GOP mode list:** not readable from macOS. The OpenCore file logs the boot reporter collected earlier (internal ESP,
  last on 2026-12-05) hold only boot.efi's log (no graphics lines); IONDRV offers the one mode GOP left. A list would need OpenCore's own log at info level, or the
  firmware shell, i.e. a config change and a boot.

**For §6:** item 2 (rung 0b) **done**; item 9 has its first measurement (Q3 above); item 10's baselines exist (one
WindowServer, software compositor; the 30-minute T-0002 use hasn't been done); item 11 confirmed (no EDID under IONDRV).

## 9. Q4 on the dev bench (2026-12-06): a saved aux KC can be put back; installs need approval

Run by the Lead over ssh with `ryzentosh-priv`'s `kext` subcommands (control plane; v2, then the fixed helper of
ownback/Ryzentosh#7, sha256 `d9494880…`); the reboots were the Orchestrator's. Raw output in the control plane's
`logs-local/q4/` (00 to 07), not in git. The kext was rung 1A/1B's identify binary (60595c0, executable `9a780c96…`,
helper tree hash `eca38768…`, unsigned), whose `probe` returns NULL without `-rgpuidentify`. The dev EFI did not inject
RyzentoshGPU.kext and had no `-rgpuidentify` during the test (its other kexts were loaded as usual).

| Step | What | Seen [V] |
|---|---|---|
| 0 | Baseline | aux KC `119bfd4b…` (917,504 bytes), fileset entries HighPointIOP and HighPointRR (AppleMobileDevice is codeless); KextPolicy `a209ba85…`; 24 kernelmanagerd error lines in the boot |
| 1 | `kext save-stock` | the KC file saved and equal to the manifest. **`KernelExtensionManagement` and `StagedExtensions` failed to copy** ("Operation not permitted"): both carry SIP's `restricted` flag and the xattr `com.apple.rootless`, which `ditto` may not set on a copy even with filesystem protection off [I: needs Apple's entitlement]. The helper still returned 0; fixed in ownback/Ryzentosh#7 (those folders are recorded, not copied; any copy error fails the step) |
| 2 | `kext install` | the bundle placed in `/Library/Extensions` (root:wheel); **`kmutil load` rc 27: "Extension with identifiers com.ryzentosh.gpu not approved to load. Please approve using System Settings."** KC unchanged, nothing staged, KextPolicy unchanged. ~~`csr-active-config` 0x0A03 doesn't bypass kernelmanagerd's approval.~~ **Corrected 2026-12-11 ([RE of ownback/Ryzentosh#85](https://github.com/ownback/Ryzentosh/issues/85#issuecomment-7613962481) §1):** with csr 0x1 or 0x200 set (0x0A03 has both; `csr_check(0x200)` returns 0 on the bench [V]) syspolicyd allows an unsigned kext [V, high]; rc 27 is the helper's rebuild flow ("just throw unapproved error for this request") [V strings; flow I, medium], not a policy refusal. The "Img4 error" and the EPERM on kernelmanagerd's temp folder also appear in the baseline boot. After the refused install the two HighPoint kexts were loaded into the running kernel ("loaded from aux"; empty in the baseline and after the next boot). An alert appeared on the console session (auto-login); 42 s later **its button that opens System Settings was clicked** (UserNotificationCenter mouse-up, System Settings launched 43 ms later); what was done inside System Settings isn't logged. **11 s after the click the KC file was rewritten** (`66f6c461…`, 933,888 bytes) with our kext in it (the RE of #85 confirms it was built in [V]); by kernelmanagerd [I: no log of that rebuild was captured; what triggered it is unknown] |
| — | `kext remove` (the Orchestrator chose a clean state first) | bundle deleted; `kmutil rebuild` listed "[-] com.ryzentosh.gpu", then "Requesting user approval (times out in 60 seconds)", nobody answered, rc 250; the KC kept our kext |
| 3–4 | reboot (Orchestrator), evidence | kernelmanagerd: "Validate approval for /Library/Extensions/RyzentoshGPU.kext in auxKC: **not approved**" → "auxiliary kext collection did not load: Kexts in auxKC not all approved" → "Attempting to clean up and build from approvals" → removed the KC → rebuilt "from history" (`disallowAuth, rebuild, constructingFromHistory`), during which kernelmanager_helper logged "failed to create bundle from path, unable to include: /Library/Extensions/RyzentoshGPU.kext" (the bundle had been deleted by `kext remove`) → loaded `14a249f0…` with only the two HighPoint kexts: **the same fileset entries as stock, not byte-equal**. Our kext never loaded (no ioreg object, no log line). The rebuild ran 22:38:51.518 to 53.172; aux activation to "kernel collection content" took 3.29 s (1.64 s in the two stock boots with kernelmanagerd logs); the system KC came at 6.1 s after boot and WindowServer's `GPU: FB` 4.7 s after "Server is starting up" (stock: 3.0 to 3.1 s): **both moved by about the rebuild's 1.65 s** |
| 5 | `kext restore-stock` (fixed helper) | rc 0; the saved file copied back over the KC (data only, the `restricted` flag kept); KC `119bfd4b…`; the previous state kept in a pre-restore folder; no `kmutil` call, so no alert |
| 6–7 | reboot (Orchestrator), evidence | **KC still `119bfd4b…` after boot**, loaded as is ("Filtering 0 kexts for approval", no "did not load", no rebuild); system and aux KC at 4.4 s; `GPU: FB` 3.0 s after "Server is starting up"; `com.ryzentosh.gpu` gone from `/Library/Extensions`, the KC and the loaded list; **kernelmanagerd's history still names it** (kernelmanager_helper: "Couldn't load bundle … from history", twice per boot, already in the step 4 boot; that it is harmless is [I], and whether a bundle put back at that path would be built in from history without approval is open, which matters for the next `kext install`). The three "invalid … kext in the restricted lookup table" errors and the count of 24 are the baseline's. Desktop as in rung 0b throughout |

**Q4's answer:**
1. **A saved aux KC can be put back by copying the file** from inside the installation, as root with SIP filesystem
   protection off (the file is `restricted`), and kernelmanagerd accepts it unchanged at the next boot. Only the KC file
   was needed here (nothing staged); a restore after a **granted** approval is [I] (RE of #85 §6). "KextPolicy unchanged"
   is unreliable: KextPolicy runs in WAL mode and was read from the main file's mtime (RE of #85 §1).
2. **kernelmanagerd refuses an aux KC that holds an unapproved kext as a whole, deletes it and rebuilds from history in
   the same boot** [V]. Here the bundle had already been removed, and the rebuild tried to include it and couldn't
   ("unable to include"). What the rebuild does while the unapproved bundle is still in `/Library/Extensions` is open.
3. **Installing a kext needs the owner's approval in System Settings** [V for the rebuild flow, T-0015]. ~~also with 0x0A03 (rc 27 at load, "not approved"
   at boot)~~ **Corrected 2026-12-11 (RE of #85 §1):** neither observation is a policy refusal: rc 27 is the helper's
   rebuild flow, and the boot-time "not approved" concerned the bundle already deleted by `kext remove` [V]. With 0x0A03
   syspolicyd allows an unsigned kext [V, high]. **T-0015 (2026-12-11, logs of H1 and H2) [V]:** with csr 0x0A03 syspolicyd logged `Kernel Extension ALLOWED` for the unsigned kext; `kmutil load -p` returned rc 27 because the helper's rebuild flow requires a reboot and starts the System Settings approval (`triggerKernelCollectionRebuildFlow`, "Triggered kext upgrade"); after the owner approved in System Settings (syspolicyd `updatePolicyItems` with an ACM context, 17:51:14) the aux KC was rebuilt with the kext inside, and **a boot with the bundle left in place loaded it from the aux KC** ("Validate approval … in auxKC: approved"). A userland error "tried to insert an invalid codeful kernel extension in the restricted lookup table" was logged on the H2 and H3 boots and did not prevent the load [V]. Restoring the saved KC after a granted approval stays [I]: not tested. The alert's button was clicked and System Settings opened [V] in T-0013; the pane's wording for an unsigned kext stays [I] ("Unidentified - <name>", seen in a policy-entry log line). A real Mac needs the same approval for a third-party kext;
   there, the kext is signed with a Developer ID.
   **Removal after a granted approval [V] (T-0015 H4, 2026-12-11):** deleting the bundle and rebooting removed the probe from the aux KC too; kernelmanagerd rebuilt it without the probe in the same boot (917504 bytes, HighPointIOP and HighPointRR only).

**For Decision 5:** the system KC (IONDRV) and the aux KC are loaded 17 to 22 ms apart [V, three boots], after
kernelmanagerd's aux activation [V, the two boots with its log]. The rebuild added about 1.65 s to the aux activation,
and the system KC and WindowServer's `GPU: FB` moved by the same amount. No `IOFramebuffer` can exist before
kernelmanagerd's activation finishes: IOGraphicsFamily is in the system KC, and an aux-KC framebuffer becomes available
at the same moment as IONDRV, not earlier [I].

**Bench facts found on the way:** every restart through the helper leaves a `shutdown_stall_…` report (four of four,
with and without our kext; unread, needs root). When an agent runs `kext` subcommands that call `kmutil`, alerts can
appear on the console session.

## 10. Q7, replanned after Q4 (2026-12-06)

Q7 asked two things; Q4 splits them.

- **Q7a: is an EFI gate property on the GPU nub when matching runs?** Answerable with OpenCore injection, no aux KC:
  the identify kext's next code PR (with #39's mask and `IOLog`) adds a `GateProperty` entry to its dictionary: whether a
  named property from `DeviceProperties` is on the nub at `probe` and at `start`, with its class and byte length, and a
  **second, gated personality** (own match category, `IOPropertyMatch` on that property) records whether passive
  matching on the property succeeds. Candidate "rung 1C": that kext on the dev EFI plus one `DeviceProperties/Add` entry
  for the GPU's path (from the IOService path `GPP0@1,1/…/SWUS@0/…/SWDS@0/…/VGA@0`), and ` -rgpuidentify`. It answers
  option (c)'s gate and option (b)'s `IOPropertyMatch` in the boot-KC pass. **Positive control:** the evidence script also
  reads the property from ioreg after login. Absent there means the path or the injection is wrong (no answer); present
  there but not at `probe` means it arrives late. That read is taken after the system and aux KC load, so it also shows
  whether the property is still there at that pass. The property is ours and inert: no `AAPL,` prefix, nothing IONDRV,
  AMDSupport or AGDP reads [I].
- **Q7b: does an aux-KC personality with a higher score beat IONDRV in the first pass?** Needs an approved aux kext, so it
  waits for the approval question (an owner-assisted approval of an unsigned or ad-hoc-signed kext, or a Developer ID;
  other routes such as `kmutil --no-authorization`, an MDM kext policy or `spctl kext-consent` weren't tried).
  What Q4 adds: the system and aux KC are loaded together, so their personalities reach IOKit in the same pass [V for the
  load order; that they share one `addDrivers` call is from the xnu source, ADR-0001].
- **Q7b answered (2026-12-11, T-0015): yes on 25G241 [V], outcome O1.** The aux-KC personalities `gated` and `plain` were probed at score 30000 at 5.43 s, ahead of IONDRV (20000), neither saw an `IOFramebuffer` client, and `gated` saw `rgpu-gate`. H3 (no EFI gate): only `plain` was probed, `gated` stayed silent; the trees also differ in boot-args, the kext list and `ResizeAppleGpuBars`. Details: ADR-0001 Q7b row; [H2](https://github.com/ownback/Ryzentosh-GPU/pull/59#issuecomment-7628099369), [H3](https://github.com/ownback/Ryzentosh-GPU/pull/59#issuecomment-7628758540). H4 pending.
- The probe kext of §6 item 7 was therefore not built then; it was **built in the Q7b probe PR** (ownback/Ryzentosh#85), after the owner's A0. §6 item 5 (how kexts reach the aux KC) is answered by the
  helper's `kext` subcommands, with the approval as the open condition; item 6 (Q4) is done.

