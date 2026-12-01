# Provenance

Every file derived from third-party code gets one row. Study-only sources (Vermilion, NullMoth, nullarc, GPL amdgpu logic in non-GPL repos) are never copied.

| File | Source repo @ commit | Source path | License | What changed |
|---|---|---|---|---|

## Studied, nothing copied
| File | What was studied | Why |
|---|---|---|
| `src/framebuffer/edid/` | Linux @ 9437ee8b6cf6 `drivers/gpu/drm/drm_edid.c` (MIT: the file's own header) | Cross-check of the VIC and DMT tables; the AMD block's version and length rules, the standard-timing formula default and the meaning of an HDMI VRR maximum of 0, as facts. |
| `src/framebuffer/link/` | Linux @ 9437ee8b6cf6 `drivers/gpu/drm/amd/display/dc` (`DATA_EFFICIENCY_8b_10b_FEC_EFFICIENCY_x100`, DSC slice divisibility; study-only) | The FEC figure and the slice rule as facts. |
| `src/framebuffer/link/LinkPlan.cpp` (`frlFits`) | Linux @ 9437ee8b6cf6 `drivers/gpu/drm/amd/display/dc/dml/dml1_frl_cap_chk.c` (`dml1_frl_cap_chk_common`, `_uncompressed`; the file's own header is MIT) | The HDMI 2.1 data flow metering rules and constants as facts. Reimplemented with integer cross-multiplication; Linux's 1 % margin tolerance and its format tables are not used. |
