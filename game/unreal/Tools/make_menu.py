"""Builds the main menu's backdrop: /Game/Maps/Menu. Re-running replaces it. Run with Tools\\make-menu.bat."""
import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
import scene
from scene import bags, barrier, berm, box, crates, dice, house, lamp, marker, model, tree, truck

scene.start("/Game/Maps/Menu")
box("Ground", 5000, 0, -50, 40000, 40000, 50, "Ground")
box("Track", 2500, 700, 0, 9000, 420, 1, "Mud", yaw=9, collide=False)
model("truck", 900, 430, 0, 201)
model("sandbags_300", 420, 130, 0, 100)
model("item_ammo", 372, 60, 0, 20)
model("rifle", 392, 178, 34, 95, 1, -62)
model("drum", 610, 40)
lamp(610, 40, 125, 26, 1300, (1.0, 0.42, 0.12))
model("flash", 610, 40, 86, 0, (1.5, 3.4, 3.4), 90)
model("truck_wreck", 2700, -500, 0, 40)
house("House", 2300, 1500)
for x, y in ((1500, -260), (1900, 760), (3300, 500), (4200, -900), (1250, 1500)):
    tree(x, y)
for i in range(7):
    model("pole", 700 + i * 1500, 850 + i * 240, 0, 99)
for i in range(5):
    model("wire", 1100 + i * 300, -120 - i * 18, 0, -4)
for i, y in enumerate((-2600, 900, 4600)):
    model("ruin", 9500 + i * 900, y, -40, 70 + i * 12, 1.2)
for y in range(-9000, 9001, 9000):
    model("hills", 15000, y, -120, 90, (1, 1.4, 1.2))
camera = scene.actors.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0, 0, 135), unreal.Rotator(0, 1, 2))
camera.set_editor_property("auto_activate_for_player", unreal.AutoReceiveInput.PLAYER0)
scene.weather(-6.0, 196.0, 1.6, 0.03)
scene.finish("MENU")
