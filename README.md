# Player Underwear

SKSE plugin for Skyrim SE/AE. Equips underwear on the player when body armor is removed. Uses the meshes and
textures of [Underwear.dll](https://www.nexusmods.com/skyrimspecialedition/mods/99021), which are not part of this
repository.

## Build

Requirements: Visual Studio 2022 (C++ desktop workload), CMake 3.25+, Ninja, Python 3, vcpkg packages for the
`x64-windows-static-md` triplet: `spdlog`, `fmt`, `directxtk`, `directxmath`, `rapidcsv`.

1. Clone [CommonLibSSE-NG](https://github.com/alandtse/CommonLibSSE-NG) v16.7.0 into `extern/CommonLibSSE-NG`
   (or pass `-DPUW_COMMONLIB_DIR=<path>`).
2. From a VS x64 developer prompt:

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows-static-md
cmake --build build --target PlayerUnderwear
python build_esp.py PlayerUnderwear.esp
```

Output: `build/PlayerUnderwear.dll` and `PlayerUnderwear.esp`. Install layout:

```
PlayerUnderwear.esp
SKSE/Plugins/PlayerUnderwear.dll
SKSE/Plugins/PlayerUnderwear.ini        (from PlayerUnderwear.ini)
SKSE/Plugins/TNG/PlayerUnderwear.ini    (from TNG_PlayerUnderwear.ini)
```

## License

Copyright (C) 2026 Saruzoru

GPL-3.0-or-later. See [LICENSE](LICENSE). This program is distributed without any warranty.
Statically links CommonLibSSE-NG (GPL-3.0-or-later).
