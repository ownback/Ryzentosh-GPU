# RB-0008: display paths in this machine's video BIOS images

Status: draft, 2026-12-01 (claude-opus-5-5 / xhigh). Not reviewed by a second model. Issue #23, parser in PR #27.

**Source.** The ACPI `VFCT` table of this machine (a private local dump; neither the table nor a checksum of it is in the repository). It holds one image for the RX 7900 XTX (`1002:744c`) and one for the Raphael iGPU (`1002:164e`). Linux takes the dGPU image from the same table (bridge 0001 `dmesg`: "Fetched VBIOS from VFCT"), and the dGPU part number equals the one bridge 0001 recorded. The dump's date and BIOS version are not recorded, so it may predate the current board firmware.

Everything below is **[F]: a statement of the firmware**. It says how the board is wired according to its vendor. It is not a tested capability.

## RX 7900 XTX (object table 1.5)

| Connector | Transmitter | AUX/DDC line | HPD pin | Max speed field |
|---|---|---|---|---|
| DisplayPort, instance 1 | UNIPHY A | 3 | 4 | 13500 |
| DisplayPort, instance 2 | UNIPHY E | 4 | 5 | 13500 |
| DisplayPort, instance 3 | UNIPHY B | 2 | 3 | 13500 |
| HDMI, instance 4 | UNIPHY D | 0 | 1 | 12000 |

- This agrees with RB-0006 on the count and kinds: DP-1 to DP-3 and HDMI-A-1.
- The speed field's unit follows its header comment ("8100 for a DP connector at 8.1 GHz"). So 13500 reads as UHBR13.5 and 12000 as a 12G HDMI rate [I].
- Which instance is Linux's DP-1, DP-2 or DP-3 is **not** established here: Linux numbers connectors by its own order.
- HPD pins 1, 3, 4, 5 are bits 0, 16, 24, 26 of register index 0x5db5 in the GPIO table, with mask shifts 0, 16, 20, 24.
- Clocks: boot display clock 625 MHz, display reference 100 MHz, I2C engine reference 50 MHz.

## Raphael iGPU (object table 1.4)

| Connector | Transmitter | AUX/DDC line | HPD pin | Encoder capability bits |
|---|---|---|---|---|
| HDMI | UNIPHY A | 0 | 1 | 0x1e0f |
| DisplayPort | UNIPHY C | 2 | 3 | 0x010f |

- Six paths are listed; two have a device tag. The others are unused entries, plus one entry of object type 7 that this parser skips.
- The DisplayPort path has the bits `HBR3_EN` (0x08) and `USB_C_TYPE` (0x100). **The firmware says that output is a USB-C port with HBR3 enabled.** That agrees with the second iGPU connector Linux lists and the board's rear USB-C. Not shown: lane count, DSC, whether a picture appears. RB-0006 follow-up F3 stays open.
- Bits above 8 of the HDMI path's 0x1e0f are not named in the header that was studied; they are not interpreted.
- Clocks: boot display clock 625 MHz, display reference and I2C reference 24 MHz.

## What this does for the driver
- The transmitter, AUX and HPD assignment can come from the firmware instead of being hard-coded per board. The driver can read `VFCT` through `IOACPIPlatformExpert::getACPITableData` [I: existing IOKit call, not tried here].
- Open, for the first hardware rung: that AUX line N is AUX channel N, and that HPD pin N is the HPD unit the OTG/DIO registers use.

## Not covered
IP discovery (needs a capture), power tables, and anything the driver would write. Nothing here was read from or written to hardware.
