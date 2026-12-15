extends SceneTree
## Inspect the KayKit Knight: animations, size. Run:
##   godot --headless --path game/godot -s res://tests/inspect_knight.gd

var _m: Node = null
var _frames := 0

func _initialize() -> void:
	var scene := load("res://assets/characters/kaykit/Knight.fbx")
	if scene == null:
		print("KNIGHT: FAILED TO LOAD")
		quit(1)
		return
	_m = scene.instantiate()
	root.add_child(_m)

func _process(_delta: float) -> bool:
	_frames += 1
	if _frames < 5:
		return false  # keep running a few frames so nodes settle in tree
	var aabb: AABB = AABB()
	var first := true
	for node in _find(_m, "MeshInstance3D"):
		var box: AABB = node.global_transform * node.get_aabb()
		if first:
			aabb = box
			first = false
		else:
			aabb = aabb.merge(box)
	print("KNIGHT AABB size: ", aabb.size)
	var aps := _find(_m, "AnimationPlayer")
	if aps.size() > 0:
		var anims: Array = aps[0].get_animation_list()
		print("ANIM COUNT: ", anims.size())
		print("ANIMS: ", ", ".join(anims))
	else:
		print("ANIMS: none")
	quit(0)
	return true

func _find(node, type: String, out: Array = []) -> Array:
	if node.is_class(type):
		out.append(node)
	for c in node.get_children():
		_find(c, type, out)
	return out
