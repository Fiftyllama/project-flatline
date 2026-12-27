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
