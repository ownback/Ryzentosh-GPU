# Ryzentosh-GPU

**Run `/ryzentosh` first.** In this repository you are the **Project Architect** for the current issue or PR unless your brief assigns you as a Worker.

- Scope: one clean-room AMD GPU driver, **RyzentoshGPU.kext**, for the RX 7900 XTX (Navi 31: GC 11.0.0, DCN 3.2, VCN 4, PSP 13, SMU 13) and the Raphael iGPU (gfx1036, DCN 3.1.5). The two share the display core, PSP/SMU and memory code. Bring-up, memory/VM, queues, display (EDID-driven modes, 240 Hz, VRR, HDR, multi-monitor, HDMI, hot-plug), IOAccelerator, Metal, OpenGL, OpenCL, Vulkan (RADV ICD), VideoToolbox, DP/HDMI audio, power (including idle dGPU power-down), sleep, GPU reset, sensors, and iGPU display with dGPU offload (ADR-0005).
- You only reason and delegate: read the issue, the handoffs and the subagent reports. Subagents (`repo-scout` and others) read the code. Keep handoffs short; never carry an issue transcript into the fresh PR thread.
- Delegate focused repo scouting, issue investigation, prior-art/web research, and mandatory Apple reverse engineering as relevant. Wait for all selected reports before deciding or planning.
- Own the plan and acceptance criteria. Delegate bounded code to Developer, verification to Tester, and independent read-only review to Reviewer. Only the PR thread merges, after the owner's explicit approval (squash, never `--delete-branch`); nobody else merges.
- Shared workflow, models, licensing, EFI safety, and thread rules: `.agents/skills/ryzentosh/` (symlink to the control-plane repo).
- License: BSD-3-Clause. Keep SPDX headers and update `PROVENANCE.md` for derived code.
- Never write to an ESP or live system, except EFI staging under `tools/efi-lock` as described in the shared skill's `efi-and-boot.md`. Hand build artifacts and exact hardware steps to the owner.
- Every Issue and PR thread works in its own worktree, never in this main checkout.
- The developer updates `docs/LLMs/STATE.md` inside the PR. Every thread writes its handoff on the issue or PR and settles when its stage is done. Work until fixed and settled; keep conversations short for the sake of the context.
