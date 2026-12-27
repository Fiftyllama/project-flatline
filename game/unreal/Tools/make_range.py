"""Builds the greybox training range as an editable level: /Game/Maps/Range. Re-running replaces it.
Run with Tools\\make-range.bat."""
import unreal

MAP = "/Game/Maps/Range"
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
if unreal.EditorAssetLibrary.does_asset_exist(MAP):
    levels.load_level(MAP)
    for a in actors.get_all_level_actors():
        actors.destroy_actor(a)
else:
    levels.new_level(MAP)

cube = unreal.load_asset("/Engine/BasicShapes/Cube")
grid = unreal.load_asset("/Engine/EngineMaterials/WorldGridMaterial")
plain = unreal.load_asset("/Engine/BasicShapes/BasicShapeMaterial")


def box(name, x, y, z, sx, sy, sz, material=plain, pitch=0.0):
    """Centre x/y and bottom z, sizes in cm."""
    a = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x, y, z + sz / 2), unreal.Rotator(0, pitch, 0))
    a.static_mesh_component.set_static_mesh(cube)
    a.static_mesh_component.set_material(0, material)
    a.set_actor_scale3d(unreal.Vector(sx / 100, sy / 100, sz / 100))
    a.set_actor_label(name)
    return a


box("Ground", 1500, 0, -50, 7000, 5000, 50, grid)
for i, (x, y, sx, sy) in enumerate([(-1990, 0, 20, 5000), (4990, 0, 20, 5000), (1500, -2490, 7000, 20), (1500, 2490, 7000, 20)]):
    box(f"Boundary{i}", x, y, 0, sx, sy, 300)

# Room with a doorway (100 x 210) and a window.
box("Room_Left", 1000, -260, 0, 20, 420, 280)
box("Room_Right", 1000, 260, 0, 20, 420, 280)
box("Room_Lintel", 1000, 0, 210, 20, 100, 70)
box("Room_Back_Low", 1700, 0, 0, 20, 940, 95)
box("Room_Back_High", 1700, 0, 195, 20, 940, 85)
box("Room_Back_L", 1700, -290, 95, 20, 360, 100)
box("Room_Back_R", 1700, 290, 95, 20, 360, 100)
box("Room_SideL", 1350, -460, 0, 680, 20, 280)
box("Room_SideR", 1350, 460, 0, 680, 20, 280)
box("Room_Roof", 1350, 0, 280, 720, 940, 20)

# Cover at crouch and prone heights, a crawl gap, and steps.
for i, (x, y) in enumerate([(300, -500), (500, 600), (2300, -400), (2500, 500), (3100, 0)]):
    box(f"LowCover{i}", x, y, 0, 60, 260, 100)
for i, (x, y) in enumerate([(700, -1200), (2100, 1200)]):
    box(f"ProneCover{i}", x, y, 0, 60, 300, 45)
box("CrawlGap_Roof", 600, 1350, 95, 300, 300, 120)
box("CrawlGap_L", 600, 1190, 0, 300, 20, 95)
box("CrawlGap_R", 600, 1510, 0, 300, 20, 95)
for i in range(6):
    box(f"Step{i}", 2300 + i * 40, -1500, 0, 40, 300, 25 * (i + 1))
box("Platform", 2750, -1500, 0, 450, 500, 150)
for i, (x, y, h) in enumerate([(100, 1000, 180), (1500, 1500, 240), (1600, -1400, 200), (3300, 1100, 220), (3500, -900, 180)]):
    box(f"Block{i}", x, y, 0, 160, 160, h)

for i, y in enumerate([-300, -100, 100, 300]):
    s = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-800, y, 95), unreal.Rotator(0, 0, 0))
    s.set_actor_label(f"PlayerStart{i}")


def marker(name, x, y, tags, z=95, yaw=180):
    """The game mode spawns what the tags name."""
    t = actors.spawn_actor_from_class(unreal.TargetPoint, unreal.Vector(x, y, z), unreal.Rotator(0, 0, yaw))
    t.set_editor_property("tags", tags)
    t.set_actor_label(name)


marker("Casualty_Near", 0, 0, ["Casualty"])
marker("Casualty_Room", 1400, 150, ["Casualty"])
marker("Casualty_Patrol", 2000, -900, ["Casualty", "Patrol"])
marker("Casualty_Far", 4000, 200, ["Casualty"])

# Theatre behind the player starts, open towards them.
box("Theatre_Back", -1700, 0, 0, 20, 1000, 280)
box("Theatre_L", -1450, -500, 0, 500, 20, 280)
box("Theatre_R", -1450, 500, 0, 500, 20, 280)
marker("OperatingTable", -1350, 0, ["OperatingTable"], 0, 90)
marker("BrainStorage", -1500, -420, ["BrainStorage"], 0, 90)
marker("OrganPrinter", -1650, 230, ["OrganPrinter"], 0, 0)
marker("BodyMachine", -1650, -230, ["BodyMachine"], 0, 0)
marker("SupplyCabinet", -1500, 420, ["SupplyCabinet"], 0, 90)

sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 900), unreal.Rotator(0, -48, -35))
sun.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
sun.light_component.set_intensity(2.2)
sun.light_component.set_editor_property("atmosphere_sun_light", True)
actors.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0))
sky = actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 900))
sky.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
sky.light_component.set_editor_property("real_time_capture", True)
fog = actors.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0, 0, 0))

ok = levels.save_current_level()
unreal.log(f"RANGE saved={ok} actors={len(actors.get_all_level_actors())}")
