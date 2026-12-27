# Install

Install [Asset Composition](https://github.com/Neonalig/JC2-Asset-Composition). Open **Mods** in the main or pause menu, choose this mod and accept changes. For manual installation, extract the game files beside JustCause2.exe, skipping the fomod folder. Settings are saved per profile.

1. Exit Just Cause 2 and install Asset Composition.
2. Install the ZIP in Vortex or copy the ASI and AssetComposition folder beside `JustCause2.exe`. For manual installation, you can skip the `fomod` folder. Use a Win32 ASI loader that calls `InitializeASI`.
3. Start the game.

Supports the Win32 Steam executable 1.0.0.2. Remove the ASI and its settings descriptor to uninstall.

## Settings

- `SpeedBasedEntry=1` uses downward speed for skydive entry. Set `0` for stock entry.
- `EntrySpeed=10` sets the threshold in metres per second.
- `MinimumTimeMs=1000` sets the minimum upright time before checking speed (0-5000 ms).
- `ImpactTime=1` includes JC3's fast fall range. Use 4.5 for high drops only or 0 to disable prediction (0-10 seconds).
- `MinimumDrop=4` sets the minimum vertical drop from the peak of the current fall (0-100 metres). Set either minimum to 0 to disable that check.
- `GroundGrace=1` keeps Rico upright within 3 metres of ground until 4 m/s above the threshold. Set `0` to disable this extra margin. Landing damage uses at least 16 m/s regardless of entry speed.
- `FreefallCamera=1` enables full horizontal orbit, smooths automatic heading changes, and removes automatic pitch and recentering. Set `0` for the stock camera.
- `Logging=0` is the default. Set `1` to record entry decisions and camera turns in `FallingControl.log`. Each launch with logging enabled starts a new log. Enabling it mid-session appends. A `Chained to it` line names a hook another mod placed first. Both mods keep running.

Saved changes apply within a second of resuming. A change saved mid-fall waits until Rico lands. Edits made directly to the INI apply after a restart.

## Test

 Check health and landing animations on drops just below and above the threshold. Short drops should land normally. Fast impacts can still cause damage while upright. Repeat from a high aircraft over land and water. At 10 m/s the default prediction needs 20.5 metres of clearance. Faster falls need more room.

1. Walk off two ledges with different drops. Short drops should stay upright. On a long drop, check that Rico enters freefall after gaining downward speed. Repeat with a running jump, over water, and after jumping out of a vehicle in the air.
2. During a long fall, pan through a full turn with the mouse or right stick. Look toward the horizon and the ground. Alternate dive and slow-down inputs and check for camera snaps.
3. Cut the parachute and check for a feet-first fall followed by skydive on a long drop. Repeat near the ground and after geometry snags the canopy. Try a ladder drop and grapple out of freefall.
4. With a [Wingsuit](https://github.com/Neonalig/JC2-Wingsuit) build that supports Falling Control, brake until the wingsuit folds in midair. Check for an upright fall at low downward speed and try opening the parachute in a separate pass.
5. With [Independent Tether](https://github.com/Neonalig/JC2-Independent-Tether), cancel a roof grapple. Check the upright drop and landing, then repeat over a long drop.
6. For a side-by-side comparison, disable Speed-Based Entry and Freefall Camera in the Mods menu without restarting. Check that long drops and parachute cuts use stock entry and the camera recenters. Enable both again and repeat test 1.
7. Open the pause menu during a long fall, set Entry Speed to 25 and resume. Check that the current fall finishes normally, then that the next drop needs more speed before freefall. With Diagnostic Logging on, the log reports `Applied saved settings` after landing.
8. Enable Diagnostic Logging in the Mods menu mid-session and check that `FallingControl.log` starts recording without a restart.
9. Cut the parachute high over land and fire the grapple at a wall or the ground within the first second of the fall. Check that the hook attaches and the wire reels Rico in. With Diagnostic Logging on, the log reports `Holding the skydive while a grapple shot is in flight` and then `Released the skydive hold`. Repeat with a shot fired just as Rico starts turning into a skydive. The log reports `Returned to an upright fall` and the wire still attaches.

10. Step off a high roof and press Open Parachute while still upright. Check the prompt appears alongside Deploy Wingsuit and the parachute opens on the first press. Repeat after cutting a canopy, then check that a short ground jump has no prompt.

Save the log before restarting if a test fails.
