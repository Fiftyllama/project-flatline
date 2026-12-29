# Flatline — Unreal project (UE 5.8.4, C++)

See [ADR-004](../../docs/project/adr/ADR-004-engine-ruling-unreal.md) for the architecture.

## Modules
- `Flatline` — game module: soldier, predicted movement, weapon, medical bridge, HUD, range game mode.
  - The server owns physiology and every hit. Clients get what they could see on a body, plus their own vitals.
  - Shots are traced against the boxes in `tools/medsim/data/anatomy.json`, posed for stance, lean and lying. The greybox body is drawn from the same boxes.
  - Bullets fly and fall (ruling 2026-12-28): pistol 350 m/s, SMG 400, rifle and MG 800 (playtest values, `speed_ms` in `weapons.json`). No drag and no sight zeroing: aim over distant targets.
  - A shot is sent once. The server and every screen fly it along the same path (`Ballistics.h`, `Shots.cpp`); only the server's bullet hurts. The shooter's own leaves at once.
  - Lag compensation keeps everyone rewound to what the shooter saw (up to 350 ms) for the bullet's whole flight.
- `FlatlineMedical` — engine-agnostic medical core: plain C++, depends on `Core` only, no UObjects, no file access. `FPatient` is the server-side physiology of one body: wounds, blood, OXY, toxin, organs, tourniquets, arrest, revival.
- `FlatlineContent` — reads the canonical tables in `tools/medsim/data` into the core's config. A missing or invalid value fails the load. Physiology tests live in its `Private/Tests/`. The build copies the tables to `Content/MedicalData/` (git-ignored) for packaged builds; edit the originals.

## Targets
- `FlatlineEditor` — editor (builds on the launcher engine).
- `Flatline` — game client.
- `FlatlineServer` — dedicated server; **needs a source-built engine** (not buildable on the launcher install).

## Build and test (Windows)
- `Tools\build-editor.bat` — compiles the editor target (Visual Studio 2022, MSVC 14.44.35230+).
- `Tools\build-linux.bat` — cross-compiles the Linux/SteamOS game client (UE Linux toolchain v26_clang-20.1.8 in `C:\UnrealToolchains`).
- `Tools\package.bat [Win64|Linux] [Development|Shipping]` — packages the client into `Saved\Packages\<config>`. Start it with `Flatline.exe -FlatlineJoin=<ip>:<port>` to join a server (7777 is the default port). A plain address works in Development only.
- `Tools\package-server.bat [Win64|Linux] [Development|Shipping]` — packages the standalone server with the source-built engine in `C:\UE584`. `Tools\start-server.bat [port]` starts it on the round map. Client and server need the same engine version and the same `ProjectVersion` (`Config/DefaultGame.ini`).
- `python Tools/net_test.py ... --server <path to the packaged FlatlineServer.exe>` — runs a network test on the packaged server; `load_test.py` takes it too. For `net_test.py`, add `--remote user@host` when the server is on another machine, with `--server` the path there.
- `python Tools/net_test.py ... --client <path to the packaged Flatline\Binaries\Win64\Flatline.exe>` — runs a network test with packaged Development clients against the editor server.
- `Tools\run-tests.bat [Filter]` — runs automation tests headless (default filter `Flatline`). Exits non-zero if any test fails or none run.
- `Tools\play.bat` — the game in a window, starting in the main menu. `play.bat /Game/Maps/Range` goes straight to the training range; `play.bat <ip>` joins a host.
- `Tools\play-two.bat` — a dedicated server and two windows on this machine: the training range, or `play-two.bat front` for the two-sided round map.
- `python Tools/net_test.py [--lag 100] [--no-lag-compensation]` — headless server and two clients: hit rate, wound replication, no leaked vitals.
- `python Tools/net_test.py --medic` — two clients run every field-care action, drag, carry, drop and pick up (41 checks).
- `python Tools/net_test.py --surgery` — medicines, overdose, operating table, organ repair, transplants, organ decay and cooler, supply cabinet, severed limbs, brain transfer and storage, wound repair (49 checks, about 8 minutes).
- `python Tools/net_test.py --transplant` — the body machine grows a body, a limbless player's brain goes into it, and it must then get up and walk (10 checks, about 5 minutes).
- `python Tools/load_test.py` — fills the server to 120 players, each with their own ping, jitter and loss (about 5 minutes; results in `docs/tech/LOAD_TEST.md`).
- `python Tools/net_test.py --items` — guns, magazines and rounds as items, weapon slots, searching a body (19 checks, about 1 minute; `--shots` saves pictures).
- `python Tools/net_test.py --far 90 --seconds 120` — shooting a runner at 90 m on a 200 ms line, comparing every shot on the shooter's screen with the server's verdict (at least 95 % must agree).
- `python Tools/net_test.py --far 90 --low` — the same at the running legs, and whether both sides name the same leg. At least 90 % must agree on hit or miss: a knee is narrow, and jitter on a 200 ms line moves it. Both also check that the other player sees a magazine change.
- `python Tools/net_test.py --devices` — turrets and cameras: set up, load, fire awake, unconscious and as a stored brain, destroy, pack away (21 checks, about 90 seconds; `--shots` saves pictures).
- `python Tools/net_test.py --rejoin` — squad map, disconnecting, coming back to a body or brain, joining late (17 checks, four games, about 5 minutes; `--shots` saves pictures). Two games on one PC need different `-FlatlineToken=` values to be told apart when they return; otherwise the second is a player of its own.
- `python Tools/net_test.py --slots` — three players: role slots, squads and the interim quartermaster (16 checks, about 4 minutes).
- `python Tools/net_test.py --round [--shots]` — two sides on `Front`: quartermaster and machines, resource points and pool, base capture, contest, win, restart, long-range fire, collapse (21 checks, about 4 minutes); `--shots` also saves pictures to `Saved/Round`.
- `python Tools/net_test.py --menu` — one player works the front menu by keys: refused without a password, joining by name, leaving, hosting, changing the window and graphics from the settings page, the frame limit, looking around straight after joining (16 checks, about 1 minute; pictures in `Saved/Menu`).
- `Tools\make-menu.bat` — regenerates the main menu's backdrop `/Game/Maps/Menu` from `make_menu.py`.
- `Tools\make-art.bat` — rebuilds the look in `/Game/Art`: textures from `Art/tiles.py`, models from `Art/models.py`, imported by `import_art.py`. Rerun the `make-*.bat` map scripts after it if material names change.
- `python Tools/gallery.py poses [--boxes]` — every body pose, reloading and treatment, with `--boxes` showing what bullets are tested against.
- `python Tools/gallery.py [range] [front]` — pictures of every gun, the soldiers, the machines and both maps, in `Saved/Gallery`.

### The look (branch `art/retro-pass`)

- Everything is made by code: 35 textures of 64 x 64 and 64 models, all original. `tiles.py` order is the texture layer number, so only append.
- Hits and collision still use the plain boxes; models only show. Arms and legs move for show, and their hit boxes do not follow yet.
- `scene.py` holds what the map scripts share: dressed cover, houses, lorries, sky, light. Lorries stop bullets.
- Do not stretch one box over a very long stretch of ground: a road made as one kilometre-long box rendered black.
- `Tools\make-front.bat` — regenerates the round map `/Game/Maps/Front` from `make_front.py` (overwrites manual edits).
- `Tools\make-range.bat` — regenerates the level `/Game/Maps/Range` from `make_range.py` (overwrites manual edits).
- Open `Flatline.uproject` in UE 5.8 to use the editor. For networked testing use Play → Net Mode → **Play As Client** (runs an in-process dedicated server).

## Menu and server settings
- Main menu: Multiplayer (address, password, recent servers), Host server (round or training range, player limit, password), Settings, Quit. Esc or Start opens the pause menu in a game. Hosting runs the server inside the player's own game.
- A dedicated server reads `Saved/server.ini` (`Password`, `MaxPlayers`) and writes one with defaults on its first start. `-FlatlinePassword=` overrides it, for server and client.
- Player settings live in `GameUserSettings.ini` (`UFlatlineSettings`).

## Repo notes
- Binary assets (`.uasset`, `.umap`, meshes, textures, audio) go through Git LFS (`.gitattributes`).
- `Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/` are ignored.

## Controls (range)
WASD move, Shift sprint, Space jump, C crouch, Z prone, Q/E lean, mouse aim, LMB fire, RMB sights, R swap magazine (hold: check how many rounds are in it), F work the action / chamber,
1-2 or scroll: long gun, sidearm. T: use or leave the turret or camera beside you; while unconscious or in brain storage, step through all of your side's (R loads a turret you stand at). N: the squad leader's map. M medical menu (whoever is in front of you, otherwise yourself), I pack, G drag / let go (next to the operating table: lay the patient on it, or lie down yourself), H carry. In menus: mouse, or arrows + Enter. Esc: pause menu. Gamepad: Start pauses, View opens the pack.
Development: change role in the pack screen, F3 vitals readout, F5 reset yourself and the casualties, F6 reload `tools/medsim/data` on every machine without restarting (a broken file is refused and the old values stay), F7 blow a limb off the body in front of you (or off yourself if nobody is), F8 take out a brain the same way (F5 gets you back into a body), console `flatline.ShowOrgans 1`. Gamepad is mapped too.
