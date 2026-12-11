# Rung 1 candidate: what the EFI change is, what to expect, how to judge it

Historical record (rungs 1A/1B, 2026-12-04/06); roles are pre-ADR-0007.

ADR-0001 Decision 9, rung 1 (read-only identification), in **variant A** of [RB-0009](re/RB-0009-phxboot-readthrough.md):
the known-good stack stays exactly as it is; the candidate adds one kext and one boot-arg. Written by the GPU Lead for
the Root Orchestrator, who holds the EFI lock, builds or delegates the package and does the reboot. The Lead stages
nothing.

## The change

**Base:** the current internal tree, E-WiFi3 C′ (Ryzentosh-EFI PR #18, `feat/ewifi3-C` d802e4f: MtkWireless 1.1.3
without `amtk_awdl_offchan=0`). Its `EFI/OC/config.plist` in the repository has sha256 `9e88f420…`; the staged copy on
the internal ESP (`367f1c0e…`) differs by what `tools/efi-stage` inserts (private SMBIOS identity, OpenCore file log).

**Add exactly this, nothing else:**

1. `EFI/OC/Kexts/RyzentoshGPU.kext`, built at commit **60595c0** (#36's reviewed head) with `make kext`
   (byte-reproducible; the hashes are in "Artifact" below). **Not from main:** #34 changed the VBIOS parser after #36,
   so main at 9f6ad9e builds a different, unreviewed binary (`d9341188…`; the Info.plist is the same).
2. A new last entry in `Kernel/Add` (index 16; `RyzentoshSSE.kext` stays at 15). It depends only on Apple families in
   the boot KC, so its position doesn't matter:

   ```xml
   <dict>
       <key>Arch</key><string>x86_64</string>
       <key>BundlePath</key><string>RyzentoshGPU.kext</string>
       <key>Comment</key><string>Ryzentosh-GPU rung 1: read-only identification (test-only, -rgpuidentify)</string>
       <key>Enabled</key><true/>
       <key>ExecutablePath</key><string>Contents/MacOS/RyzentoshGPU</string>
       <key>MaxKernel</key><string>25.99.99</string>
       <key>MinKernel</key><string>25.0.0</string>
       <key>PlistPath</key><string>Contents/Info.plist</string>
   </dict>
   ```
3. `NVRAM/Add/7C436110-AB2A-4BBB-A880-FE41995C9F82/boot-args`: append ` -rgpuidentify`. Result:
   `-v keepsyms=1 debug=0x100 pci=0x8000000 ipc_control_port_options=0 phxdebug=1 -rgpuidentify`. Keep `phxdebug=1`:
   the daemon's VCN step checks for it (RB-0009).

**Stays as it is (checked in d802e4f):** `NVRAM/Delete/7C436110-…` lists `boot-args` (and `csr-active-config`), so the
new boot-args replace the stored ones at every boot; `Booter/Quirks/DisableVariableWrite` true; `WriteFlash` true;
VermilionBoot, VermilionTrust and VermilionAudio enabled (indices 12-14); no `Kernel/Block`; no `DeviceProperties`;
`SecureBootModel` Disabled. Nothing changes on the macOS installation: no `/Library/Extensions`, no auxiliary KC, no
NVRAM write from macOS, no daemon flag.

**Off switches.** Removing the boot-arg makes `probe` return NULL (one log line per probe, nothing else; no ioreg
object). `-rgpuoff` in boot-args
wins over the gate. Both are config edits; the real way back is `EFI/OC.prev`.

## Artifact

| File | sha256 |
|---|---|
| `RyzentoshGPU.kext/Contents/MacOS/RyzentoshGPU` | `9a780c961afb9b84f7a2d4f155d54e49e6012135d71ab84ce8d09e87d150b9dc` |
| `RyzentoshGPU.kext/Contents/Info.plist` | `0e80282c7c5ad9441597166d5a067db8105bb0fbc00ebcc8576caad9c940eb26` |

`make kext` gives these bytes from any checkout path (the debug map's paths are relative, `ZERO_AR_DATE` is set). The
Orchestrator can rebuild at 60595c0 and compare (`git archive 60595c0 | tar -x -C <dir>`, then `make -C <dir> kext`;
checked 2026-12-04, gives `9a780c96…`), or take the Lead's build of that commit.

Checks done on the Lead's machine (none boots anything): `make test` (host tests), `make kextcheck`, `make analyze`
(also the IOKit class with kernel flags), `make symbols` (every one of the 305 imports is exported by a declared
library in KDK 25G241), `make kclink` (TestKextInject from **OpenCore 1.0.8**, the release this machine boots, on a copy
of this machine's 25G241 boot KC: "injected - Success", 305 of 305 imports resolved, none to address 0; the copy and the
output image are deleted), and the vtable slots checked against the KDK (the review checked the core ones;
`IOACPIPlatformDevice::getACPITableData` and `IOPlatformExpert::getConsoleInfo` are both at offset 0x8e8).

## What the kext does at that boot

At boot-KC matching of the GPU nub (`VGA@0`, 3:0.0, seconds before the daemon starts): `probe` checks `-rgpuoff`,
then `-rgpuidentify`; `start` reads the nub's properties (`reg`, `vendor-id` …, `assigned-addresses`), the boot console
description (`IOPlatformExpert::getConsoleInfo`, i.e. what the booter handed the kernel), and ACPI `VFCT` through the
GPU's `IOACPIPlatformDevice`; parses the VBIOS image with the host-tested parser; logs; publishes the result as the
`RyzentoshGPU Identify` property on itself; stays attached, unregistered. It doesn't open the provider, map a BAR, read
configuration space or a register, register a service, or write anything to disk. Its match category is its own.

## Expected evidence

**Primary: the IORegistry.** `ioreg -l -w0 -r -c RyzentoshGPUIdentify` shows the object under `VGA@0`, `!registered`,
with the `RyzentoshGPU Identify` dictionary, which carries every value below (`PCI`, `Console`, `VFCT`, `VBIOS` with
`Paths`, `Status` = `ok`). `ioreg -w0 -r -n VGA@0 -d2` lists the same children as today plus ours: PhxFBSquatter,
PhxBringup, AMDSupport, NMXAccel, PhxDisplay, PhxDeviceControl. With the gate absent the evidence is "no such object".

**Secondary: the unified log.** The review found no unified-log event from any OpenCore-injected kext in the last two
days, VermilionBoot's `IOLog` lines included, while the auxiliary-KC kext logs normally; the cause isn't known. So the
lines below may be missing; that alone is not a failure. If they are there: (`log show --last boot --style compact --predicate 'subsystem == "com.ryzentosh.gpu"'`; the boot
reporter already collects `com.ryzentosh*`), one line each, in this order:

1. `identify: start (rung 1, boot-arg -rgpuidentify): read-only, …`
2. `identify: pci 3:0.0 1002:744c rev c8 subsystem 1eae:7901 class 030000`
3. Five `bar` lines, as ioreg shows `assigned-addresses` today: reg 0x10 base 0xc80000000 length 0x40000000
   (prefetchable); 0x18 0xcc0000000 / 0x10000000; 0x20 space 1 0x1000 / 0x100; 0x24 0xdfb00000 / 0x100000; 0x30
   0xdfc00000 / 0x20000.
4. `console: base … WxH depth … rowBytes … display …` and `console: in bar reg 0x10 at offset 0x…, N bytes` [I: the
   GOP framebuffer should lie in the VRAM aperture].
5. `vfct: ok (from the GPU's ACPI node; table N bytes, image M bytes, parser: none)`.
6. `vbios: checksum ok, ids 1002:744c (match), part 113-…, …, dispclk 625000 kHz, dce ref 100000 kHz, i2c ref 50000
   kHz, display table rev …, … gpio, 4 paths` [checksum and PCIR ids: I].
7. Four `path` lines equal to RB-0008's table: DP 1 UNIPHY A ddc 3 hpd 4, max speed 13500; DP 2 UNIPHY E ddc 4 hpd 5,
   13500; DP 3 UNIPHY B ddc 2 hpd 3, 13500; HDMI 4 UNIPHY D ddc 0 hpd 1, 12000.
8. `identify: done: ok; properties under "RyzentoshGPU Identify" …`

**Everything else as in a known-good boot:** `/var/log/phxboot.log` for that boot shows `squat boot … 1`, the bring-up,
`SUCCESS`, `phxfb-squat re-armed`; the desktop at 1440p@240 as usual; the boot report without flags.

## Pass and fail

**Pass** (all of them; the owner confirms the desktop looks as usual). P2 to P5 are read from the ioreg dictionary;
the log lines, when present, must agree with it:
- P1 no panic, the usual accelerated desktop, phxboot `SUCCESS`, boot report without flags, `booted_from: internal`.
- P2 the object exists with `Status` = `ok` (log lines 1 and 8).
- P3 `PCI`: bus 3, device 0, function 0, 1002:744c, revision 0xc8, subsystem 1eae:7901, class 0x030000, and the five
  `BARs` above (log lines 2 and 3).
- P4 `Console` present (any values; a console outside every BAR is a finding, not a failure) (line 4).
- P5 `VFCT` status ok; `VBIOS` paths equal to RB-0008's four, the three clocks equal (lines 5 to 7).
- P6 the unchanged sibling list.

**Fail, hardware side:** a panic, a hang, a dark screen, or a desktop that differs from a known-good boot. Owner: F8 →
USB known-good (**the stick must be attached**: the internal EFI boots first and keeps booting the candidate). Then the
Orchestrator restores `EFI/OC.prev`, keeps the panic report, and the ladder stops until the evidence is in the PR.

**Fail, software side** (P2 to P6 missing or wrong, boot otherwise normal; missing log lines alone don't count): no rollback needed for the known-good;
evidence into the PR. A wrong path table is a parser finding (#23/#32), a missing VFCT a finding about the ACPI route.

## Risks for the known-good

- **Panic loop with no automatic fallback.** The internal EFI boots first; a kernel panic in our `start` would repeat at
  every boot until the owner picks the USB stick. Mitigation: the code is small, touches no hardware, every pointer is
  checked, the VFCT parser is fuzzed; the kext links cleanly offline. Precondition: stick attached.
- **The pre-start hook** of the daemon mounts every EFI partition as root and runs staged files (RB-0009 step 1).
  Precondition: no files in `vermilion/flags/`, no `vermilion/run-once.sh`.
- **Matching order.** Our personality runs `probe`/`start` on the GPU nub during boot-KC matching, next to the
  squatter. Its own category means it can't take the squatter's place; it adds milliseconds.
- **No change to the installation**, so a later known-good boot (USB or internal without the kext) is the same as
  before.
- **Never terminate or unload our object in a running boot.** IOPCIFamily marks a nub for a hardware reset when a
  terminated client detaches and resets it at the next matching pass if the nub then has no client (KDK
  `IOPCIDevice::detachFromChild`, `getResources`; found by the review). Rung 1 never terminates; a failed `probe` or
  `start` is harmless (`start` allocates before `IOService::start`, so it has no failure path after it).

## After the boot

The Orchestrator sends the Lead the boot report path, the ioreg dump of the object (`ioreg -l -w0 -r -c
RyzentoshGPUIdentify`), the log lines above if any, and the phxboot log section of that boot. The Lead records the result in TESTPLAN T-0010 and STATE.

## Result (boot of 2026-12-04 22:44:22): passed

Staged by the Orchestrator as Ryzentosh-EFI PR #24 (the C′ tree plus the entry above, ESP kext `9a780c96…`), booted from
internal, rolled back to C′ right after (the internal tree re-hashed equal to C′'s). Evidence: the Orchestrator's ioreg
dump of the object (`ioreg -a -l -r -c RyzentoshGPUIdentify`, kept in the control plane's `logs-local/rung1a/`, not in
git), the boot report of that boot, `/var/log/phxboot.log`, and the Lead's read-only `ioreg` of the GPU nub in the same
running boot.

| | Criterion | Seen [V] | |
|---|---|---|---|
| P1 | no panic, usual desktop, phxboot `SUCCESS`, report without flags, from internal | SMC cause 5, no panic, no crash report; 2560×1440 at 240 Hz, Metal 3; phxboot `squat boot … 1`, `SUCCESS at 22:46:46`, `phxfb-squat re-armed`; `/var/db/phxboot.fails` all 0, `last=full`; boot report `booted_from: internal`, no flags; two WindowServer PIDs in the log, as in a known-good boot (the daemon's one restart) | pass |
| P2 | object, `Status` ok | `RyzentoshGPUIdentify` under `VGA@0` (3:0:0), `!registered`, `IOMatchedAtBoot`, `Gate` `-rgpuidentify`, `Status` `ok` | pass |
| P3 | PCI identity and five BARs | bus 3, device 0, function 0; 1002:744c, revision 0xc8, subsystem 1eae:7901, class 0x030000; BARs 0x10 0xC80000000/1 GiB prefetchable, 0x18 0xCC0000000/256 MiB prefetchable, 0x20 I/O 0x1000/0x100, 0x24 0xDFB00000/1 MiB, 0x30 0xDFC00000/128 KiB | pass |
| P4 | `Console` present | 2560×1440, depth 32, row bytes 10240 (no padding), 14,745,600 bytes, `Display` 1 (`GRAPHICS_MODE`); in BAR 0x10. `Base` 0xC80000001 and `Offset` 1: **bit 0 is the kernel's "physical address" flag**, not part of the address, so the framebuffer starts at offset 0 of BAR0 (#39) | pass, with a finding |
| P5 | VFCT ok, four paths, three clocks | `VFCT` ok, table 57,988 bytes, image 57,856; `VBIOS` checksum ok, ids match, part 113-… (as on the captured image), display table revision 5, 21 GPIO entries; dispclk 625,000, DCE ref 100,000, I2C ref 50,000 kHz (memory 1,125,000, engine 0); paths DP 1 A ddc 3 hpd 4 13500, DP 2 E ddc 4 hpd 5 13500, DP 3 B ddc 2 hpd 3 13500, HDMI 4 D ddc 0 hpd 1 12000 = RB-0008 | pass |
| P6 | unchanged siblings | PhxFBSquatter (`IOFramebuffer`, 30000), PhxBringup, AMDSupport (65050), NMXAccel (`IOAccelerator`), PhxDisplay, PhxDeviceControl, plus ours in its own category | pass |

**No unified-log line** from `com.ryzentosh.gpu` in that boot (only the `log` queries themselves match), as expected
above; the ioreg dictionary carried the result.

**What it establishes for later rungs:**
- An OpenCore-injected kext linked only against boot-KC libraries loads on 25G241, is matched on the GPU nub in the
  boot-KC pass, and coexists with the Vermilion stack in its own match category.
- `IOACPIPlatformDevice::getACPITableData("VFCT", 0)` returns the table from a kext at boot-KC matching time, under
  OpenCore 1.0.8 (#32's last "not done"). The in-kernel parse equals the host parse of the captured image.
- The boot console (`getConsoleInfo`) is readable at that time and is the GOP framebuffer at the start of BAR0, the
  scanout rung 2 adopts. Its `v_baseAddr` carries flag bits in the low two bits (the kernel masks them, `& ~3`; bit 0
  means physical; KDK `initialize_screen`, `PE_current_console`). Whether VermilionBoot or the booter set bit 0 in this
  boot is [I]; a run without VermilionBoot would show it. The fix in our code is #39.

## Rung 1B on the dev bench (proposal, 2026-12-06; approved and booted, result below)

Variant B of RB-0009: the same kext **without** the Vermilion stack, on the dev bench (TEST-INSTALL-CHECKLIST §8: rung
0b passed there, IONDRV drives the GPU, no Vermilion, no phxboot daemon). Written by the GPU Lead for the Root
Orchestrator, who holds the EFI lock, builds or checks the package and does the reboot.

**Why this binary.** The kext built at **60595c0**, the bytes rung 1A booted (`9a780c96…`, Info.plist `0e80282c…`, see
"Artifact"). Then the kext is the same, and what differs from 1A is the missing Vermilion stack and what follows from it: another
installation (no phxboot daemon, a different aux KC) and IONDRV attached to the GPU instead of the squatter. The two
results compare directly. The artifact was rebuilt on the bench at 60595c0 (2026-12-06, `make kext` in a `git archive`
of it) and gives exactly `9a780c96…` and `0e80282c…`. Not
from main: main builds a different binary (#34's parser changes), and #39's fix comes with the next Identify code PR.

**The change, on the dev EFI tree (Ryzentosh-EFI PR #25, d079c0c), nothing else:**
1. `EFI/OC/Kexts/RyzentoshGPU.kext` as above.
2. A new last `Kernel/Add` entry, **index 13** (after `RyzentoshSSE.kext` at 12), the same dictionary as 1A's.
3. `NVRAM/Add/7C436110-…/boot-args`: append ` -rgpuidentify`, keep the rest (also the unused `phxdebug=1`, so that only
   one thing changes): `-v keepsyms=1 debug=0x100 pci=0x8000000 ipc_control_port_options=0 phxdebug=1 -rgpuidentify`.

Unchanged and checked in d079c0c: `boot-args` in `NVRAM/Delete`, `DisableVariableWrite` true, no `DeviceProperties`, no
`Kernel/Block`, `SecureBootModel` Disabled; the tree still has its one `Kernel/Patch` (the AGDP board-id patch), inert
here because AGDP isn't loaded [I]. Nothing changes in either macOS installation.

**What it answers beyond 1A:**
- **#39:** whether the console base's bit 0 is set without VermilionBoot. Rung 1A saw `Base` 0xC80000001 next to the
  squatter; here only the booter and the kernel have touched it when we read: our `start` runs in the boot-KC pass,
  about 5 s before IONDRV can load (P2 shows the order). `getConsoleInfo` returns the kernel's current console
  description, which IOFramebuffer may replace when it takes the console [I], so the order matters.
- **The unified log:** whether `os_log` from an OpenCore-injected kext reaches the log on a clean system. Rung 1A had
  none, from no injected kext at all; the cause is unknown.
- **Coexistence with IONDRV** (instead of the squatter): our own category must leave IONDRV's attach unchanged.
- A repeat of 1A's PCI, VFCT and VBIOS results, now without Vermilion.

**Pass (all of them):**
- **P1** no panic: no file in `/Library/Logs/DiagnosticReports` (rung 0b: only the `DiagnosticLogs` folder), one kernel
  banner for the boot, `kern.bootargs` ends in `-rgpuidentify`. The same desktop as rung 0b: one WindowServer, `GPU: FB:
  1 of 1 opened`, `Software compositor activated.`; `.Display_boot` (`IONDRVFramebuffer`) still holds `IOFramebuffer`
  with `IONameMatched` `display`, score 20000. The owner's picture; without the owner, P1 covers the software side only
  (IONDRV attached, WindowServer opened it): a dark panel can't be excluded until the owner looks.
- **P2** `RyzentoshGPUIdentify` under `VGA@0` (3:0:0), `!registered`, `IOMatchedAtBoot`, **its registry entry ID below
  `.Display_boot`'s**, `Gate` `-rgpuidentify`, `Status` `ok`. (Note, 2026-12-10: `IOMatchedAtBoot` is no evidence of
  *when* an object matched, because public xnu sets it for any boot-KC personality, a late rematch included; the order
  rests on the registry entry IDs [I].)
- **P3** PCI 3:0.0 1002:744c rev 0xc8, subsystem 1eae:7901, class 0x030000, the five BARs of 1A.
- **P4** `Console`: 2560×1440, depth 32, row bytes 10240, inside BAR 0x10. **Record `Base` and `Offset` exactly**: an
  even base answers #39 as "the flag came from the Vermilion boot", an odd one as "the booter or kernel sets it".
- **P5** `VFCT` ok; `VBIOS` paths equal RB-0008's four, the three clocks equal.
- **P6** exactly three children of the GPU nub: `AMDSupport`, `.Display_boot`, ours.
- **Recorded, not judged:** whether the `com.ryzentosh.gpu` log lines appear.

**Fail, hardware side** (panic, hang, dark, or a desktop unlike rung 0b's; **no ssh 10 minutes after the restart counts
as one**, since a hang and a panic loop look the same from outside): the dev EFI is the BIOS default, so a panic repeats
at every boot; the bench is unreachable until the owner picks the USB with F8. Then the daily installation is reachable
over ssh again, and the Orchestrator restores the dev EFI's `EFI/OC.prev` from there. **Preconditions:** the staging
creates `EFI/OC.prev`; the USB stick is attached and the owner can press F8 within the window, or the Orchestrator accepts
that the bench stays down until then; on that path the daily boots, and its daemon's pre-start hook mounts every EFI
partition and runs staged files, so nothing may be staged under `vermilion/` on the dev ESP either (see "Risks for the
known-good"). **Fail, software side** (P2 to P6, boot otherwise normal): no rollback needed; evidence into the PR.

**Evidence the Lead collects over ssh, read-only, right after the boot** (the bench sleeps after 10 minutes idle, and a
failed wake under IONDRV, never tested, is not judged as a 1B result): `ioreg -a -l -r -c RyzentoshGPUIdentify` and `ioreg
-l -w0 -r -d2 -n VGA@0` into `logs-local/rung1b/`; `/usr/bin/log show --last boot --style compact --predicate
'subsystem == "com.ryzentosh.gpu"'`; the §3 script of TEST-INSTALL-CHECKLIST for P1. The result goes here and into
TESTPLAN T-0012.

**Afterwards:** the dev EFI goes back to d079c0c, so the bench is rung 0b's baseline again, unless the Orchestrator wants
to keep the kext, gated, for the Q4 test (TEST-INSTALL-CHECKLIST §6 item 6).

## Rung 1B result (boot of 2026-12-06 22:24:49 CET, 21:24:49Z): passed, P1 with one deviation

Staged by the Orchestrator under the EFI lock as Ryzentosh-EFI PR #26 (head 733c800; live tree 763f63cb… → 9512cfd0…,
equal to the EFI Lead's dry run; `EFI/OC.prev` = 763f63cb…, i.e. d079c0c), restarted through `ryzentosh-priv` at
21:23:57Z, ssh back at 21:25:11Z. The Lead ran the evidence script over ssh at 21:25:35Z, 46 s after boot (read-only;
output in the control plane's `logs-local/rung1b/boot-20261206-212449Z/`, not in git) and ran the checker: P2–P6 pass,
**P1 fails on the one file in `DiagnosticReports`**; the Lead judges P1 as passed with a deviation (see the row), and the
Orchestrator accepted it ("isn't a 1B finding", 2026-12-06). On the boot before (no kext) the checker had failed P2–P6
and P1's gate. The checker tests P1, P2 and P6 and only the presence of P3–P5's data; the values of P3–P5 were compared
by hand with 1A's row. It doesn't separate the two `VGA@0` nubs for P6 or test `!registered` for P2; both were read by
hand.

| | Criterion | Seen [V] | |
|---|---|---|---|
| P1 | no panic; rung 0b's desktop; IONDRV unchanged | `kern.bootargs` ends in `-rgpuidentify`; the boot was up and answering 46 s after `kern.boottime`; no panic report. One WindowServer (one PID): "Server is starting up" 22:24:52.579, `GPU: FB: 1 of 1 opened` 55.768, `Software compositor activated.` 57.081 (3.2 s from "Server is starting up"; rung 0b 3.1 s by the same measure). `.Display_boot` holds `IOFramebuffer`, `IONameMatched` `display`, score 20000. **Deviation from the criterion's wording:** `/Library/Logs/DiagnosticReports` holds one `shutdown_stall_…` report named 22:24:02 (mtime 22:24), 47 s before `kern.boottime`, i.e. from the shutdown of the previous boot (d079c0c, no kext); the folder was still empty at the no-kext control at 22:12. A spindump binary, not read (needs root). The restart that ended this boot wrote a second one (22:27:02), so every helper restart on the bench leaves one, with or without our kext. The owner's picture isn't confirmed: P1 covers the software side | pass with a deviation (software side) |
| P2 | object, read order | `RyzentoshGPUIdentify` under `VGA@0` (3:0:0), `!registered`, `IOMatchedAtBoot`, `Gate` `-rgpuidentify`, `Status` `ok`; **registry entry ID 0x1000003ab, below `.Display_boot`'s 0x100000578** (and `AMDSupport`'s 0x100000577; the nub is 0x1000002f3): our object was created in an earlier pass, so its `start` read the console before IONDRV existed [I from the IDs] | pass |
| P3 | PCI identity and five BARs | 3:0.0, 1002:744c, revision 0xc8, subsystem 1eae:7901, class 0x030000; BARs 0x10 0xC80000000/1 GiB prefetchable, 0x18 0xCC0000000/256 MiB prefetchable, 0x20 I/O 0x1000/0x100, 0x24 0xDFB00000/1 MiB, 0x30 0xDFC00000/128 KiB: equal to 1A | pass |
| P4 | console | 2560×1440, depth 32, row bytes 10240, 14,745,600 bytes, `Display` 1, in BAR 0x10; **`Base` 0xC80000001, `Offset` 1**, as in 1A | pass |
| P5 | VFCT and VBIOS | `VFCT` ok, table 57,988 bytes, image 57,856 (as 1A); checksum ok, IDs match, display table revision 5, 21 GPIO entries; dispclk 625,000, DCE ref 100,000, I2C ref 50,000 kHz (memory 1,125,000, engine 0); paths DP 1 A ddc 3 hpd 4 13500, DP 2 E 4/5 13500, DP 3 B 2/3 13500, HDMI 4 D 0/1 12000 = RB-0008 | pass |
| P6 | children of the GPU nub | exactly `AMDSupport`, `.Display_boot`, `RyzentoshGPUIdentify` | pass |
| log | recorded | **no line found**: by subsystem `com.ryzentosh.gpu` at 46 s [kept]; afterwards, over the whole boot's window, by message text, sender image and subsystem [kept in `logs-local/rung1b/followup-20261206.txt`]; in the kernel buffer (`ryzentosh-priv dmesg`, 0 hits) [not kept; whether the buffer still reached back to boot-KC matching wasn't checked] | recorded |

**What it establishes:**
- **#39 answered:** bit 0 of the console base is set without any Vermilion kext, and it was read before IONDRV took the
  console (P2). So it is set before the graphics stack loads, by OpenCore, boot.efi or the kernel (the other injected
  kexts of the boot-KC pass weren't examined), as the kernel's own `& ~3` mask suggests; the fix in our code (strip the low
  two bits before placing the console) stays as planned for the next Identify code PR.
- **No `os_log` line from our injected kext was found** in 1A or 1B, although the calls are default-level `os_log` on
  the executed path (`RyzentoshGPUIdentify.cpp` at 60595c0, with `os_log_create("com.ryzentosh.gpu", "identify")`) and
  the ioreg dictionary is complete. Whether the entries are missing or stored but not decodable (the kext is in no
  on-disk collection) isn't investigated. Our identify kext uses only `os_log`, no `IOLog`. Later rungs keep the ioreg
  dictionary as primary evidence; the next Identify code PR adds `IOLog` for bring-up evidence (Orchestrator agrees),
  which `ryzentosh-priv dmesg` can read.
- The identify kext coexists with IONDRV and AMDSupport in its own category, and the GOP scanout, PCI identity and the
  VBIOS read are the same with and without the Vermilion stack. One user-space difference: `system_profiler
  SPDisplaysDataType` names our object at the end of the display's path, where rung 0b had `AMDSupport`; everything
  else in its output is equal [V]. Why it picks that child is [I].
- For later criteria: "no panic" should read "no report newer than `kern.boottime`, no `*.panic`", since helper restarts
  leave shutdown-stall reports.

**Afterwards [V, Orchestrator]:** rolled back with `efi-stage --rollback --apply` to d079c0c (live tree 763f63cb…; 1B kept as
`EFI/OC.bad`, 9512cfd0…), restart at 21:26:57Z, boot-args without `-rgpuidentify`. EFI lock released.

## Rung 1C on the dev bench (proposal, 2026-12-06): #39's fix, `IOLog`, and ADR-0001 Q7a

The identify kext at version 0.1.1 (this PR): `Base` without the flag bits and `BaseFlags` (#39), every log line also
through `IOLog`, a `GateProperty` entry (does a `DeviceProperties` property `rgpu-gate` sit on the nub at `probe` and at
`start`, with which class and length?), and a **second personality gated by `IOPropertyMatch` on that property** (own
match category), so passive matching on the property is tested directly, as option (b)'s gate would use it. Approved in
principle by the Orchestrator. **Binary** (built on the bench at 0b2d987, 2026-12-06; Fable "ready for head 0b2d987"):
`Contents/MacOS/RyzentoshGPU` `eca46be821364c02345e491ed0e683995b2266ebd2ecb35599d6046e3438e4d8`, `Contents/Info.plist`
`ef66e9fbf59235cb72d5043ea20866d6eaa309971d31f4b18c0dea8fb5e43d17`; `symbols` 309 exported, `kclink` with OpenCore 1.0.8
(6fe4d15c): injected, 309 of 309 imports resolved, none to address 0. Later docs-only commits don't change it (`git diff
0b2d987 -- src tests tools Makefile` is empty). **Two boots, one change each** (the rule is one change per boot):

**Who stages and boots (as of 2026-12-10):** per ADR-0008 and the shared skill's `references/efi-and-boot.md`, the PR
thread's tester stages the candidate under the EFI lock for this PR, and the owner boots it. The Orchestrator no longer
stages or holds the lock. Where this section says "as rung 1B", staging and restoring `EFI/OC.prev`
(`tools/efi-stage --rollback --apply --pr <PR>`) are that tester's, from a session of the same PR. The 1C-a result below
records how that boot was staged at the time.

| Boot | Dev EFI change (on d079c0c) | What it shows |
|---|---|---|
| **1C-a** | the 0.1.1 kext at `Kernel/Add` index 13 and ` -rgpuidentify` (as 1B, new binary) | the fixed `Console` (`Base` 0xC80000000, `BaseFlags` 1, `Offset` 0); whether our lines appear in the kernel buffer, and how often each; **one** object (`Personality` `plain`) with `GateProperty` `AtProbe` and `AtStart` **false**; no `gated` object (the negative control) |
| **1C-b** | 1C-a plus one `DeviceProperties/Add` entry for the GPU: path `PciRoot(0x0)/Pci(0x1,0x1)/Pci(0x0,0x0)/Pci(0x0,0x0)/Pci(0x0,0x0)`, key `rgpu-gate`, `<data>AQ==</data>` (one byte, 0x01) | **two** objects, `plain` and `gated`, both with `GateProperty` `AtProbe` and `AtStart` **true**, `Class` OSData, `Length` 1: Q7a answered for the boot-KC pass, for both a read and passive matching |

The device path follows the GPU's IOService path on the bench, `PCI0@0/AppleACPIPCI/GPP0@1,1/IOPP/SWUS@0/IOPP/SWDS@0/IOPP/VGA@0`
[V, `system_profiler` in rung 0b]: root port 1.1, then the card's upstream and downstream switch ports (0.0 each), then
the GPU (0.0). Whether OpenCore resolves it to this nub is what 1C-b shows.

**Pass, 1C-a:** P1 to P6 as in 1B, with P1 checked as "no report newer than `kern.boottime`, no `*.panic`" (helper
restarts leave shutdown-stall reports), P4 as `Base` 0xC80000000, `BaseFlags` 1, `Offset` 0, and P6 as exactly
`AMDSupport`, `.Display_boot` and one `RyzentoshGPUIdentify`; **P7** that object's `Personality` is `plain`, its
`GateProperty` has `AtProbe` and `AtStart` false and `Class` `none`, and no `gated` object exists; **P8 (control)**
`ioreg` after login shows no `rgpu-gate` on the GPU nub. Recorded: the `RyzentoshGPU: identify:` lines in
`ryzentosh-priv dmesg` (and whether the kernel buffer still reaches back to the boot-KC pass: the line `identify: start`
or the kernel banner in it), and in the unified log. **Read `ryzentosh-priv dmesg` first** (the buffer wraps), record
its first timestamp or the kernel banner, and for each `RyzentoshGPU: identify:` message whether it appears once or
twice: `os_log` and `IOLog` may both write it there [I], so a hit doesn't show that `IOLog` works where `os_log` didn't.
If `sysctl -a` lists an `oslog` unresolved-message counter on 25G241, record it (read-only). `system_profiler` may name
either of our objects as the display path's last child: recorded, not judged.
**Pass, 1C-b (all of them):** P1 to P5 as in 1C-a, and:
- **P2 for both objects**, each with a registry entry ID below `.Display_boot`'s, **and the gated object's ID close to
  the plain object's** (for scale, 1C-a: plain 0x100000393, `.Display_boot` 0x100000581). This is the timing half of the
  Q7a answer: the gated object was created in the boot-KC pass with the plain one, not in a later rematch [I, from entry
  IDs being handed out in creation order]. `IOMatchedAtBoot` is not evidence of when an object matched: public xnu sets
  it for any boot-KC personality, so a late rematch carries it too.
- **P6** as in 1C-a, but with **two** `RyzentoshGPUIdentify` objects.
- **P7** one `plain` and one `gated`, each with `AtProbe` and `AtStart` true, `Class` `OSData`, `Length` 1.
- **P8 (positive control)** `ioreg` after login shows `rgpu-gate` = <01> on the GPU nub.
- **P9 (picture and IONDRV unchanged)** the owner's picture and P1's IONDRV facts are as in 1C-a. The property is meant
  to be ours and inert: no `AAPL,` prefix, nothing IONDRV, AMDSupport or AGDP reads [I]. **A picture or IONDRV change in
  1C-b would mean another driver reads it: roll back,** whatever the other criteria show.

How to read the other outcomes (none of them is a pass). For any P8 failure, check `device-properties` on the GPU's
ACPI node.
- P8 fails and the kext didn't see the property either (the plain object's `AtProbe` and `AtStart` false, no gated
  object): the path or the injection is wrong [I]; the boot says nothing about Q7a.
- P8 fails but the kext saw the property (`AtProbe` or `AtStart` true, or a gated object exists): record what the kext
  saw; why `ioreg` after login disagrees is then open.
- P8 passes, the plain object's `AtProbe` and `AtStart` both false: the property arrives after the boot-KC pass [I]. A
  gated object may then still appear from a later rematch, with an entry ID above `.Display_boot`'s; that is "late".
- The plain object's `AtProbe` false and `AtStart` true: the property arrived between its `probe` and its `start`, so it
  wasn't there when that object was matched. Record whether a gated object exists, and its entry ID.
- The plain object sees a property of a different `Class` or `Length` and **no gated object exists:** a value mismatch
  (the gated personality's `IOPropertyMatch` asks for the one byte <01> as data) [I], not a personality-side fault.
- The plain object sees the property as expected (`AtProbe` true, `OSData`, `Length` 1, <01> in `ioreg`) and **no gated
  object exists:** the fault is on the personality side (OpenCore's re-export of the Info.plist, or the catalogue's
  matching) [I], not the property; a fail of the gated personality, recorded as such.

**Fail and way back:** as rung 1B (the dev EFI is the BIOS default; a hardware-side failure needs the owner at F8 → USB;
then `EFI/OC.prev`). Q7b (an aux personality against IONDRV) is not part of this; it waits for the approval question.

## Rung 1C-a result (boot of 2026-12-06 23:41:09 CET, 22:41:09Z): passed

Staged by the Orchestrator under the EFI lock as Ryzentosh-EFI PR #27 (head a20f864; live tree 763f63cb… → 53fa84fc…,
equal to the dry run; `EFI/OC.prev` = 763f63cb…, d079c0c; config `fd27d725…` in the repository, identical to 1B's),
restarted at 22:40:14Z, ssh back at 22:41:33Z. The Lead ran `rgpu-1c-evidence.sh` (read-only; the kernel buffer first)
at 22:41:49Z, 40 s after boot; output in the control plane's `logs-local/rung1c/boot-20261206-224109Z-1ca/`, not in git.
Kext `eca46be8…` (0b2d987).

| | Criterion | Seen [V] | |
|---|---|---|---|
| P1 | no report newer than boot, no panic; rung 0b's desktop | `kern.bootargs` ends in `-rgpuidentify`; one kernel banner; the newest report is a shutdown stall from 23:40:19, before `kern.boottime` 23:41:09 (`ls -laT`), no panic file. One WindowServer: "Server is starting up" 41:12.531, `GPU: FB: 1 of 1 opened` 41:15.629, compositor 41:16.942. `.Display_boot` holds `IOFramebuffer`, display, 20000. The checker printed FAIL: the evidence script's filter took `usec` for `sec` from `kern.boottime` and listed every report as new; fixed after this boot (the filter now gives none for this boot) | pass |
| P2 | one object, read order | one `RyzentoshGPUIdentify`, `Personality` `plain`, `Status` ok, `IOMatchedAtBoot`, entry ID 0x100000393 below `.Display_boot`'s 0x100000581 | pass |
| P3 | PCI | 3:0.0, 1002:744c, revision 0xc8, five BARs as in 1A/1B | pass |
| P4 | console, #39 | **`Base` 0xC80000000, `BaseFlags` 1, `Offset` 0**, BAR 0x10, 2560×1440×32, row bytes 10240, 14,745,600 bytes | pass |
| P5 | VFCT and VBIOS | VFCT ok; paths DP 1 A 3/4 13500, DP 2 E 4/5 13500, DP 3 B 2/3 13500, HDMI 4 D 0/1 12000 = RB-0008; dispclk 625,000 kHz | pass |
| P6 | children of the 3:0:0 nub | exactly `AMDSupport`, `.Display_boot`, `RyzentoshGPUIdentify` | pass |
| P7 | gate property, no gated object | `GateProperty` `AtProbe` false, `AtStart` false, `Class` `none`; no `gated` object | pass |
| P8 | negative control | no `rgpu-gate` on the nub in ioreg | pass |
| log | recorded, not judged | **no `RyzentoshGPU` line in the kernel buffer**, read 40 s after boot: the buffer had already wrapped (its first lines are sandbox messages from after login) [V for the wrap], so this boot shows neither that the boot-KC pass's lines reach the buffer nor that they don't. No line in the unified log. No `oslog` sysctl counters on 25G241 | recorded |

**What it establishes:** #39's fix works on hardware (the console is placed at offset 0 of BAR0); the plain personality
behaves as in 1B with the new code; without the property neither the read nor the gated personality sees anything (the
negative control for 1C-b). Whether this kext's lines reach the kernel buffer is recorded, not judged, and has no
hardware evidence: on this verbose boot the buffer had wrapped before ssh was up. Log lines aren't available as evidence
here, and the ioreg dictionary remains the record.

## Rung 1C-b result (boot of 2026-12-11 01:19:33 CET, 00:19:33Z): passed

Staged under the EFI lock and booted from the internal ESP. The live tree was `36b9bd07…`, the one the bench dry run of
Ryzentosh-EFI PR #28 (draft, head 6cea74c) gave: 1C-a's configuration plus the one `DeviceProperties/Add` entry above.
`EFI/OC.prev` was `8cfcbadf…`. Kext `eca46be8…` (0b2d987), loaded as `com.ryzentosh.gpu` 0.1.1. Evidence was collected
with `rgpu-1c-evidence.sh` about 35 s after boot (read-only); output in the control plane's
`logs-local/rung1c/boot-1cb-20261211-012009/`, not in git. The checker (`b`) passes P1 to P8; P9's picture is the
owner's observation.

| | Criterion | Seen | |
|---|---|---|---|
| P1 | no report newer than boot, no panic; rung 0b's desktop | [V] `kern.bootargs` ends in `-rgpuidentify`; one kernel banner; no report newer than `kern.boottime` (the newest is a shutdown stall from 01:18:47, before it), no panic file. One WindowServer: "Server is starting up" 19:34.607, `GPU: FB: 1 of 1 opened` 19:37.586, compositor 19:38.898. `.Display_boot` holds `IOFramebuffer`, display, 20000 | pass |
| P2 | both objects, read order | [V] two `RyzentoshGPUIdentify` under `VGA@0` (3:0:0), both `!registered`, `IOMatchedAtBoot`, `Gate` `-rgpuidentify`, `Status` `ok`. Registry entry IDs: nub 0x1000002f1, `plain` 0x100000395, `gated` 0x100000396, `AMDSupport` 0x100000592, `.Display_boot` 0x100000593. So the gated object was created with the plain one, in the same early pass and before IONDRV's [I, from the ID order] | pass |
| P3 | PCI | [V] both objects' `PCI` dictionaries equal 1C-a's | pass |
| P4 | console | [V] both equal 1C-a's: `Base` 0xC80000000, `BaseFlags` 1, `Offset` 0, BAR 0x10, 2560×1440×32, row bytes 10240 | pass |
| P5 | VFCT and VBIOS | [V] both objects' `VFCT` and `VBIOS` dictionaries equal 1C-a's | pass |
| P6 | children of the 3:0:0 nub | [V] exactly `AMDSupport`, `.Display_boot` and two `RyzentoshGPUIdentify` | pass |
| P7 | gate property seen by both | [V] `plain` and `gated`, each with `GateProperty` `AtProbe` true, `AtStart` true, `Class` `OSData`, `Length` 1 | pass |
| P8 | positive control | [V] `rgpu-gate` = <01> on the GPU nub in ioreg after login | pass |
| P9 | picture and IONDRV unchanged | The owner: "it looks like before ... no weird glitches". The missing wallpaper and the like are the existing state without acceleration, not from this boot. IONDRV's facts as in 1C-a [V, P1] | pass (owner's observation) |
| log | recorded, not judged | **No `RyzentoshGPU` line in the kernel buffer** (`ryzentosh-priv dmesg`), which had already wrapped when read about 35 s after boot. **No line from the kext in the unified log**: the query's only matches are `kernelmanager_helper` failing to load the bundle from its history (left from Q4) and the query itself. No `oslog` sysctl counters. `system_profiler` names a `RyzentoshGPUIdentify` object as the display path's last child | recorded |

**What it establishes:** ADR-0001 **Q7a: yes, for the boot-KC pass.** OpenCore puts the `DeviceProperties` entry on the
GPU nub at the path above; `rgpu-gate` is there at `probe` and at `start` (OSData, one byte), and a personality gated by
`IOPropertyMatch` on it matches. That the gated personality matched in the same pass as the plain one is [I] from the
entry ID order. 1C-a, the same kext without the property, is the negative control: no property seen and no gated object.
Not covered: the auxiliary-KC pass and matching against IONDRV by score (Q7b).

**Afterwards:** rolled back to the previous tree (`8cfcbadf…`, config `a0ac6014…`), which has no `rgpu-gate` and no
RyzentoshGPU entry or file; the 1C-b tree is kept as `EFI/OC.bad` (`36b9bd07…`). EFI lock released.

