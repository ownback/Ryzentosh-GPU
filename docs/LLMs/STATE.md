# STATE: Ryzentosh-GPU

## 2026-12-10 — PR #19 (ADR-0001 amendment), Developer claude-opus-5-5

- PR #19 (`research/m1-display-adr`, draft) is rebased on main (20f62af) and carries ownback/Ryzentosh#41. ADR-0001 stays **proposed**; the 2026-12-10 amendment is **not reviewed** (claude-fable-5-2 pass pending).
- Folded in from the #41 Apple RE report, with tags ([S] = IOGraphics-600 source and [P] = unchecked prior art added to the legend): required-method list and one framebuffer per connector (Decision 2; `connectionChange` is not an IOFramebuffer method); mode/VRR path through CoreDisplay, `IOFBTimingRange` plan withdrawn as unknown, EDR through IOPresentment selector 0x713 → `'dsdp'` so EDR needs an AGDC path (Decision 3; affects ownback/Ryzentosh#45, #52); publish point (Decision 5); the family's `'dci '` → `'wsch'`/`'wsed'` hot-plug path (Decision 7); ladder state and safe first rungs (Decision 9).
- The bench RE couldn't run (bench offline 2026-12-10). Open questions R1 to R8 in the ADR, with the rung each blocks: vtable order, late-framebuffer discovery and the CoreDisplay "AMD" class-name check → rung 2; SkyLight compositor choice → 9; `extSetProperties`/`setDetailedTimings` → 5; "Unable to acquire map" and AGDC/AMDSupport superclasses → 7; hot-plug path and replug capture → 8; IOMobileFramebuffer → nothing.
- Owner decision points in one ADR section: A (Decision 1, (b) or (c), stays open until Q7a from rung 1C-b on PR #55 and Q7b; the approval question unblocks Q7b), B (firmware source and delivery), C (auto-revert channel for rungs 5 to 7; the `efi-and-boot.md` "no SSH" line conflicts with the bench's ssh use, flagged for the owner).
- Class name for the IOFramebuffer subclass: not chosen until R3 is answered.
- Next: Fable review of PR #19's head, then the Architect asks the owner points A to C. The bench RE runs in the same macOS session as rung 1C-b when the bench is back.

## 2026-12-09 — Workflow policy sync

- Instruction files now follow the central ADR-0007 workflow: this component thread is led by a Project Architect; implementation, testing, and independent review are delegated as scoped roles.
- Human issues stay in this component repository. AI-discovered cross-project issues are tracked in `ownback/Ryzentosh` and target this component.
- Driver plans requiring Apple behavior/interface knowledge need a reverse-engineering report before planning; fresh PR threads use concise handoffs.
- No product code, issue, PR, or hardware state was changed in this policy sync. Earlier state below is preserved as the component status snapshot.

Updated: 2026-12-06 ~23:00 CET by the Project Lead (claude-opus-5-5 / xhigh), on the Dell; the bench runs on the dev Mac over ssh. RB-0006, RB-0007, RB-0008, RB-0004c/d and ADR-0001 come to main with PR #19 (`research/m1-display-adr`). Control-plane issue: ownback/Ryzentosh#2. ADR-0004 was decided 2026-11-28: option A (own Metal stack, AMFI relaxed as narrowly as possible).

## Session handover (2026-12-06 ~23:45 CET), from branch `research/m1-display-adr` (historical; superseded where the 2026-12-10 section says so)

**Open PRs of this Lead, all waiting on the Lead unless noted:**
- **#54** merged (squash 2ba997c, 2026-12-06). Was `docs/q4-q7` (head 12753b6, docs): Q4 result (TEST-INSTALL-CHECKLIST §9, T-0013) and Q7 split (§10). Fable "ready after small fixes"; **all fixes applied** (healing qualified, the EFI's other kexts, the click, Decision 5 within-boot numbers, restore conditions, gated personality and positive control for rung 1C, nits). CI green, CLEAN; **handed to the Orchestrator to merge** (2026-12-06 ~23:55).
- **#55** `feat/identify-1c` (head 1ba407d, draft, worktree `identify-1c`): identify kext 0.1.1, Fable "ready for head 0b2d987" (later commits docs only; `git diff 0b2d987 HEAD -- src tests tools Makefile` empty). Binary `eca46be8…` / Info.plist `ef66e9fb…`. **Rung 1C-a passed** (boot 2026-12-06 22:41:09Z, EFI #27): one plain object, `GateProperty` false, no gated object, console at offset 0 (#39 fixed on hardware); kernel buffer wrapped before ssh (log lines "not observable" on this bench, agreed with the Orchestrator); rolled back to 763f63cb. Recorded in RUNG1-CANDIDATE and T-0014. **1C-b spec sent** (~22:55Z): config `72b8f3ad…` = 1C-a plus `DeviceProperties/Add` `PciRoot(0x0)/Pci(0x1,0x1)/Pci(0x0,0x0)/Pci(0x0,0x0)/Pci(0x0,0x0)` → `rgpu-gate` = data 0x01; same kext; P1–P8 with the interpretation branches. **Waiting for:** the EFI Lead's PR, and the boot after the WIRELESS soak (~2 h from 22:55Z). **Then:** evidence right after boot (`logs-local/rung1c/tools/rgpu-1c-evidence.sh`, report filter fixed: it took `usec` for `sec`), `rgpu-1c-check.py <dir> b`, verdict to the Orchestrator, record in #55, then Fable on #55's final head and the merge. Q7b stays parked (approval question).
- **#19** `research/m1-display-adr` (draft, this branch): ADR-0001 plus RB-0006/0007/0008/0004c/d. 5406686 added "State of the questions (2026-12-06)" and the Decision 5 timing; not reviewed again. Stays draft until the owner has seen it; its head needs a whole check before a merge.

**Bench:** shared with the WIRELESS Lead; ask the Orchestrator before any bench step; post a heads-up before `kext` subcommands that call `kmutil` (on-screen alerts). The bench is at the stock aux KC (`119bfd4b…`); kernelmanagerd's history still names `com.ryzentosh.gpu`. Staged bundle and output folders under `/Users/Shared/` are inert. Raw evidence of today: control plane `logs-local/test-install/`, `logs-local/rung1b/`, `logs-local/q4/`.

**Delegations in flight:** none.

**Git identity (owner's decision 2026-12-06):** fix forward only; the Dell's Ryzentosh repos now use `ownback` and the GitHub noreply address; branches pushed earlier keep the old address, no rewrite.

## Now
Research, host code, and rung 1A's read-only identify kext (loaded once, 2026-12-04). No driver yet; ADR-0001 Decision 1 waits for the owner.

| Item | Where | State |
|---|---|---|
| CI on main | run 46657071279 (#27) | Attempt 1 had no runner: the job was never picked up (0 steps). No code was involved. Attempt 2 (2026-12-01): **success** |
| EDID/CTA/DisplayID parser, mode list, link planner, host tests (#17) | PR #18, squash 2d3cb13 on main | **merged 2026-12-01**; #17 closed |
| RB-0006 display ground truth (#15), RB-0007 25G241 facts (#16), ADR-0001, RB-0004c/d, RB-0008, FairPlay checklist | PR #19 (docs, draft), branch `research/m1-display-adr`, rebased on main 2026-12-10 | Fable: "**ready for 64a6fde**" = fit to be shown to the owner as "Decision 1 is not ready for a decision". The 2026-12-06 Q-table update and the 2026-12-10 amendment are not reviewed; Fable pending. **Stays draft: the owner sees it first** |
| PR #24 (#20) VRR/HDR10 variants, Apple timing structures, follow-ups of #18 | squash d0f3689 on main | **merged 2026-12-01**; #20 closed. `feat/20-timing-twins` may be deleted. Its mode IDs had a real defect (#28), fixed in #26 |
| PR #26 (#21, #28) FRL rate selection; mode IDs below IOGraphics' alias bit | squash fb5bcec on main | **merged 2026-12-01**; #21, #28 closed. Open from it: #29 (FRL rules no test pins), #30 (user-space handling of mode IDs, first-framebuffer checklist) |
| PR #25 (#22) HDR metadata packets | squash 16ba8d1 on main | **merged 2026-12-01**; #22 closed. `feat/22-hdr-metadata` may be deleted. Open contract: #31 |
| PR #27 (part of #23) VBIOS path parser, tests | squash 1bea4e7 on main | **merged 2026-12-01**; #23 stays open. Follow-ups: #32 |
| Bridge task 0006 (HDMI HDR@240 4:2:2, measured bpc, GravityMark repeats) | control plane `tools/bridge/inbox/0006` | drafted by this Lead; the owner decides when |

## Dev bench (2026-12-06, this Lead)
The test installation is now the permanent **dev bench**: macOS "Ryzentosh" 25G241 on the container on disk0s3, booted
by default by the internal dev EFI (Ryzentosh-EFI PR #25, d079c0c: C′ without Vermilion). Access from the Dell: the
ssh alias `ryzentosh-dev` (address and host key in the control plane; key login, user without general sudo; `ryzentosh-priv` as on the daily,
which mounts the ESP read-write, so not used for reading). Repos there are read-only clones; GitHub writes stay on the
Dell; nothing private goes into the bench's clones. Each candidate boot is the Orchestrator's decision.

| Item | Where | State |
|---|---|---|
| **Rung 0b (T-0011)** | TEST-INSTALL-CHECKLIST §8 | **passed** (boot 2026-12-06 21:05:44): IONDRV `.Display_boot` by name, score 20000, one mode 2560×1440×32 = rung 1A's console, one WindowServer, software compositor, no EDID. Q3: WindowServer starts 2.5 s before the system KC and opens the framebuffer 0.77 s after it. Q4 baseline: the aux KC already holds HighPoint IOP/RR and AppleMobileDevice. Q6 pass. Also: `AMDSupport` on the GPU in its own category; AGDC loaded, AGDP not; no accelerator, no Metal; iGPU off in the BIOS; Gen4 x16. GOP mode list not readable from macOS. Raw output: control plane `logs-local/test-install/20261206-215554/` |
| **Rung 1B (T-0012)** | RUNG1-CANDIDATE "Rung 1B result" | **passed, P1 with one deviation** (boot 2026-12-06 21:24:49Z, Ryzentosh-EFI PR #26 staged by the Orchestrator): P1 (software side) to P6; our object read the console before IONDRV. **#39 answered:** the console base's bit 0 is set before the graphics stack loads. **No `os_log` line** from the injected kext was found (1A and 1B). Every helper restart leaves a shutdown-stall report (deviation accepted by the Orchestrator). Evidence: control plane `logs-local/rung1b/`. Dev EFI rolled back to d079c0c [V, Orchestrator] |

## ADR-0001 rung 1 (second GPU Lead, 2026-12-04, claude-opus-5-5)
Brief from the Root Orchestrator (thread a7693a13…): get rung 1 ready for a candidate boot; build and host checks only,
no load, no ESP, no reboot. **Merged as #36 (squash 91cb670, 2026-12-04)**, after hosted CI on 60595c0 was green.

| Item | Where | State |
|---|---|---|
| phxboot read-through (Decision 6) | `docs/LLMs/re/RB-0009-phxboot-readthrough.md` | **Rung 1 runs next to VermilionBoot** (variant A): the daemon's inputs (two boot-arg patterns, five ioreg checks, the PhxBringup user client) aren't touched, so the boot is a known-good boot plus our kext. Variant B (without VermilionBoot) is written down; it is where the Decision-6 exposure sits. Rung 1 A belongs on the known-good's installation, not the test installation (disk0s5) |
| Kext | `src/controller/`, `src/kext/`, `make kext` | `RyzentoshGPUIdentify`: own category, `-rgpuidentify` gate, `-rgpuoff` kill switch; IORegistry + VFCT (via the GPU's `IOACPIPlatformDevice`) + boot console; no hardware access. No BAR5 reads: register offsets need IP discovery or hard-coded bases, and the daemon gates blocks at run time. Removal issue #35 |
| Checks | `make test kextcheck analyze kext symbols kclink` | all pass; kclink: TestKextInject from OpenCore 1.0.8 (deployed) on a copy of the 25G241 boot KC, 305/305 imports resolved, none to 0 (negative control: a missing data import still says "injected - Success", so the 0-check matters). Binary identical from any path, no paths in it |
| Review | claude-fable-5-2 / high | At b87205b "ready after small fixes": 1 blocking (the 120-byte `reg` was refused by a 64-byte copy buffer, so the location would be lost), 4 should-fix, 6 nits; all applied in 30af8d2. Delta pass: **"ready for 30af8d2"** (this wording fix after it). Evidence is the ioreg dictionary: no unified-log event of any OpenCore-injected kext was found on this machine |
| EFI candidate | `docs/LLMs/RUNG1-CANDIDATE.md` | C′ tree (Ryzentosh-EFI d802e4f) + one `Kernel/Add` entry + ` -rgpuidentify`; `boot-args` is in `NVRAM/Delete` there. Expected log lines, pass P1-P6, fail paths |
| Kernel facts | INTERFACES.md "Rung 1 identification" | `getACPITableData` is protected on the platform expert, public on `IOACPIPlatformDevice` and returns a borrowed OSData; PCI property cells are little-endian; both vtable slots used match the KDK |
| Test-installation checklist | `docs/LLMs/TEST-INSTALL-CHECKLIST.md`, merged as #38 (ec5c08b) | For the disk0s5 installation (Ryzentosh-EFI PR #22): what its first boots observe for rung 0b and Q1-Q7, a read-only observation script (a copy ran on the daily installation, 11 s, no errors), and the 13 items rung 2 needs before code starts. Q1/Q2 aren't answered there; Q4/Q5/Q7 get baselines; Q7 needs a proposed probe kext (two NULL-returning personalities, IONDRV still attaches). Lead's view: test boots by route (i) windows, kexts into the test aux KC only from inside that installation. No ADR text changed, so no Fable pass. **Orchestrator (2026-12-04): agreed;** route (i), kexts from inside, the reporter's ESP step read-only or skipped go into RB-TEST-INSTALL with the EFI Lead before the window. The Q7 probe is a later, separately reviewed PR, after rung 0b |
| **Rung 1A boot (T-0010)** | `docs/LLMs/RUNG1-CANDIDATE.md` "Result", PR #40 | **Passed** 2026-12-04 (boot 22:44:22, from internal, EFI PR #24; rolled back to C′ right after): P1 to P6 all pass, read from the ioreg dictionary (raw dump in the control plane's `logs-local/rung1a/`, not in git); no unified-log line, as expected. `getACPITableData("VFCT", 0)` works from a kext at boot-KC matching (#32's last "not done"). The console is the GOP framebuffer at offset 0 of BAR0, 2560×1440×32, row bytes 10240. **Finding #39:** the console base's bit 0 is the kernel's physical-address flag (KDK `initialize_screen`: `& ~3`), and our code publishes it as part of the address (`Offset` 1); fix with the next Identify code PR |

Next: rung 1 is done. Rung 1A's kext is not in the daily tree. Then the test-installation window (rung 0b, checklist
above; the Orchestrator folds route (i), kexts from inside the test installation and the reporter's ESP step into
RB-TEST-INSTALL first). Later: the Q7 probe as its own reviewed PR, after rung 0b; #39 with the next code PR that
touches Identify.

## Follow-up issues (this Lead, from 2026-12-01 late, in this order)
### #29 FRL tests and hardening
Merged: PR #33, squash fca43ef. Every rule named in the issue and the ones its Fable check found next to them have a test; TMDS character rates are rounded up.

### #32 VBIOS assumptions and tests
Merged: PR #34, squash 9f6ad9e (2026-12-04, after #36; rebased on 91cb670, parser code identical to the reviewed head). Fable claude-fable-5-2/high "ready" on the final code. A DDC id is looked up in the whole GPIO table (content revision byte 1, any format revision), the copy holds 64 entries, `gpioTableEntries` gives the table's count. `ground_truth_vbios` run once on the private VFCT dump from #27: pass (dGPU 4 paths, 21 GPIO entries; iGPU 2 paths, 10). A table without an iGPU image skips the iGPU half (this boot's live table: dGPU pass, iGPU skip). #32 stays open: the fallback for a GPU without a VFCT entry, the iGPU's address, byte sum and mapping, the hardware side of lines and pins; no record cap (Linux stops at 256 records); one old `findVfctImage` mutant (device id on its low byte). Keep the parser's interfaces stable: the rung-1 kext (`src/controller/Identify*`) uses them.

### Owner's display choices (2026-12-04, control-plane DECISIONS "GPU display choices"), done
- (a) #43, PR `fix/43-display-defaults`: `defaultPublishPolicy(Transport)` with `kDefaultVrrFloorHz` 0 (the display's own minimum, 48 Hz on the owner's panel), `kDefaultHdmiHdrMaxHz` 120 and `kDefaultHdmiHdrMaxFrl` 6G x3, so HDMI 240 Hz has no HDR twin. The host tests' helpers start from it. Test `published_defaults_are_the_owners_choices` pins each value from both sides: a panel declaring 40 Hz keeps 40, and 720p121 / 2160p60 HDR stay out. Each of twelve mutations of the defaults fails it in CI mode (floor 41/48/60; Hz 119/121/144/240; FRL 3G x3, 6G x4, 8G x4, 10G x4, none); eight fail only this test. Fable on 823809a: not ready (the first version pinned ranges: floor 48, Hz 144, 6G x4 survived); fixed; delta pass on 4dbfb5a: **ready**. Rebased onto main after #41 (CHANGELOG kept both sides).
- (b) Recorded in ADR-0001 on `research/m1-display-adr` (#19, draft, f4d63c9): VRR floor 48 Hz; HDMI HDR@240 off until a capture shows a picture; test installation planned by the EFI Lead (EFI PR #22); firmware source still open. Decision 3's HDR wording is updated after #31, with the Orchestrator's OK. The other worktree that has this branch checked out is still at 998e088 (it was clean; pull there before editing).
- **Condition (Orchestrator, 2026-12-04):** when a PR adds `setAttribute('hdrm')`, it needs a host test showing that a poisoned value returns Unsupported without a dereference.
- #37 merged as ec51d2f, #41 (#31) as a4e19d4.

### #30 mode IDs in user space
Read-only RE done 2026-12-04 (CoreDisplay 24682CF5…, SkyLight 038F2E24…, shared cache 25G241); write-up in INTERFACES "Mode IDs in user space". **Decision: IDs stay hashed and stable.** CoreDisplay restores a saved display mode by matching the saved `IODisplayModeID` first, then ignoring it, then retries an 8-bit result as 10-bit. It keeps all 32 bits; bit 31 is sign-tested, and bit 30 is ORed in to form an alias (in the public source only on GPU-switching controllers), so both must stay clear (they do). Merged: PR #37, squash ec51d2f (2026-12-04): docs, a header comment, test `published_ids_are_the_modes_own`; Fable claude-fable-5-2/high "ready" on the reviewed head. Open: the first test boot (T-0007); whether twins' dictionaries differ beyond ID and IOFlags; the kernel side (public source only).

### #31 HDR metadata contract
Read-only RE done 2026-12-04; write-up in INTERFACES "HDR metadata from macOS". **Nothing Apple ships in 25G241 was found sending `'hdrm'`** [V: no other KDK binary and no shared-cache file has its bytes]. Its value is caller-controlled (32 bits through the user client, 64 through the IOGraphics debug key when bit 16 of `gIOGDebugFlags` is set). Apple's AMD driver stores it, still answers "unsupported", and the only reader found is its diagnostic dump. CoreDisplay's only SDP is Apple's EDR packet (backlight, reference white, dimming, contrast) via IOPresentment selector 0x713 → AMDSupport → `'dsdp'` → `processSdpInfoPacket`. The EOTF is a pipe gamma table on the macOS side; the packet's EOTF follows from the HDR10 twin [I]. Installed AMD framebuffer = KDK binary (UUID in the system KC). Rules: metadata from the EDID (#25); `setAttribute('hdrm')` answers as Apple's (BadArgument for 0, else Unsupported) but never dereferences; no `AAPL,display-alias` on our provider chain. Apple's EDR packet: parity open, #42. Fable on bf20dc0: not ready (5 blocking: return code after the copy, the debug route, SetSDP return values, byte-order wording, alias search of ancestors); all fixed; delta pass on 52baf19: **ready**. After it, four wording fixes from its non-blocking list (verified), no further pass. Merged: PR #41, squash a4e19d4 (2026-12-04, docs only); Fable "ready" on 52baf19, then four of its wording notes. ADR-0001 Decision 3 updated on #19 with the Orchestrator's OK. Open: Apple's EDR packet parity (#42); DCN register mapping of the packets (rung 7); whether Apple's driver sends a CTA-861.3 packet at all (capture on a real Mac).

## Facts that change the plan
- [V] IOGraphicsFamily and IOAcceleratorFamily2 are in the **system** KC; OpenCore injects against the **boot** KC only. So a kext in `EFI/OC/Kexts` can't be an IOFramebuffer/IOAccelerator subclass by normal linking. Options (b) auxiliary KC, matched by score with the gate in the personality, and (c) split (EFI core + auxiliary-KC adapter) remain; (a) is withdrawn. Whether (b) beats IONDRV on the installed kernel is open (Q7). **No option is ready** (ADR-0001 Decision 1, #19); EFI-END-STATE is provisional.
- [V] The live known-good shows two parts of (c): an EFI class holds the dGPU's IOFramebuffer category while NVRAM `phxfb-squat` is set, and its framebuffer comes from the auxiliary KC. Recovery/Safe Mode through it are probably dark today already [I]. **Reset NVRAM is not a way back and must not be recommended** (daemon log [V] and Vermilion's rule [O]: only Linux can set the variable again). Don't try Safe Mode through it. A change to the auxiliary KC can take the known-good's picture with it.
- [V] macOS shows VRR when a mode has `verticalBlankingExtension > 0` and the timing range has `kIORangeSupportsVRR` (DisplayPort EDID, continuous frequency); shows HDR when a different-ID HDR10 twin of the mode exists; HDMI VRR/FRL are off in CoreDisplay by default (what `enableHDMIFRL` gates is open).
- HDMI HDR at 1440p@240 is black on the owner's setup (RB-0006); not offered by default in the ADR.

## In flight
- Nothing delegated.

## Next step (exact)
1. **Q4 done (T-0013, TEST-INSTALL-CHECKLIST §9):** copy-back of the saved aux KC accepted unchanged; installs need approval (0x0A03 doesn't skip it; whether the UI can approve an unsigned kext is open); kernelmanagerd refuses an aux KC holding an unapproved kext and rebuilds it from history (seen after the bundle was removed; with the bundle present it is open); **the system KC (IONDRV) waits for the aux activation**: a rebuild added about 1.65 s to it, and the system KC and `GPU: FB` moved by the same amount (Decision 5). The bench is back at stock (`119bfd4b…`); kernelmanagerd's history still names `com.ryzentosh.gpu`.
2. **Q7 replanned (§10):** Q7a (gate property at matching) by injection, with the next Identify code PR (#39's mask, `IOLog`, a `GateProperty` entry, a gated second personality, a positive control after login) and rung 1C boots; Q7b (aux personality vs IONDRV by score) waits for the approval question.
3. The T-0002 30-minute use on IONDRV (TEST-INSTALL-CHECKLIST §6 item 10).
4. Next Identify code PR: #39's mask (`& ~3`), `IOLog` next to `os_log` (Orchestrator agrees), and the `GateProperty` entry for Q7a.
5. ADR-0001 (#19): Decision 1 still open; Q table updated (2026-12-06) and RE findings folded in (2026-12-10, see the top section); Fable review next.
6. Rules (Orchestrator): every unverified question about a kernel-facing contract is settled or named in the PR; no image bytes, table checksums or unit identity (a VBIOS build name is fine); `.private` needs a new OK; each candidate boot is the Orchestrator's decision; post a heads-up before `kext` subcommands that call `kmutil` (on-screen alerts) or anything heavy on the bench (shared with the WIRELESS Lead).

## Blockers
- Anything that touches `/Library/Extensions`, the auxiliary KC or `DeviceProperties` waits for Decision 1 and Q6. The known-good is a "squat boot" and its picture depends on the auxiliary KC (RB-0007 §6). Its daemon also runs in candidate boots on that installation and its pre-start hook looks for staged files on every EFI partition (ADR Decision 6); today's candidates keep VermilionBoot and nothing is staged (Orchestrator, read-only check 2026-12-01).

## Rules for resuming
- No kext build, load, ESP write or reboot without the Orchestrator. EDID bytes and serials never enter the repo. The captures in `logs-local/bridge/0005` are read-only and private.
- Clean-room: amdgpu driver logic is study-only; RedNavi (BSD-3-Clause) may be copied with attribution; Vermilion findings are study-only facts.

## Earlier results (merged)
RB-0004a (PR #6), RB-0004b/c gate (PR #13), rename (PR #11), one-repo-one-kext docs (PR #14). RE helpers are in `tools/re/`.
