# JC2 Falling Control

Gives ordinary jumps and falls a feet-first phase before Rico enters a skydive at a configurable downward speed. Frees horizontal orbit and removes the automatic dive and brake pitch from the skydive camera.

See [installation and test steps](INSTALL.md).

## Research

- JC2's `basestatemachine.afsm` routes fall, jump flight, and jump start through ray-fan and above-water conditions. Speed mode replaces those checks for the local player. The graph still handles transitions into and out of freefall.
- JC2's `camera_settings.bin` limits freefall yaw to -25 to 45 degrees. `CCameraMovementFreefall` also adds a pitch spring tied to character state and can recenter the orbit when input stops. The plugin changes those controls in the freefall camera update.
- JC3's `main_character.epe` defines separate `JumpFall` and `Freefall` cameras and a dedicated transition between them. Its `freefall_inputorbit.ctunec` uses a controller direct speed of 0.8 and top speed of 3, compared with 1 and 5 for the default orbit. Both use a mouse input scale of 1.
- The installed JC3 graph defines `S_FALLING` and `S_FALL_TO_FREEFALL`. Its `C_SHOULD_FREEFALL` condition refers to a disabled animation segment. The exact retail entry threshold is unverified. The 16 m/s preview default is a JC2 tuning choice.

Archive names were resolved with [Gibbed's JC2 file lists](https://github.com/gibbed/Gibbed.Avalanche/tree/master/bin/projects) and [JC3 file lists](https://github.com/gibbed/Gibbed.JustCause3/tree/master/bin/projects). See the [JC2 PC manual](https://cdn.akamai.steamstatic.com/steam/apps/8190/manuals/JC2_G4W_MNL_UK%28HR%29.pdf#page=6) and [JC3 game help](https://dlassets-ssl.xboxlive.com/public/content/3015a536-8f96-4bab-af34-d055caefe02e/GameManual/77c0fba2-fc1d-41e8-9590-d40ad1c32f2d/en-US/index.html) for stock controls.

## Build

```powershell
cmake -S . -B build/preview -A Win32
cmake --build build/preview --config Release
cmake --install build/preview --config Release --prefix releases/0.1.0-preview
```
