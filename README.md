# Falling Control

![Falling Control](artwork/cover.png)

Rico stays upright on short drops, ladder falls and parachute releases. Speed-Based Entry starts a skydive after at least one second upright, a 4 m drop and 10 m/s downward speed, with more than a second of airtime left. A grapple shot delays the transition until it lands or misses.

Open Parachute becomes available with 5 m of clearance. The minimum landing damage threshold is 16 m/s. Braking to a stall in [Wingsuit](https://github.com/Neonalig/JC2-Wingsuit) can also return Rico to an upright fall.

Orbit freely in freefall. Automatic turns ease into the new heading, and diving or braking leaves the camera pitch alone.

[Fall transitions and camera research](Research.md)

Requires Steam Just Cause 2 (Win32 1.0.0.2), a Win32 ASI loader and [Asset Composition](https://github.com/Neonalig/JC2-Asset-Composition). See [installation and settings](INSTALL.md).

## Build

Check out Asset Composition and [Vortex Extension](https://github.com/Neonalig/JC2-Vortex-Extension) beside Falling Control. Run from the workspace root in PowerShell 7.4 or later.

```powershell
& './Vortex Extension/build-fomods.ps1' -Project 'Falling Control'
```

[Nexus Mods](https://www.nexusmods.com/games/justcause2/mods) | [Download Vortex](https://www.nexusmods.com/site/mods/1) | [MIT license](LICENSE)

Just Cause 2 © 2010 Square Enix Ltd. Developed by Avalanche Studios. All game assets, trademarks and other third-party materials belong to their respective owners. This unofficial project is not affiliated with or endorsed by Square Enix or Avalanche Studios.
