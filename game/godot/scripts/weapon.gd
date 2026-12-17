extends Node3D
## Weapon — Phase 1 hitscan stub with LAYERED detection (medical-system-v1.md §2):
## the ray passes through the outer body region and registers internal organ hits.
## Penetrating bullets reach organ hitboxes; brute weapons would stop at the shell.
## Fire: LMB (while mouse captured). Held keys: [B] bandage-test, [V] defib-test (PoC tools).

const HIT_DAMAGE := 30.0
const PENETRATION_STEPS := 4

@onready var cam: Camera3D = get_parent().get_node("Camera")
var _space: PhysicsDirectSpaceState3D

func _ready() -> void:
	_space = get_world_3d().direct_space_state

func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseButton and event.pressed \
			and event.button_index == MOUSE_BUTTON_LEFT \
			and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		_fire()
	elif event is InputEventKey and event.pressed:
		var casualty = _aimed_casualty()
		if event.keycode == KEY_B and casualty:
			casualty.ph.bleed_rate_ml_min = maxf(casualty.ph.bleed_rate_ml_min - 60.0, 0.0)
			print("PoC bandage: reduced bleed rate to ", casualty.ph.bleed_rate_ml_min, " ml/min")
		elif event.keycode == KEY_V and casualty:
			casualty.revive()

func _aimed_casualty():
	var hits := _ray_hits()
	for h in hits:
		if h["organ"] != "":
			return h["casualty"]
		if h["region"] != "":
			return h["casualty"]
	return null

## Layered raycast: returns outer region + any organ volumes pierced along the ray.
func _ray_hits() -> Array:
	var results := []
	var from := cam.global_position
	var dir := -cam.global_transform.basis.z
	for i in range(PENETRATION_STEPS):
		var to := from + dir * 100.0
		var query := PhysicsRayQueryParameters3D.create(from, to)
		query.collide_with_areas = true
		query.collide_with_bodies = true
		query.exclude = _excluded()
		var hit := _space.intersect_ray(query)
		if hit.is_empty():
			break
		var collider: Object = hit["collider"]
		var entry := {"pos": hit["position"], "region": "", "organ": "", "casualty": null}
		if collider is Area3D:
			var body = collider.get_parent()
			if body != null and body.has_method("take_hit"):
				entry["casualty"] = body
				var n := str(collider.name).to_lower()
				if _is_organ(n):
					entry["organ"] = n
				else:
					entry["region"] = _norm_region(n)
					entry["casualty"] = body
		results.append(entry)
		# advance origin just past this hit and continue the ray (layered penetration)
		from = hit["position"] + dir * 0.01
		if entry["region"] == "" and entry["organ"] == "":
			break  # environment — no penetration
	return results

func _excluded() -> Array[RID]:
	var arr: Array[RID] = []
	var player := get_parent()
	if player is CollisionObject3D:
		arr.append(player.get_rid())
	for child in player.get_children():
		if child is Area3D: arr.append(child.get_rid())
	return arr

const ORGAN_NAMES := ["brain", "heart", "lung_l", "lung_r", "liver", "eyes", "ears"]

func _is_organ(n: String) -> bool:
	return ORGAN_NAMES.has(n)

func _norm_region(n: String) -> String:
	if n.begins_with("arml"): return "arm_l"
	if n.begins_with("armr"): return "arm_r"
	if n.begins_with("legl"): return "leg_l"
	if n.begins_with("legr"): return "leg_r"
	return n

func _fire() -> void:
	var hits := _ray_hits()
	if hits.is_empty():
		print("Weapon: miss")
		return
	var region := ""
	var organ := ""
	var casualty = null
	for h in hits:
		if h["casualty"] == null:
			continue
		casualty = h["casualty"]
		if region == "" and h["region"] != "":
			region = h["region"]
		if organ == "" and h["organ"] != "":
			organ = h["organ"]
	if casualty and region != "":
		# outer region damage + organ damage if the bullet reached an organ volume
		casualty.take_hit(region, HIT_DAMAGE, "brute", organ)
	else:
		print("Weapon: hit environment")