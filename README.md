# Half-Life 2: Gyro Lean

Lean in Half-Life 2 by rolling your controller. Built on
[Mapbase](https://github.com/mapbase-source/source-sdk-2013) (Source SDK 2013 Singleplayer).

- **Download the mod:** Actions tab → latest "Build Gyro Lean" run → Artifacts → `GyroLean_HL2`.
- **Install and settings:** see [GYROLEAN_README.txt](GYROLEAN_README.txt).
- **Code changes:** `sp/src/game/shared/gyrolean_shared.*` plus small hooks in
  `usercmd.*`, `baseplayer_shared.cpp`, `baseviewmodel_shared.cpp`,
  `server/player.cpp` and `client/in_main.cpp`.

Source SDK 2013 is under Valve's non-commercial SOURCE 1 SDK LICENSE (see LICENSE);
Mapbase credits are in MAPBASE_README.txt and thirdpartylegalnotices.txt.
