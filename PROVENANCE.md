# Provenance

Every file derived from third-party code gets one row. Study-only sources (Vermilion, NullMoth, nullarc, GPL amdgpu logic in non-GPL repos) are never copied.

| File | Source repo @ commit | Source path | License | What changed |
|---|---|---|---|---|

## Studied, nothing copied
| File | What was studied | Why |
|---|---|---|
| `src/framebuffer/edid/` | Linux @ 9437ee8b6cf6 `drivers/gpu/drm/drm_edid.c` (MIT: the file's own header) | Cross-check of the VIC and DMT tables; the AMD block's version and length rules, the standard-timing formula default, the meaning of an HDMI VRR maximum of 0 and the payload lengths from which the HDMI VRR minimum (9) and maximum (10) are read, as facts. |
| `src/framebuffer/display/` | Apple IOGraphics @ 76285384ff0c `IOGraphicsTypesPrivate.h`, `IOFramebuffer.cpp` (APSL, study-only); the public `IOGraphicsTypes.h`; CoreDisplay's rules from RB-0007 section 3 | The reserved mode ID bits and the `kIORange*` values as facts. Nothing copied. |
| `src/framebuffer/link/` | Linux @ 9437ee8b6cf6 `drivers/gpu/drm/amd/display/dc` (`DATA_EFFICIENCY_8b_10b_FEC_EFFICIENCY_x100`, DSC slice divisibility; study-only) | The FEC figure and the slice rule as facts. |
| `src/framebuffer/link/LinkPlan.cpp` (`frlFits`) | Linux @ 9437ee8b6cf6 `drivers/gpu/drm/amd/display/dc/dml/dml1_frl_cap_chk.c` (`dml1_frl_cap_chk_common`, `_uncompressed`; the file's own header is MIT) | The HDMI 2.1 data flow metering rules and constants as facts. Reimplemented with integer cross-multiplication; Linux's 1 % margin tolerance and its format tables are not used. |
| `src/framebuffer/color/HdrMetadata.cpp` | Linux @ b42b656db138 `drivers/gpu/drm/i915/display/intel_dp.c` (`intel_dp_hdr_metadata_infoframe_sdp_pack`; MIT header) | The four DisplayPort SDP header bytes and the two leading data bytes as facts. Same six bytes: Linux @ 9437ee8b6cf6 `drivers/gpu/drm/amd/display/amdgpu_dm/amdgpu_dm_connector.c:2592-2597` (study-only). No code was taken over. |
| `src/framebuffer/vbios/AtomBios.cpp` | Linux @ 9437ee8b6cf6, all MIT: `drivers/gpu/drm/amd/include/atomfirmware.h` (ROM header, data table list, `firmwareinfo`, `dce_info`, GPIO pin table, `display_object_info` 1.4/1.5, record types, encoder caps), `drivers/gpu/drm/amd/amdgpu/ObjectID.h` (object id fields), `drivers/gpu/drm/amd/include/atombios.h` (the VFCT table and image header layouts), `drivers/gpu/drm/amd/amdgpu/amdgpu_bios.c` (VFCT walk). Study-only: `drivers/gpu/drm/amd/display/dc/bios/bios_parser2.c` (which record list carries what, the size each record must have, the GPIO entry an I2C record needs, the caps record of each revision, the FRL bits of the encoder caps), `.../dc/link/link_factory.c` (transmitter of an encoder pair). Apple 25G241 KDK `AMDRadeonX6000Framebuffer` (behaviour only: which paths, records and images it accepts) | Table layouts and field meanings as facts. Reads go through a bounds-checked view; no structure or code was taken over. |
