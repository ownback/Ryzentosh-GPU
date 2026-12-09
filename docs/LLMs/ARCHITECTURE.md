# ARCHITECTURE: Ryzentosh-GPU

Maintained by the Project Architect; the Developer updates it in the PR that changes the layout. Only the kext-safe display logic exists so far (below). The rest is the **planned** layout from BRIEF.md and the control plane's layout decision of 2026-11-27. The real class names come from ADRs and RE of 25G241.

## Components (planned)

One kext, RyzentoshGPU.kext, with separate internal components. Each component has its own `os_log` category (`com.ryzentosh.gpu`).
- **Framebuffer:** display for both GPUs (DCN 3.2 and DCN 3.1.5). `IOFramebuffer`, EDID-driven modes, hot-plug, VRR, HDR, the DP/HDMI audio endpoints, and iGPU scanout with dGPU offload (ADR-0005).
- **HW services:** PSP/SMU firmware loading, power, clocks, sensors, sleep/wake, GPU reset, and idle dGPU power-down. The ACPI methods for power-down live in Ryzentosh-ACPI.
- **Accelerator:** the `IOAccelerator` family service, user clients, memory/VM, queues, and the VCN media engine.
- **Shared support:** IP discovery, register access, and firmware headers.

User space ships as separate bundles: Metal, OpenGL, OpenCL, the Vulkan (RADV) ICD and VideoToolbox. Ryzentosh-POST installs them. How they load with AMFI on is ADR-0004 (open).

## Code that exists

| Path | What | Rules |
|---|---|---|
| `src/framebuffer/edid/` | EDID 1.3/1.4, CTA-861 and DisplayID parser (`EdidParser.h`), timing tables (DMT, CTA-861, established) and formulas (CVT, GTF), mode-list builder plus VRR and HDR capability queries (`ModeList.h`) | Kext-safe: no IOKit, allocation, exceptions, RTTI, STL or floating point. `DisplayInfo` and `ModeList` are several KiB: heap only in the kernel. Serial numbers are never extracted. |
| `src/framebuffer/link/` | Link planner: DisplayPort rate, lanes and DSC; HDMI TMDS or the slowest FRL rate that fits (`LinkPlan.h`). | Kext-safe, as above |
| `src/framebuffer/display/` | What an output offers to macOS: fixed, VRR, HDR10 and VRR+HDR10 modes with stable IDs (`PublishedModes.h`), and Apple's two timing structures (`AppleTiming.h`) | Kext-safe, as above; mode IDs in 1..0x3fffffff |
| `src/framebuffer/color/` | HDR static metadata: builder and parser for the HDMI infoframe and the DisplayPort SDP (`HdrMetadata.h`) | Kext-safe, as above |
| `src/framebuffer/vbios/` | Video BIOS parser (connectors, transmitters, AUX/DDC lines, HPD pins, clocks) and the `VFCT` lookup (`AtomBios.h`) | Kext-safe, as above; untrusted input |
| `src/controller/Identify.*` | Rung-1 identification logic: PCI location and BARs from IOPCIFamily's property bytes (little-endian cells), the boot console's place in a BAR, the VFCT image lookup and parse with a status | Kext-safe, as above; host-tested |
| `src/controller/RyzentoshGPUIdentify.*`, `src/kext/` | The rung-1 kext (ADR-0001 Decision 9): `RyzentoshGPUIdentify`, own match category, boot-arg gate `-rgpuidentify`, kill switch `-rgpuoff`; `Info.plist`, `kmod_info.c` | IOKit; test-only, removal #35; reads only IORegistry, ACPI and boot-console data, never the hardware |
| `tests/host/` | Unit tests, mutation fuzzing, synthetic EDIDs, and the ground-truth tests against bridge 0005 (`RYZENTOSH_BRIDGE_DIR`) | Host only |
| `tools/edidtool/` | `edid-modes`: prints modes, links, VRR and HDR next to the Linux captures | Host only, read-only, never prints serials |
| `tools/kext/` | `check_symbols.sh` (imports against the KDK exports of the declared libraries), `kclink.sh` (OpenCore's injector on a copy of the boot KC) | Local only; never writes outside `build/` and the control plane's `temp/` |

## Entry points

- `parseEdid()` → `buildModeList()` → `declaredVrrRange()` / `withFloor()` / `verticalBlankingExtension()` / `supportsHdr10()`; `planDpLink()` / `planHdmiLink()` per mode.

## Build targets

| Command | What it does |
|---|---|
| `make test` | Host tests under ASan and UBSan. Ground-truth tests skip without `RYZENTOSH_BRIDGE_DIR`. |
| `make kextcheck` | Compiles the kext-safe sources with the kernel's flags and headers (objects only) and checks for unexpected dependencies and static initializers |
| `make analyze` | Clang static analyzer (also the IOKit class, with kernel flags) |
| `make kext` | `build/RyzentoshGPU.kext` (byte-identical from any checkout path, no paths in the binary; the debug map is in `build/RyzentoshGPU.kext.dSYM`) |
| `make symbols` | Every import of the kext is exported by a library its `Info.plist` declares (KDK 25G241; `KDK=` to override) |
| `make kclink` | Links the kext into a copy of this Mac's boot KC with TestKextInject from OpenCore 1.0.8 (the deployed release; audk pinned); fails on an import resolved to 0 |
| `make show` | `edid-modes` on the three bridge 0005 outputs |
| `make live` | `edid-modes` on the EDID macOS has now |
| `tools/ci.sh` | What CI runs |
