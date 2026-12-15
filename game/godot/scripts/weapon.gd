extends Node3D
## Weapon — Phase 1 hitscan stub. One gun, raycast from camera, region-aware hits.
## Fire: LMB (while mouse captured). R: spawn/reposition a fresh mannequin for testing.

const HIT_DAMAGE := 30.0

@onready var cam: Camera3D = get_parent().get_node("Camera")
var _space: PhysicsDirectSpaceState3D

func _ready() -> void:
	_space = get_world_3d().direct_space_state

func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseButton and event.pressed \
			and event.button_index == MOUSE_BUTTON_LEFT \
			and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		_fire()

func _fire() -> void:
	var from := cam.global_position
	var to := from - cam.global_transform.basis.z * 100.0
	var query := PhysicsRayQueryParameters3D.create(from, to)
	query.collide_with_areas = true
	query.collide_with_bodies = true
	var hit := _space.intersect_ray(query)
	if hit.is_empty():
		print("Weapon: miss")
		return
	var collider: Object = hit["collider"]
	if collider is Area3D and collider.get_parent() is StaticBody3D \
			and collider.get_parent().has_method("take_hit"):
		var region := str(collider.name).to_lower()
		if region.begins_with("arml"): region = "arm_l"
		elif region.begins_with("armr"): region = "arm_r"
		elif region.begins_with("legl"): region = "leg_l"
		elif region.begins_with("legr"): region = "leg_r"
		collider.get_parent().take_hit(region, HIT_DAMAGE)
	else:
		print("Weapon: hit environment at ", hit["position"])
