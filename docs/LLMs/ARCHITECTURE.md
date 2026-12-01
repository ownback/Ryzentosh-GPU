# ARCHITECTURE: Ryzentosh-GPU

Maintained by repo-cartographer. Only the kext-safe display logic exists so far (below). The rest is the **planned** layout from BRIEF.md and the control plane's layout decision of 2026-11-27. The real class names come from ADRs and RE of 25G241.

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
| `src/framebuffer/link/` | Link planner: DisplayPort rate, lanes and DSC; HDMI TMDS or FRL (`LinkPlan.h`). FRL rate selection is open. | Kext-safe, as above |
| `tests/host/` | Unit tests, mutation fuzzing, synthetic EDIDs, and the ground-truth tests against bridge 0005 (`RYZENTOSH_BRIDGE_DIR`) | Host only |
| `tools/edidtool/` | `edid-modes`: prints modes, links, VRR and HDR next to the Linux captures | Host only, read-only, never prints serials |

## Entry points

- `parseEdid()` → `buildModeList()` → `declaredVrrRange()` / `withFloor()` / `verticalBlankingExtension()` / `supportsHdr10()`; `planDpLink()` / `planHdmiLink()` per mode.

## Build targets

| Command | What it does |
|---|---|
| `make test` | Host tests under ASan and UBSan. Ground-truth tests skip without `RYZENTOSH_BRIDGE_DIR`. |
| `make kextcheck` | Compiles the kext-safe sources with the kernel's flags and headers (objects only) and checks for unexpected dependencies and static initializers |
| `make analyze` | Clang static analyzer |
| `make show` | `edid-modes` on the three bridge 0005 outputs |
| `make live` | `edid-modes` on the EDID macOS has now |
| `tools/ci.sh` | What CI runs |
