# Load test, 2026-12-27

`python game/unreal/Tools/load_test.py [--real 5]`. Code: `game/unreal/Source/Flatline/LoadTest.h`.

**Setup:** `Front`, i7-8700 (6 cores, 2017), editor build running as a server, 60 updates a second at most. Players run, shoot, get hit and dress wounds; 80% of them around the three middle points. Every player has a fixed line of their own: 15-300 ms ping, 1-60 ms jitter, 0-4% loss.
Most are simulated in the server: everything is really built and sent, and acknowledged late through the engine's packet code, but no client unpacks it. Checked against five real clients: 34.2 kB/s each for both kinds at 40 players, 13.8 (simulated) against 13.3 (real) at 120.

| Players | Updates/s | Work per update, ms | of which sending | game + movement | kB/s per player |
|---|---|---|---|---|---|
| 20 | 60 | 4.6 | 2.2 | 2.3 | 18 |
| 40 | 55 | 13.9 | 8.4 | 5.3 | 34 |
| 60 | 28 | 34.9 | 28.4 | 6.2 | 49 |
| 80 | 18 | 55.5 | 46.5 | 8.5 | 31 |
| 100 | 14 | 73.1 | 60.4 | 12.1 | 23 |
| 120 | 11 | 88.6 | 73.0 | 14.9 | 19 |

**What a player notices** (real clients; time between updates of a moving soldier, median / worst 5%): 33 / 50-70 ms at 40 players; at 120, 130-220 / 470-780 ms for soldiers within 100 m.

**Sending soldiers less often** (60 -> 20 -> 10 times a second): 60 players went from 28 to 53 and 56 updates a second. 120 stayed at 11: the server is so slow that everyone is due every time anyway.

**Conclusions**
- Sending every soldier to every player is the limit. Bandwidth is not.
- Game rules, medicine and movement fit at 120 (about 15 ms), with room for only about 15 ms of sending at 30 updates a second.
- Needed: near soldiers often, far ones rarely, and data prepared once for all receivers instead of once per player.
- `MaxPlayers` was the engine's default of 16; now 120.

**Limits of the test:** editor build, not a standalone server; an old CPU; the cost of real network cards and 120 real uploads is not in it; no drawing was measured on the clients.

# After switching to Iris, 2026-12-27

Same test, PC and players. Iris is Unreal's newer replication system: it prepares a soldier's state once for all receivers. Epic's 5.8 release notes call it production-ready; its documentation pages still say experimental. It replaces the Replication Graph plan (a server can use only one of them). Settings: `game/unreal/Config/DefaultEngine.ini`.

| Players | Updates/s before | after | Work per update, ms | of which sending | game | medicine | kB/s per player |
|---|---|---|---|---|---|---|---|
| 40 | 55 | 60 | 6.6 | 3.5 | 1.8 | 0.03 | 22 |
| 60 | 28 | 56 | 13.0 | 6.5 | 3.8 | 0.06 | 29 |
| 120 | 10-11 | 34 | 28.9 | 17.9 | 5.0 | 0.08 | 37 |

With five real clients on the same PC taking part of the processor, 120 players ran at 27.5.

**Time between updates of a moving soldier at 120 players** (real clients, median / worst 5%):

| Soldier | ms |
|---|---|
| Within 100 m | 34-45 / 80-115 |
| 100-300 m | 100-120 / 140-370 |
| Beyond 300 m | 100-120 / 365-400 |
| More than 100 m away and aimed at | 33-48 / 50-100 |

**Who hears about a soldier how often:** every update within 60 m or along the line of aim (8 m wide, out to 900 m); in the view cone less with distance; every third update to 150 m; every tenth beyond.

**Also changed:** a body no longer asks every soldier whether they are treating it (that loop grew with the square of the player count).
**Limits** are those above. Not yet done: sending shots only to players in earshot or near the bullet; teammate positions for the squad leader's map.

# Standalone server, 2026-12-28

Same test and PC, packaged Windows server (Development) from the source-built engine: `load_test.py --steps 60,120 --server <FlatlineServer.exe>`. Two runs agreed within 1%; this is the second.

| Players | Updates/s | Work per update, ms (worst 5%) | of which sending | game | medicine | kB/s per player |
|---|---|---|---|---|---|---|
| 60 | 60 (the cap) | 7.1 (8.0) | 4.6 | 1.1 | 0.04 | 25 |
| 120 | 52 | 18.7 (21.6) | 12.8 | 1.9 | 0.07 | 44 |

Players are still simulated, and no real clients shared the processor.
