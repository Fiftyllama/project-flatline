# U4 - Scale: handoff and steps

Status: PROPOSED 2026-12-27, order and open questions not yet agreed. Start here, then read `PLANNING_FRAMEWORK.md` (rules and rulings), `docs/tech/LOAD_TEST.md` (numbers) and `game/unreal/README.md` (tools, controls).

**Goal:** a round of about 2 hours on a standalone dedicated server, built for up to 60 per side, players only (no bots: ruling 2026-12-27), played from SteamOS.

## Where things stand (`main`, b8f976c)
- U0-U2 done. U3 is built except stretchers (postponed). Its automated tests pass, but nobody has played it by hand.
- Engines: launcher UE 5.8.4 for daily work; the same version built from source in `C:\UE584` (2026-12-28) for the server. `C:\UE584\flatline-build.sh` repeats that build; the first run took 7.8 hours on this PC.
- Standalone Windows server (2026-12-28, `Tools\package-server.bat`): packaged players on the packaged server pass the round test (21 checks) and the role-slot test (16).
- Networking: Iris. On the standalone server 60 updates a second at 60 players and 52 at 120 (simulated players, i7-8700); the editor build managed 33-34 at 120. Goal of at least 30 at 120: met.
- Packaged clients (2026-12-27, `Tools\package.bat`): Windows Development plays the full round test against the editor server (21 checks) and the role-slot test. Windows Shipping joins a server. Linux Development is packaged but has never been run.
- There are no bots and there will be none (ruling 2026-12-27). The simulated players in `LoadTest.cpp` and the scripted ones in `DevPilot.cpp` are test tools and never part of a round.

**On hold (ruling 2026-12-28):** multiplayer performance is fine as it is; back to it once the designer has scheduled a playtest. *(Assistant's reading: this covers the 120-player test on `servo`, the rest of the sending list, measuring how a client draws 120 soldiers, and the long-run test. Frame rate on the Steam Machine is not included.)*

## Steps
0. **Play U3 by hand** and fix what turns up. Rebuild first: `Tools\build-editor.bat`.
1. **Source-built engine.** Built 2026-12-28 from the 5.8.4 tag; server and editor compile, network tests pass on its server. The unit tests have only been run on the launcher engine.
2. **Standalone server** for Windows and Linux. Windows done 2026-12-28, with `Tools\start-server.bat`. Linux is the main one (ruling 2026-12-28): built the same day with `Tools\package-server.bat Linux` and tested on the designer's box `servo` (Ubuntu 26.04, i9-10850K, home network); the round test (21 checks) and role-slot test (16) pass there with Windows players from this PC. Open: the 120-player test on `servo`, running it as a service. The settings file is done (`Saved/server.ini`: password, player limit). *Done when:* a packaged client plays a round on a packaged server.
3. **Release-build check.** Client side done 2026-12-27, except choosing a role by hand in a Shipping build. Fixed: choosing roles was compiled out of Shipping; a Shipping client ignores the server address the engine normally takes, so it joins with `-FlatlineJoin=address:port`. Every other block left out of Shipping is development-only (injuring, moving, resetting, table reload, test pilots). Built 2026-12-28 (designer's ruling: multiplayer, host server, settings, quit): the front menu, with joining by address or name, an optional password, hosting from the game, settings and a pause menu. Repeat the check on the server once it can be built.
4. **Measure again**: done 2026-12-28 (`docs/tech/LOAD_TEST.md`). Then finish the sending list: shots only to players in earshot or near the bullet. Also measure how a client draws 120 soldiers, which has never been done.
5. **SteamOS client** (Steam Machine, 60 frames a second: ruling 2026-12-28): packaged. First run on the device (2026-12-28) crashed after 68 frames: Unreal 5.8 builds a broken shader that AMD's Linux driver cannot take (fixed by Epic in 5.9, UE-380928). Linux clients are now built with the source engine plus `Tools\engine-5.8-steamos.patch`; the designer confirmed it runs, "tolerably", and leaves its performance for later. Next: gamepad through every menu. Native Linux first, Proton as fallback.
6. ~~Bots~~ Dropped: rounds are all players (ruling 2026-12-27).
7. **Long-run test:** 2-3 hours with simulated players; watch memory, update rate, leftover items and bodies, and disconnects.
8. **The 2-hour session** with real people on the server. This is the exit.

Step 5 can start on the launcher engine if step 1 is held up.

## Questions for the designer
1. ~~Where does the server run?~~ Answered 2026-12-28: a separate Linux machine for the 2-hour session, and Linux is likely the main dedicated server. The Windows server stays for tests on this PC. Open: which machine (at home or rented).
2. ~~How much should bots do?~~ Answered: no bots.
3. ~~Which SteamOS device, what frame rate?~~ Answered 2026-12-28: Steam Machine, 60 frames a second. Open: the resolution.
4. Late joiners' bodies: bought automatically (as built) or decided by the quartermaster?

## Not in U4
Stretchers, vehicles (with brains in them), chemistry, accounts, griefing rules (U5), final art.

## Working notes
- The designer's server window locks the build files. Close it, or build and test in a copy.
- Skill `unreal-solo-dev` holds the edit helpers and the networking and load-test lessons.
- Network tests: `Tools/net_test.py` with `--round --medic --transplant --surgery --slots --items --devices --rejoin`, one at a time; load: `Tools/load_test.py --steps 60,120`.
