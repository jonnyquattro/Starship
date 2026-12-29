# Building the RTX and co-op fork

Clone with submodules:

```sh
git clone --recurse-submodules https://github.com/jonnyquattro/Starship.git
cd Starship
```

Follow [the original dependency and asset instructions](BUILDING.md). This fork adds a pinned CoopNet client and libjuice dependency; CMake builds them from source. A matching co-op/RTX patch for the pinned libultraship revision is stored in `cmake/patches/libultraship-coop-rtx.patch`. Configuration applies it once and checks for the already-applied state on later runs. It refuses an incompatible engine tree instead of overwriting local edits. The submodule may therefore show as modified after configuration; the parent repository owns those changes through the patch.

For Windows with Visual Studio and dependencies available:

```powershell
cmake -S . -B build/game -G "Visual Studio 17 2022" -A x64 -DSTARSHIP_RTX_PREVIEW=ON
cmake --build build/game --config Release --target Starship
```

Select the generator installed on your machine. `STARSHIP_RTX_PREVIEW=OFF` builds the original renderer with co-op. Building RTX support does not enable RTX at startup. `STARSHIP_USE_EXISTING_VCPKG=ON` reuses a populated vcpkg toolchain without bootstrapping or updating it; pass its `CMAKE_TOOLCHAIN_FILE` and `-DVCPKG_TARGET_TRIPLET=x64-windows-static` when using that option.

## RTX runtime and shader sources

The RTX adapter targets the RTGL1 ABI declared in `third_party/rtgl1/include`. The tested runtime came from the `RayTracedGL1-hl1` renderer. A generic RTGL1 DLL is not guaranteed to implement the same ABI. Put a compatible runtime in `rtx-runtime` next to `Starship.exe`:

```text
Starship.exe
starship.o2r
sf64.o2r
rtx-runtime/
  RayTracedGL1.dll
  rt/
    BlueNoise_LDR_RGBA_128.ktx2
    WaterNormal_n.ktx2
    data/
    shaders/
```

Game archives are generated from your own supported dump. The DLL, compiled SPIR-V, game archives, and generated textures are not committed here. The adapter retains the original renderer when RTX is disabled.

Modified renderer shader sources are in `src/port/graphics/shaders`. Compile them against the compatible renderer's `Source/Shaders` and `Source/Generated` include files, with the fork's shader files taking precedence. The tested shader target is Vulkan 1.2. Keep the complete compatible runtime shader set and replace the matching compiled files with these overrides; the override directory alone is not a complete renderer distribution.

## Defaults and local data

- RTX starts disabled. Use Graphics to select full RTX or the separate preview.
- Independent Arwing mouse aiming starts disabled. Its checkbox is under Settings > Controller.
- Co-op players should use matching builds; the imported network identity is `starship-coop-78`.
- Saves, controller settings, co-op progression profiles, credentials, and developer test launchers are local files and are excluded from Git.

The clean Windows build is the verification target for this import. Other platforms retain upstream build configuration but have not been verified for the added co-op/RTX features.
