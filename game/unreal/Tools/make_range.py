"""Builds the greybox training range as an editable level: /Game/Maps/Range. Re-running replaces it.
Run with Tools\\make-range.bat."""
import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
import scene
from scene import bags, barrier, berm, box, crates, dice, house, lamp, marker, model, tree, truck

scene.start("/Game/Maps/Range")
actors = scene.actors

box("Ground", 1500, 0, -50, 7000, 5000, 50, "Ground")
for i, (x, y, sx, sy) in enumerate([(-1990, 0, 20, 5000), (4990, 0, 20, 5000), (1500, -2490, 7000, 20), (1500, 2490, 7000, 20)]):
    box(f"Boundary{i}", x, y, 0, sx, sy, 300, "Tin")

# Room with a doorway (100 x 210) and a window.
box("Room_Left", 1000, -260, 0, 20, 420, 280, "Plaster")
box("Room_Right", 1000, 260, 0, 20, 420, 280, "Plaster")
box("Room_Lintel", 1000, 0, 210, 20, 100, 70, "Plaster")
box("Room_Back_Low", 1700, 0, 0, 20, 940, 95, "Plaster")
box("Room_Back_High", 1700, 0, 195, 20, 940, 85, "Plaster")
box("Room_Back_L", 1700, -290, 95, 20, 360, 100, "Plaster")
box("Room_Back_R", 1700, 290, 95, 20, 360, 100, "Plaster")
box("Room_SideL", 1350, -460, 0, 680, 20, 280, "Plaster")
box("Room_SideR", 1350, 460, 0, 680, 20, 280, "Plaster")
box("Room_Roof", 1350, 0, 280, 720, 940, 20, "Planks")
model("roof", 1350, 0, 300, 0, (0.84, 1.42, 1))

# Cover at crouch and prone heights, a crawl gap, and steps.
for i, (x, y) in enumerate([(300, -500), (500, 600), (2300, -400), (2500, 500), (3100, 0)]):
    bags(f"LowCover{i}", x, y, 0, 60, 260, 100)
for i, (x, y) in enumerate([(700, -1200), (2100, 1200)]):
    bags(f"ProneCover{i}", x, y, 0, 60, 300, 45)
box("CrawlGap_Roof", 600, 1350, 95, 300, 300, 120)
box("CrawlGap_L", 600, 1190, 0, 300, 20, 95)
box("CrawlGap_R", 600, 1510, 0, 300, 20, 95)
for i in range(6):
    box(f"Step{i}", 2300 + i * 40, -1500, 0, 40, 300, 25 * (i + 1))
box("Platform", 2750, -1500, 0, 450, 500, 150)
for i, (x, y, h) in enumerate([(100, 1000, 180), (1500, 1500, 240), (1600, -1400, 200), (3300, 1100, 220), (3500, -900, 180)]):
    crates(f"Block{i}", x, y, 160, 160, h)

for i, y in enumerate([-300, -100, 100, 300]):
    s = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-800, y, 95), unreal.Rotator(0, 0, 0))
    s.set_actor_label(f"PlayerStart{i}")


marker("Casualty_Near", 0, 0, ["Casualty"], 95, 180)
marker("Casualty_Room", 1400, 150, ["Casualty"], 95, 180)
marker("Casualty_Patrol", 2000, -900, ["Casualty", "Patrol"], 95, 180)
marker("Casualty_Far", 4000, 200, ["Casualty"], 95, 180)

# Theatre behind the player starts, open towards them.
box("Theatre_Back", -1700, 0, 0, 20, 1000, 280, "Planks")
box("Theatre_L", -1450, -500, 0, 500, 20, 280, "Planks")
box("Theatre_R", -1450, 500, 0, 500, 20, 280, "Planks")
box("Theatre_Canvas", -1460, 0, 284, 560, 1060, 6, "Tarp", collide=False)
lamp(-1350, 0, 205, 16)
lamp(-1500, -300, 215, 7)
lamp(-1500, 300, 215, 7)
box("Theatre_Floor", -1450, 0, 0, 500, 1000, 1, "Floor", collide=False)
box("Room_Floor", 1350, 0, 0, 690, 900, 1, "Floor", collide=False)
marker("OperatingTable", -1350, 0, ["OperatingTable"], 0, 90)
marker("BrainStorage", -1500, -420, ["BrainStorage"], 0, 90)
marker("OrganPrinter", -1650, 230, ["OrganPrinter"], 0, 0)
marker("BodyMachine", -1650, -230, ["BodyMachine"], 0, 0)
marker("SupplyCabinet", -1500, 420, ["SupplyCabinet"], 0, 90)

# Only looks from here on, except the lorries.
truck("Truck", 3900, -1950, 172)
truck("Wreck", 4350, 1850, -140, wreck=True)
for x, y in ((250, -2100), (1900, 2150), (3000, -2200), (4700, 900), (-900, 2100)):
    tree(x, y)
for x, y in ((900, -620), (960, -560), (3350, 1350), (-1150, -650)):
    model("drum", x, y, 0, dice.uniform(0, 360))
for x, y in ((1050, 640), (2900, -1150), (1760, -640)):
    model("rubble", x, y, 0, dice.uniform(0, 360))
for x in range(-1600, 5000, 1600):
    model("pole", x, -2380, 0, 90)
for i in range(22):
    model("wire", -1850 + i * 310, 2490, 296, 0, 0.6)
    model("wire", -1850 + i * 310, -2490, 296, 0, 0.6)
scene.skyline(9000, 6000)
scene.weather()
scene.finish("RANGE")
