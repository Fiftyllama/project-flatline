# Flatline — Unreal project (UE 5.8.4, C++)

See [ADR-004](../../docs/project/adr/ADR-004-engine-ruling-unreal.md) for the architecture.

## Modules
- `Flatline` — game module: actors, game mode, replication (UE gameplay framework).
- `FlatlineMedical` — engine-agnostic medical core: plain C++, depends on `Core` only, no UObjects, no file access. `FPatient` is the server-side physiology of one body: wounds, blood, OXY, toxin, organs, tourniquets, arrest, revival.
- `FlatlineContent` — reads the canonical tables in `tools/medsim/data` into the core's config. A missing or invalid value fails the load. Physiology tests live in its `Private/Tests/`. The build copies the tables to `Content/MedicalData/` (git-ignored) for packaged builds; edit the originals.

## Targets
- `FlatlineEditor` — editor (builds on the launcher engine).
- `Flatline` — game client.
- `FlatlineServer` — dedicated server; **needs a source-built engine** (not buildable on the launcher install).

## Build and test (Windows)
- `Tools\build-editor.bat` — compiles the editor target (Visual Studio 2022, MSVC 14.44.35230+).
- `Tools\build-linux.bat` — cross-compiles the Linux/SteamOS game client (UE Linux toolchain v26_clang-20.1.8 in `C:\UnrealToolchains`).
- `Tools\run-tests.bat [Filter]` — runs automation tests headless (default filter `Flatline`). Exits non-zero if any test fails or none run.
- Open `Flatline.uproject` in UE 5.8 to use the editor. For networked testing use Play → Net Mode → **Play As Client** (runs an in-process dedicated server).

## Repo notes
- Binary assets (`.uasset`, `.umap`, meshes, textures, audio) go through Git LFS (`.gitattributes`).
- `Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/` are ignored.
