"""Builds the main menu's backdrop: /Game/Maps/Menu. Re-running replaces it. Run with Tools\\make-menu.bat."""
import unreal

MAP = "/Game/Maps/Menu"
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
if unreal.EditorAssetLibrary.does_asset_exist(MAP):
    levels.load_level(MAP)
    for a in actors.get_all_level_actors():
        actors.destroy_actor(a)
else:
    levels.new_level(MAP)

cube = unreal.load_asset("/Engine/BasicShapes/Cube")
plain = unreal.load_asset("/Engine/BasicShapes/BasicShapeMaterial")


def box(name, x, y, z, sx, sy, sz, yaw=0.0):
    """Centre x/y and bottom z, sizes in cm."""
    a = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x, y, z + sz / 2), unreal.Rotator(0, 0, yaw))
    a.static_mesh_component.set_static_mesh(cube)
    a.static_mesh_component.set_material(0, plain)
    a.set_actor_scale3d(unreal.Vector(sx / 100, sy / 100, sz / 100))
    a.set_actor_label(name)


box("Ground", 5000, 0, -50, 16000, 16000, 50)
for i, (x, y, sx, sy, h, yaw) in enumerate([(900, 420, 300, 60, 110, 20), (1500, 900, 600, 500, 300, -8), (2600, 250, 900, 40, 260, 78), (3200, 1500, 800, 700, 420, 12), (4200, 600, 200, 200, 700, 0), (5200, 2400, 1200, 900, 520, -15)]):
    box(f"Shape{i}", x, y, 0, sx, sy, h, yaw)

camera = actors.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0, 0, 150), unreal.Rotator(0, 2, 8))
camera.set_editor_property("auto_activate_for_player", unreal.AutoReceiveInput.PLAYER0)

sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 900), unreal.Rotator(0, -7, 205))
sun.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
sun.light_component.set_intensity(2.0)
sun.light_component.set_editor_property("atmosphere_sun_light", True)
actors.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0))
sky = actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 900))
sky.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
sky.light_component.set_editor_property("real_time_capture", True)
fog = actors.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0, 0, 0))
fog.component.set_editor_property("fog_density", 0.06)

ok = levels.save_current_level()
unreal.log(f"MENU saved={ok} actors={len(actors.get_all_level_actors())}")
