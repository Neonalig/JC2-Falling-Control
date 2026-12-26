# Falling Control

Requires Asset Composition 0.11.0 or later.

![Falling Control](artwork/cover.png)

Checks for 10 m/s downward speed after 1 second upright and a 4 metre drop. Freefall starts with more than 1 second of estimated airtime left. Parachute releases and ladder drops start feet-first. A supported Wingsuit build can also return to an upright fall after an air-brake fold at low downward speed. Frees horizontal orbit, smooths automatic heading changes, and removes automatic dive and brake pitch.

With Speed-Based Entry enabled, Open Parachute is available during upright falls with 5 metres of clearance. Skydive entry waits while a grapple shot is in flight. Short drops retain normal landings. The landing damage check keeps a minimum threshold of 16 m/s. See [installation and test steps](INSTALL.md).

- [Find Just Cause 2 mods on Nexus Mods](https://www.nexusmods.com/games/justcause2/mods)
- [Download Vortex](https://www.nexusmods.com/site/mods/1)
- [MIT license](LICENSE)

## Research

- JC2's `basestatemachine.afsm` uses ray-fan and above-water conditions for ordinary jumps and falls. Speed mode gates both routes and selects the feet-first transitions for parachute releases and ladder drops. The regular fall transition then checks downward speed for skydive entry.
- JC2's `camera_settings.bin` limits freefall yaw to -25 to 45 degrees. `CCameraMovementFreefall` also adds a pitch spring tied to character state and can recenter the orbit when input stops. The plugin changes those controls in the freefall camera update.
- JC3's `main_character.epe` defines separate `JumpFall` and `Freefall` cameras and a dedicated transition between them. Its `freefall_inputorbit.ctunec` uses a controller direct speed of 0.8 and top speed of 3, compared with 1 and 5 for the default orbit. Both use a mouse input scale of 1.
- The installed JC3 graph defines `S_FALLING` and `S_FALL_TO_FREEFALL`. The patched `rico_base.afsmb` routes `S_FALLING` through `C_FAST_FALL` to `S_FAST_FALLING` or through `C_FREE_FALL` to `S_FALL_TO_FREEFALL`. Both use `CFallTransitionCondition` with vertical velocity at most -10 m/s and an airborne timer above 1 second. Predicted impact between 1 and 4.5 seconds selects fast fall. More than 4.5 seconds selects freefall.
- JC2 uses freefall for both ranges by default. The estimate uses current downward speed, a vertical terrain ray, sea level and approximately 21 m/s² downward acceleration from JC2 fall logs. The 4 metre minimum drop is a separate JC2 guard.

Archive names were resolved with [Gibbed's JC2 file lists](https://github.com/gibbed/Gibbed.Avalanche/tree/master/bin/projects) and [JC3 file lists](https://github.com/gibbed/Gibbed.JustCause3/tree/master/bin/projects). See the [JC2 PC manual](https://cdn.akamai.steamstatic.com/steam/apps/8190/manuals/JC2_G4W_MNL_UK%28HR%29.pdf#page=6) and [JC3 game help](https://dlassets-ssl.xboxlive.com/public/content/3015a536-8f96-4bab-af34-d055caefe02e/GameManual/77c0fba2-fc1d-41e8-9590-d40ad1c32f2d/en-US/index.html) for stock controls.

## Build

Requires the sibling Asset Composition SDK headers.

```powershell
cmake -S . -B build/release -A Win32
cmake --build build/release --config Release
cmake --install build/release --config Release --prefix build/stage
```

Just Cause 2 © 2010 Square Enix Ltd. Developed by Avalanche Studios. All game assets, trademarks and other third-party materials belong to their respective owners. This unofficial project is not affiliated with or endorsed by Square Enix or Avalanche Studios.
