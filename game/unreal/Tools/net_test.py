"""Network combat test: a dedicated server and two headless clients on this machine.
One client strafes, the other aims at its chest and fires through the normal input path.

    python Tools/net_test.py [--lag 100] [--no-lag-compensation] [--seconds 40] [--min-hits 0.9]

--lag is milliseconds added in each direction. Fails if the hit rate is below --min-hits, or if wounds do not reach
the victim, or if the shooter's machine learns the victim's private vitals.
"""
import argparse
import ctypes
import re
import shlex
import socket
import subprocess
import sys
import time
from pathlib import Path

EDITOR = r"C:\Users\pragos\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
ROOT = Path(__file__).resolve().parent.parent
LOGS = ROOT / "Saved" / "NetTest"
COMMON = "-unattended -nullrhi -nosound -nosplash -stdout -FullStdOutLogOutput -FORCELOGFLUSH".split()


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--lag", type=int, default=100)
    p.add_argument("--no-lag-compensation", action="store_true")
    p.add_argument("--seconds", type=int, default=40)
    p.add_argument("--min-hits", type=float, default=0.9)
    p.add_argument("--medic", action="store_true", help="field care scenario instead of combat")
    p.add_argument("--surgery", action="store_true", help="medicines, operating table and surgery")
    p.add_argument("--transplant", action="store_true", help="a limbless player's brain goes into another body, which must then work")
    p.add_argument("--items", action="store_true", help="guns, magazines, loose rounds, searching a body")
    p.add_argument("--devices", action="store_true", help="turrets and cameras: set up, load, fire awake, unconscious and as a stored brain")
    p.add_argument("--rejoin", action="store_true", help="four players on the Front map: squad map, disconnecting, coming back, joining late")
    p.add_argument("--slots", action="store_true", help="three players on the Front map: role slots, interim quartermaster")
    p.add_argument("--low", action="store_true", help="with --far: aim at the running legs, where both sides must agree on every step")
    p.add_argument("--far", type=int, default=0, help="the shooting test at this many metres (Front map, at most 100): compares what the shooter saw with what the server decided")
    p.add_argument("--menu", action="store_true", help="one player works the front menu by keys: refused, joining, leaving, hosting; pictures in Saved/Menu")
    p.add_argument("--round", action="store_true", help="two sides on the Front map: capture, contest, collapse, restart")
    p.add_argument("--shots", action="store_true", help="with --round: the attacker renders and saves pictures to Saved/Round")
    p.add_argument("--fps", type=int, default=120, help="client frame rate, 0 = unlimited")
    p.add_argument("--port", type=int, default=7787)
    p.add_argument("--client", help="a packaged Development client (.exe) to use for the players instead of the editor build")
    p.add_argument("--server", help="a packaged Development server (FlatlineServer.exe under Flatline/Binaries/Win64) to use instead of the editor build")
    p.add_argument("--remote", help="run the packaged server on another machine: user@host, with --server the path there (key: ~/.ssh/flatline_host)")
    a = p.parse_args()
    address = socket.gethostbyname(a.remote.split("@")[-1]) if a.remote else "127.0.0.1"  # Unreal reads "name:port" without a dot as a protocol, not an address
    LOGS.mkdir(parents=True, exist_ok=True)
    running = []

    def log(name):
        return (LOGS / f"{name}.log").read_text(errors="replace")

    def start(name, *args):
        if name != "server":
            args = (*args, f"-ExecCmds=t.MaxFPS {a.fps}")  # headless clients otherwise run at 1000+ fps and overflow the saved moves
        out = open(LOGS / f"{name}.log", "w")
        packaged = a.client and name != "server"
        if packaged:
            args = [x for x in args if x != "-game"]
        if a.server and name == "server":
            packaged = True
            args = [x for x in args if x != "-server"]
        command = [*([a.server if name == "server" else a.client] if packaged else [EDITOR, str(ROOT / "Flatline.uproject")]), *args, f"-PktLag={a.lag}", *(c for c in COMMON if c != "-nullrhi" or not {"-RoundShots", "-RenderOffscreen"} & set(args))]
        if a.remote and name == "server":
            # -tt: closing the connection also ends the server
            command = ["ssh", "-tt", "-i", str(Path.home() / ".ssh" / "flatline_host"), "-o", "IdentitiesOnly=yes", "-o", "BatchMode=yes", a.remote, shlex.join(command)]
        running.append(subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=out, stderr=subprocess.STDOUT))

    def wait(name, text, count=1, seconds=120):
        end = time.time() + seconds
        while log(name).count(text) < count:
            if time.time() > end:
                sys.exit(f"FAIL: '{text}' never appeared in {name}.log")
            time.sleep(0.5)

    try:
        start("server", f"/Game/Maps/{'Front' if a.round or a.slots or a.rejoin or a.far else 'Range'}", "-server", f"-port={a.port}", *(["-FlatlineFreeJoin=30"] if a.rejoin else []), *(["-FlatlinePassword=secret"] if a.menu else []), *(["-FlatlineResets"] if a.far else []), f"-ExecCmds=flatline.LagCompensation {int(not a.no_lag_compensation)}")
        wait("server", f"listening on port {a.port}")
        if a.menu:
            start("medic", "-game", "-FlatlinePilot=menu", f"-FlatlineTestPort={a.port}", "-RenderOffscreen", "-ResX=1280", "-ResY=720", "-windowed")
            wait("medic", "MEDIC done", seconds=240)
            print("\n".join(re.findall(r"MEDIC (?:PASS|FAIL).*", log("medic"))))
            secret = "secret" in "".join(line for line in log("server").splitlines() if "FlatlinePassword" not in line)
            print("FAIL" if secret else "PASS", "the password stays out of the server's log")
            ok = "failures=0" in log("medic") and not secret
            print("PASS" if ok else "FAIL")
            return 0 if ok else 1
        if a.transplant:
            start("medic", f"{address}:{a.port}", "-game", "-FlatlinePilot=transplant")
            start("patient", f"{address}:{a.port}", "-game", "-FlatlinePilot=nugget")
            wait("medic", "MEDIC done", seconds=330)
            print("\n".join(re.findall(r"MEDIC (?:PASS|FAIL).*", log("medic"))))
            body = re.findall(r"NEWBODY .*", log("patient"))
            print("\n".join(body[::3]))
            ok = "failures=0" in log("medic") and bool(body) and "arms=2 crawl=0 legs=0" in body[-1]
            print("PASS" if ok else "FAIL")
            return 0 if ok else 1
        if a.devices:
            start("medic", f"{address}:{a.port}", "-game", "-FlatlinePilot=devices", *(["-RenderOffscreen", "-ResX=1280", "-ResY=720", "-RoundShots"] if a.shots else []))
            start("patient", f"{address}:{a.port}", "-game", "-FlatlinePilot=stored")
            wait("medic", "MEDIC done", seconds=240)
            print("\n".join(re.findall(r"MEDIC (?:PASS|FAIL).*", log("medic"))))
            ok = "failures=0" in log("medic")
            print("PASS" if ok else "FAIL")
            return 0 if ok else 1
        if a.items:
            start("medic", f"{address}:{a.port}", "-game", "-FlatlinePilot=items", *(["-RenderOffscreen", "-ResX=1280", "-ResY=720", "-RoundShots"] if a.shots else []))
            start("patient", f"{address}:{a.port}", "-game", "-FlatlinePilot=still")
            wait("medic", "MEDIC done", seconds=200)
            print("\n".join(re.findall(r"MEDIC (?:PASS|FAIL).*", log("medic"))))
            ok = "failures=0" in log("medic")
            print("PASS" if ok else "FAIL")
            return 0 if ok else 1
        if a.rejoin:
            def join(name, pilot, token, *args):
                start(name, f"{address}:{a.port}", "-game", f"-FlatlinePilot={pilot}", f"-FlatlineToken={token}", *args)
                return running[-1]
            join("medic", "leader", "test-leader-0000001", *(["-RenderOffscreen", "-ResX=1280", "-ResY=720", "-RoundShots"] if a.shots else []))
            wait("server", "ROUND player joins", 1)
            join("target", "still", "test-enemy-00000001")
            wait("server", "ROUND player joins", 2)
            mate = join("patient", "leaver", "test-mate-000000001")
            wait("medic", "MEDIC PASS map opens", seconds=90)
            time.sleep(3)
            mate.kill()
            wait("medic", "MEDIC want back")
            mate = join("patient2", "leaver", "test-mate-000000001")
            wait("medic", "MEDIC want crash", seconds=210)
            # Frozen, not ended: a silent line, as when the network drops. Killing it would be noticed at once on one PC.
            # The game takes about as long to start as the server waits for a silent line, so the new one starts first.
            old, mate = mate, join("patient3", "leaver", "test-mate-000000001")
            time.sleep(10)
            ctypes.windll.ntdll.NtSuspendProcess(ctypes.c_void_p(int(old._handle)))
            wait("medic", "MEDIC want gone", seconds=210)
            time.sleep(5)  # long enough to report what it got back
            mate.kill()
            wait("medic", "MEDIC want brain", seconds=210)
            join("patient4", "leaver", "test-mate-000000001")
            join("late", "still", "test-late-000000001")
            wait("medic", "MEDIC done", seconds=330)
            print("\n".join(re.findall(r"MEDIC (?:PASS|FAIL).*", log("medic"))))
            print("\n".join(re.findall(r"ROUND .*", log("server"))))
            state = [re.findall(r"LEAVER (rounds=\S+ items=\d+)", log(name)) for name in ("patient", "patient2", "patient3")]
            print("fresh, spent, after returning:", state[0][:1], state[0][-1:], state[1][-1:], state[2][-1:])
            checks = {
                "kept guns and pack": all(state) and state[0][-1] != state[0][2] and state[0][-1] == state[1][-1] == state[2][-1],
                "returns to its brain": "BRAIN place=" in log("patient4"),
                "newcomer waits in storage": "BRAIN place=" in log("late"),
                "took over from the dead line": "takes over from a dead line" in log("server"),
                "tokens stay secret": not any("test-mate" in line and "FlatlineToken" not in line for line in log("medic").splitlines()),
            }
            for name, good in checks.items():
                print("PASS" if good else "FAIL", name)
            ok = "failures=0" in log("medic") and all(checks.values())
            print("PASS" if ok else "FAIL")
            return 0 if ok else 1
        if a.slots:
            # One after the other: the first and third player land on the same side.
            for i, (name, pilot) in enumerate((("patient", "buyer"), ("target", "still"), ("medic", "slots"))):
                start(name, f"{address}:{a.port}", "-game", f"-FlatlinePilot={pilot}")
                wait("server", "ROUND player joins", i + 1)
            wait("medic", "MEDIC done", seconds=330)
            print("\n".join(re.findall(r"MEDIC (?:PASS|FAIL).*", log("medic"))))
            print("\n".join(re.findall(r"ROUND .*", log("server"))))
            ok = "failures=0" in log("medic")
            print("PASS" if ok else "FAIL")
            return 0 if ok else 1
        if a.round:
            start("medic", f"{address}:{a.port}", "-game", "-FlatlinePilot=attack", *(["-RenderOffscreen", "-ResX=1280", "-ResY=720", "-RoundShots"] if a.shots else []))
            start("patient", f"{address}:{a.port}", "-game", "-FlatlinePilot=defend")
            wait("medic", "MEDIC done", seconds=300)
            time.sleep(1)
            print("\n".join(re.findall(r"MEDIC (?:PASS|FAIL).*", log("medic"))))
            print("\n".join(re.findall(r"ROUND .*", log("server"))))
            ok = "failures=0" in log("medic")
            print("PASS" if ok else "FAIL")
            return 0 if ok else 1
        if a.medic or a.surgery:
            start("medic", f"{address}:{a.port}", "-game", f"-FlatlinePilot={'surgeon' if a.surgery else 'medic'}")
            start("patient", f"{address}:{a.port}", "-game", f"-FlatlinePilot={'still' if a.surgery else 'idle'}")
            wait("medic", "MEDIC done", seconds=560)
            time.sleep(2)
            lines = re.findall(r"MEDIC (?:PASS|FAIL).*", log("medic"))
            print("\n".join(lines))
            spot = [re.findall(r"PILOT (?:idle|still) pos=V\(X=([-\d.]+), Y=([-\d.]+)", log("patient"))[-1], re.findall(r"other_pos=V\(X=([-\d.]+), Y=([-\d.]+)", log("medic"))[-1]]
            apart = sum((float(x) - float(y)) ** 2 for x, y in zip(*spot)) ** 0.5
            print(f"patient's own position and the medic's view of it differ by {apart:.0f} cm")
            stale = log("server").count("TimeStamp expired")
            print(f"moves rejected as stale: {stale}")
            reloaded = [n for n in ("server", "medic", "patient") if "RELOAD Data tables reloaded" in log(n)]
            overflow = sum(log(n).count("Hit limit of 96 saved moves") for n in ("medic", "patient"))
            print(f"saved move overflows: {overflow}")
            if a.medic:
                print(f"tables reloaded on: {reloaded}")
            if a.medic:
                views = re.findall(r"VIEW conscious=(\d) watching=(\S+)", log("patient"))
                watched = any(c == "0" and name != "None" for c, name in views)
                own = all(name == "None" for c, name in views[-3:]) and views[-1][0] == "1"
                print(f"watched others while unconscious: {watched}  own view back after revival: {own}")
            if a.surgery:
                states = re.findall(r"BRAIN place=(\d) cooled=(\d) .*own=(\d)", log("patient"))
                followed = {"1", "3"} <= {place for place, _, _ in states} and "0" in {own for _, _, own in states}
                returned = log("patient").rfind("PILOT still") > log("patient").rfind("BRAIN place")
                print(f"player followed their brain and could watch others: {followed}  back in a body: {returned}")
            ok = (not a.medic or (watched and own)) and (not a.surgery or (followed and returned)) and "failures=0" in log("medic") and apart < 15 and stale < 5 and overflow == 0 and (a.surgery or len(reloaded) == 3)
            print("PASS" if ok else "FAIL")
            return 0 if ok else 1
        start("shooter", f"{address}:{a.port}", "-game", "-FlatlinePilot=shoot", f"-FlatlineFar={a.far}", *(["-FlatlineAimLow"] if a.low else []))
        start("target", f"{address}:{a.port}", "-game", "-FlatlinePilot=strafe", f"-FlatlineFar={a.far}", *(["-FlatlineAimLow"] if a.low else []))
        wait("server", "Join succeeded", 2)
        time.sleep(a.seconds)
    finally:
        for process in reversed(running):
            process.kill()

    shots = re.findall(r"SHOT shooter=\S+ victim=(\S+) .*rewind_ms=(\d+)", log("server"))
    hits = sum(victim != "none" for victim, _ in shots)
    rewinds = [int(ms) for _, ms in shots] or [0]
    pings = [int(x) for x in re.findall(r"ping=(\d+)", log("shooter"))][-1:]
    wounded = any(int(x) > 0 for x in re.findall(r"bleed=(\d+)", log("target")))
    seen = any(int(x) > 0 for x in re.findall(r"other_bleeding=(-?\d+)", log("shooter")))
    leaked = any(int(x) > 0 for x in re.findall(r"other_blood_known=(-?\d+)", log("shooter")))
    print(f"shots {len(shots)}  hits {hits}  rewind {min(rewinds)}-{max(rewinds)} ms  ping {pings} ms")
    print(f"victim feels wounds: {wounded}  shooter sees bleeding: {seen}  private vitals leaked: {leaked}")
    # At long range the runner often turns while the bullet is on its way, which is a fair miss; there the agreement counts.
    # Shot by shot: the shooter's own bullet on screen against the server's.
    server = dict(re.findall(r"SHOT shooter=\S+ victim=(?:none|\S+) .* id=(\d+) hit=(\d)", log("server")))
    parts = [(r, seen.get(i)) for seen in [dict(re.findall(r"SEEN id=(\d+) .*region=(-?\d+)", log("shooter")))] for r, i in re.findall(r"SHOT shooter=\S+ victim=\S+ region=(-?\d+) .* id=(\d+)", log("server")) if i in seen]
    names = {"-1": "miss", "0": "head", "1": "chest", "2": "groin", "3": "arm_l", "4": "arm_r", "5": "leg_l", "6": "leg_r"}
    print("same body part on both sides:", sum(x == y for x, y in parts), "of", len(parts), " server / screen where not:", [f"{names.get(x, x)}/{names.get(y, y)}" for x, y in parts if x != y])
    seen_shots = dict(re.findall(r"SEEN id=(\d+) hit=(\d)", log("shooter")))
    both = server.keys() & seen_shots.keys()
    agree = sum(server[i] == seen_shots[i] for i in both)
    false_hits = sum(seen_shots[i] == "1" and server[i] == "0" for i in both)
    flights = [int(x) for x in re.findall(r"flight_ms=(\d+)", log("server"))] or [0]
    print(f"screen and server agree on {agree} of {len(both)}  seen as a hit but refused: {false_hits}  flight {min(flights)}-{max(flights)} ms")
    reload_seen = not a.far or "other_hands=1" in log("target")
    print("the other player sees the magazine change:", reload_seen)
    ok = reload_seen and bool(both) and agree / len(both) >= (0.9 if a.low else 0.95) and bool(shots) and hits / len(shots) >= (0.3 if a.low else 0.6 if a.far else a.min_hits) and (not hits or (wounded and seen)) and not leaked
    print("PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
