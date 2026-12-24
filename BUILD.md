# Build Project Flatline

**For the playable match, choose `hermes/finish`.** The default `main` branch opens the standalone triage range. Both use Godot 4.8 stable (standard, not .NET), GDScript and the Forward+ renderer. The editor is not included in Git. No Python, C++ compiler or .NET SDK is required for the game.

## 1. Get the project

Install [Git](https://git-scm.com/downloads) and the [Godot 4.8 stable editor](https://godotengine.org/download/archive/4.8-stable/). Use a Vulkan-capable graphics driver for graphical play. In **Git Bash on Windows** or **Bash on Linux**:

```bash
git clone --branch hermes/finish https://github.com/Fiftyllama/project-flatline.git
cd project-flatline
```

For the standalone range substitute `--branch main`. If already cloned, check `git branch --show-current` and use `git switch hermes/finish` or `git switch main` in a clean checkout. Keep the whole repository: medical data lives outside the Godot project.

## 2. Run without exporting

In Godot Project Manager, import `game/godot/project.godot`, wait for import to finish, then press **F5**. On `hermes/finish`, select **Deploy solo** to start with bots or **Training range** to open the sandbox. On `main`, expect the sandbox immediately. F6 only runs the current scene.

For CLI work, run all commands below from the **repository root**. Set `GODOT` to your actual editor path. On Windows use the console executable and forward slashes. Choose **one** example:

```bash
# Windows / Git Bash (change this path)
GODOT='C:/Godot/Godot_v4.8-stable_win64_console.exe'
# Linux, if installed on PATH (use this instead of the Windows line)
# GODOT=godot
```

```bash
"$GODOT" --version
"$GODOT" --headless --path game/godot --import
"$GODOT" --path game/godot
```

## 3. Export a standalone build

In the editor select **Editor → Manage Export Templates** and install the matching **4.8 stable** standard templates. Templates are needed for export, not F5. Both targets can be exported from the same editor installation.

**Before every export**, stage the current JSON tables. The editor reads `tools/medsim/data/` directly; an exported game needs the copies under `res://content/`. These copies are generated and ignored by Git. Edit the originals, not the copies.

```bash
mkdir -p game/godot/content game/build/linux game/build/windows &&
cp tools/medsim/data/*.json game/godot/content/ &&
"$GODOT" --headless --path game/godot --import &&
"$GODOT" --headless --path game/godot --quit-after 60
```

Confirm `MedicalData: loaded` shows nonzero counts and there are no `ERROR` or `SCRIPT ERROR` lines. Then run the desired export. Godot resolves the output path **relative to `game/godot/`**, not the shell. The explicit filenames below avoid replacing the older tracked Linux build.

**Linux x86_64 / SteamOS — either branch**

```bash
"$GODOT" --headless --path game/godot --export-release Linux ../build/linux/flatline-local.x86_64
```

Copy `game/build/linux/flatline-local.x86_64` to a local Linux filesystem. From its folder:

```bash
chmod +x flatline-local.x86_64
./flatline-local.x86_64
```

On Steam Deck, add this executable as a non-Steam game in Desktop Mode. This is a native Linux executable, not a Flatpak; leave Proton off.

**Windows x86_64 — `hermes/finish` only**

```bash
"$GODOT" --headless --path game/godot --export-release Windows ../build/windows/flatline-local.exe
```

Run `game/build/windows/flatline-local.exe`. Both presets embed the game data, so no separate PCK is needed. Do not commit generated executables.

## 4. Verify and troubleshoot

```bash
# Both branches: physiology regression test
"$GODOT" --headless --path game/godot -s res://tests/test_physiology.gd
# hermes/finish only: deployment and round reset checks
"$GODOT" --headless --path game/godot -s res://tests/test_campaign.gd
```

Look for `failures: 0` in each suite you run. If `--version` is wrong, point `GODOT` at the 4.8 editor. If an export preset is missing, check the branch and capitalization (`Linux`, `Windows`). If templates are missing, install the template version matching the editor. If only the exported build has empty medical tables, repeat the JSON staging and export steps. For controls and LAN setup see the [Salt Cut playtest guide](https://github.com/Fiftyllama/project-flatline/blob/hermes/finish/docs/project/SALT_CUT.md).