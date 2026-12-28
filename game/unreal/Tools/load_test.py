"""Load test: a dedicated server filled step by step, every player with their own ping, jitter and packet loss.

    python Tools/load_test.py [--steps 20,40,60,80,100,120] [--real 0]

Most players are simulated inside the server (Source/Flatline/LoadTest.h): the server really builds and sends everything for
them and gets real, delayed acknowledgements. --real adds that many real clients, to check the simulated ones against and to
measure how often a player hears about the others.
"""
import argparse
import re
import subprocess
import sys
import time
from pathlib import Path

EDITOR = r"C:\Users\pragos\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
ROOT = Path(__file__).resolve().parent.parent
LOGS = ROOT / "Saved" / "LoadTest"
COMMON = "-unattended -nullrhi -nosound -nosplash -stdout -FullStdOutLogOutput -FORCELOGFLUSH".split()
# Round trip ms, jitter ms, loss %
LINES = [(20, 2, 0), (45, 4, 0), (60, 30, 2), (90, 6, 0), (140, 10, 1), (260, 40, 3), (35, 3, 0), (180, 8, 0)]


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--steps", default="20,40,60,80,100,120")
    p.add_argument("--real", type=int, default=0)
    p.add_argument("--fps", type=int, default=60)
    p.add_argument("--port", type=int, default=7788)
    p.add_argument("--set", default="", help="extra console settings for the server, comma separated")
    p.add_argument("--extra", default="", help="extra server arguments")
    p.add_argument("--server", help="a packaged Development server (FlatlineServer.exe under Flatline/Binaries/Win64) to measure instead of the editor build")
    a = p.parse_args()
    LOGS.mkdir(parents=True, exist_ok=True)
    running = []

    def log(name):
        return (LOGS / f"{name}.log").read_text(errors="replace")

    def start(name, *args, priority=subprocess.NORMAL_PRIORITY_CLASS):
        out = open(LOGS / f"{name}.log", "w")
        program = [EDITOR, str(ROOT / "Flatline.uproject")]
        if a.server and name == "server":
            program = [a.server]
            args = [x for x in args if x != "-server"]
        running.append(subprocess.Popen([*program, *args, *COMMON], stdout=out, stderr=subprocess.STDOUT, creationflags=priority))
        return running[-1]

    def wait(name, text, process, seconds):
        end = time.time() + seconds
        while text not in log(name):
            if time.time() > end or process.poll() is not None:
                print(f"FAIL: '{text}' never appeared in {name}.log")
                return False
            time.sleep(0.5)
        return True

    try:
        # Shots are not logged: a line per shot would be measured too.
        server = start("server", "/Game/Maps/Front", "-server", f"-port={a.port}", f"-FlatlineLoad={a.steps}", f"-LoadReal={a.real}",
                       "-LogCmds=LogFlatline Warning", *([f"-ExecCmds={a.set}"] if a.set else []), *a.extra.split(), priority=subprocess.HIGH_PRIORITY_CLASS)
        if not wait("server", f"listening on port {a.port}", server, 120):
            return 1
        for i in range(a.real):
            rtt, jitter, loss = LINES[i % len(LINES)]
            start(f"client{i}", f"127.0.0.1:{a.port}", "-game", "-FlatlinePilot=crowd", f"-ExecCmds=t.MaxFPS {a.fps}", f"-PktLagMin={rtt // 2}", f"-PktLagMax={rtt // 2 + jitter}",
                  f"-PktIncomingLagMin={rtt // 2}", f"-PktIncomingLagMax={rtt // 2 + jitter}", f"-PktLoss={loss}", f"-PktIncomingLoss={loss}")
        done = wait("server", "LOAD done", server, 120 + 60 * len(a.steps.split(",")) + 30 * a.real)
    finally:
        for process in reversed(running):
            process.kill()
    print("\n".join(re.findall(r"LOAD .*", log("server"))))
    for i in range(a.real):
        rtt, jitter, loss = LINES[i % len(LINES)]
        print(f"client{i} line {rtt} ms, jitter {jitter}, loss {loss}%")
        print("\n".join("  " + line for line in re.findall(r"CROWD .*", log(f"client{i}"))[::3]))
    for path in LOGS.glob("*.log"):
        for line in re.findall(r".*(?:Assertion failed|Fatal error|Ensure condition failed).*", path.read_text(errors="replace"))[:2]:
            print(path.name, line[:200])
    return 0 if done else 1


if __name__ == "__main__":
    sys.exit(main())
