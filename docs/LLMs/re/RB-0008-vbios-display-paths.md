# RB-0008: display paths in this machine's video BIOS images

Status: 2026-12-01 (claude-opus-5-5 / xhigh), reviewed by claude-fable-5-2 / high ("ready after small fixes", applied here). Issue #23, parser in PR #27 (first decoded at 7ff8ef1, object-id and record rules corrected after the review). The paths were first decoded by hand in a separate script, before the parser was written; the first parser version agreed with it. The table values are asserted in `ground_truth_vbios`, which needs the private table and hasn't been re-run since the correction.

**Source.** The ACPI `VFCT` table of this machine (a private local dump; neither the table nor a checksum of it is in the repository). It holds one image for the RX 7900 XTX (`1002:744c`) and one for the Raphael iGPU (`1002:164e`). Linux takes the dGPU image from the same table (bridge 0001 `dmesg`: "Fetched VBIOS from VFCT"), and the dGPU part number equals the one bridge 0001 recorded. The dump's date and BIOS version are not recorded, so it may predate the current board firmware.

**The tables below are [F]: statements of the firmware.** They say how the board is wired according to its vendor. They aren't tested capabilities. Comparisons with Linux's captures or headers, and everything marked [I], are ours.

**Field meanings** come from linux-amdgpu 9437ee8, `drivers/gpu/drm/amd/include/atomfirmware.h` (connector speed record, line 853; encoder caps, lines 857-869) and the object ids from `amdgpu/ObjectID.h` (type 7 is GRAPH_OBJECT_TYPE_GENERIC). The tree has two sets of masks, `ObjectID.h:157-159` (instance 0x0700, type 0x7000) and the newer `include/displayobject.h:97-98` (0x0F00, 0xF000). Linux's parser uses the first (`bios_parser_common.c`), and so does ours since the review (it used four bits each before); for the ids in the tables below both give the same result.

## RX 7900 XTX (object table 1.5)

| Connector | Transmitter | AUX/DDC line | HPD pin | Max speed field |
|---|---|---|---|---|
| DisplayPort, instance 1 | UNIPHY A | 3 | 4 | 13500 |
| DisplayPort, instance 2 | UNIPHY E | 4 | 5 | 13500 |
| DisplayPort, instance 3 | UNIPHY B | 2 | 3 | 13500 |
| HDMI, instance 4 | UNIPHY D | 0 | 1 | 12000 |

- This agrees with RB-0006 on the count and kinds: DP-1 to DP-3 and HDMI-A-1.
- The speed field's unit follows its header comment ("8100 for a DP connector at 8.1 GHz"). So 13500 reads as UHBR13.5 and 12000 as a 12G HDMI rate [I]. Not tested.
- Which instance is Linux's DP-1, DP-2 or DP-3 is **not** established here: Linux numbers connectors by its own order.
- HPD pins 1, 3, 4, 5 are bits 0, 16, 24, 26 of register index 0x5db5 in the GPIO table, with mask shifts 0, 16, 20, 24. [I] 0x5db5 is DCN 3.2's `DC_GPIO_HPD_A` (0x28f5 + segment base 0x34C0), and the bits are those of HPD1, HPD3, HPD4 and HPD5 in `dcn_3_2_0_sh_mask.h` (same tree). That supports "pin N is HPD N".
- DDC line = the low 4 bits of the record's GPIO id (bit 7 set). The raw ids aren't listed here; they go in when the table is read again.
- Clocks: boot display clock 625 MHz, display reference 100 MHz, I2C engine reference 50 MHz.

## Raphael iGPU (object table 1.4)

| Connector | Transmitter | AUX/DDC line | HPD pin | Encoder capability bits |
|---|---|---|---|---|
| HDMI | UNIPHY A | 0 | 1 | 0x1e0f |
| DisplayPort | UNIPHY C | 2 | 3 | 0x010f |

- Six paths are listed; two have a device tag. The others are unused entries, plus one entry of object type 7 that this parser skips.
- The DisplayPort path has the bits `HBR3_EN` (0x08) and `USB_C_TYPE` (0x100). **The firmware says that output is a USB-C port, and that the board supports HBR3 on it** (the header's wording is "supported by board", not "enabled"). That agrees with the second iGPU connector Linux lists and the board's rear USB-C. Not shown: lane count, DSC, whether a picture appears. RB-0006 follow-up F3 stays open.
- The HDMI path's 0x1e0f also has the HBR3 bit (0x08), where it means nothing for HDMI. So this bit isn't evidence about one connector alone. Bits 9 to 12 (0x1e00) are named in `bios_parser2.c:2206-2210` as temporary definitions: HDMI FRL capable, FRL 8G, 10G and 12G enabled. [F] So the firmware says the iGPU's HDMI output supports FRL up to 12G. Linux used FRL over it (8G x4 and others, RB-0006); 12G isn't shown by any capture.
- Clocks: boot display clock 625 MHz, display reference and I2C reference 24 MHz.

## What this does for the driver
- The transmitter, AUX and HPD assignment can come from the firmware instead of being hard-coded per board. The driver can read `VFCT` through `IOACPIPlatformExpert::getACPITableData` [I: existing IOKit call, not tried here].
- Open, for the first hardware rung: that AUX line N is AUX channel N, and that HPD pin N is the HPD unit the OTG/DIO registers use (supported for the dGPU by the register address above, not tested).

## Not covered
IP discovery (needs a capture), power tables, and anything the driver would write. Nothing here was read from or written to hardware.
