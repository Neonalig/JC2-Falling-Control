# Install

1. Exit Just Cause 2.
2. Copy the ASI and INI next to JustCause2.exe. Use a Win32 ASI loader that calls `InitializeASI`.
3. Start the game and check `JC2FallingControl.log` for the initialization line.

Supports the Win32 Steam executable 1.0.0.2. Remove the ASI and INI to uninstall.

## Settings

- `SpeedBasedEntry=1` uses downward speed for jumps, falls, parachute cuts, and ladder drops. Set `0` for stock entry.
- `EntrySpeed=16` sets the threshold in metres per second.
- `FreefallCamera=1` enables full horizontal orbit, smooths automatic heading changes, and removes automatic pitch and recentering. Set `0` for the stock camera.
- `Logging=1` records entry decisions and camera activation. Each launch starts a new log.

Restart the game after editing the INI.

## Test

1. Walk off two ledges with different drops. Short drops should stay upright. On a long drop, check that Rico enters freefall after gaining downward speed. Repeat with a running jump and over water.
2. During a long fall, pan through a full turn with the mouse or right stick. Look toward the horizon and the ground. Alternate dive and slow-down inputs and check for camera snaps.
3. Cut the parachute at low downward speed. Check for a feet-first fall followed by skydive on a long drop. Repeat near the ground, drop from a ladder, and grapple out of freefall.
4. For a side-by-side comparison, set `SpeedBasedEntry=0` and `FreefallCamera=0`, then restart. Save the log before restarting if a test fails.
