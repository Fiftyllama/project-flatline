"""Pictures for judging the art, into Saved/Gallery: python Tools/gallery.py [range] [front] [menu] [poses]"""
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EDITOR = r"C:\Users\pragos\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
boxes = "--boxes" in sys.argv  # with the hit boxes drawn over the bodies
for name in [a for a in sys.argv[1:] if a != "--boxes"] or ["range", "front"]:
    log = ROOT / "Saved" / f"gallery_{name}.log"
    pilot = name if name in ("menu", "poses") else "gallery"
    with open(log, "w") as out:
        game = subprocess.Popen([EDITOR, str(ROOT / "Flatline.uproject"), f"/Game/Maps/{'Range' if name == 'poses' else name.capitalize()}", "-game", f"-FlatlinePilot={pilot}", "-RenderOffscreen", "-UseFixedTimeStep", "-FPS=60", "-ResX=1600", "-ResY=900", "-windowed", "-unattended", *(["-ExecCmds=flatline.ShowOrgans 1"] if boxes else []), "-nosound", "-nosplash", "-stdout", "-FullStdOutLogOutput", "-FORCELOGFLUSH"], stdin=subprocess.DEVNULL, stdout=out, stderr=subprocess.STDOUT)
    end = time.time() + 260
    try:
        while time.time() < end and game.poll() is None and "MEDIC done" not in log.read_text(errors="replace"):
            time.sleep(1)
        time.sleep(2)
    finally:
        game.kill()
    text = log.read_text(errors="replace")
    print(name, re.findall(r"MEDIC done.*", text), sorted(set(re.findall(r"(?:Fatal error|Failed to compile Material|error X\d+|Failed to find object '[^']+|Material .* missing).*", text)))[:12])
