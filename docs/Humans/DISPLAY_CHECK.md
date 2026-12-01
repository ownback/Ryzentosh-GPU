# Display check

This prints what the driver's display code makes of your monitor, next to what Linux reported for the same monitor. It only reads files and the IORegistry. It loads no kext and changes nothing.

```
cd ~/Projects/Ryzentosh/Ryzentosh-GPU   # or the branch's worktree
make show                               # the three captured outputs (DP, HDMI, iGPU HDMI)
make live                               # the monitor macOS sees right now
make test                               # all host tests
```

Captures from another directory: `make show RYZENTOSH_BRIDGE_DIR=/path/to/0005-display-outputs`.

How to read `make show`:
- **MATCH 12 of 12 / 31 of 31**: our parser reproduced every Linux mode, down to the sync polarity.
- **VRR** column: the range we would offer from that mode with the 60 Hz floor.
- **Our link / Linux** columns: the link our planner picks and the one Linux used. Green means they agree. It doesn't mean a picture appeared: FRL rows aren't green yet, because our planner doesn't choose FRL rates.
- **What the owner saw**: your own notes from the bridge session.

In `make live`, the legacy stack hands macOS only 256 of the monitor's 384 EDID bytes (with its 60 Hz VRR floor written into them), so the 240 Hz DisplayID timing is missing there. The final driver hands macOS the whole EDID.
