extends Node2D
## Draw actual sandbox collision boxes, including during collapse.
const COLORS := ["ff5858", "ffa940", "47e4ef", "89baff", "e992ff", "ffe764", "7fff94", "7fff94"]
var shapes: Array[CollisionShape3D] = []

func bind(dummy: Node) -> void:
	for area in dummy.get_children():
		if area is Area3D and area.get_meta("organ", String(area.name).to_snake_case()) in dummy.ph.ORGANS:
			shapes.append(area.get_child(0))

func _process(_delta: float) -> void:
	if visible: queue_redraw()

func _draw() -> void:
	var camera := get_viewport().get_camera_3d()
	if not camera: return
	for i in shapes.size():
		var node := shapes[i]
		var color := Color(COLORS[i])
		var pos := Vector2(get_viewport_rect().size.x - 125, 28 + 23*i)
		draw_rect(Rect2(pos - Vector2(6,16),Vector2(120,22)),Color(0,0,0,.75))
		draw_string(ThemeDB.fallback_font,pos,node.get_parent().name,HORIZONTAL_ALIGNMENT_LEFT,-1,16,color)
		var size: Vector3 = node.shape.size
		var box := AABB(-size*.5, size)
		for corner in 8:
			var a := node.to_global(box.get_endpoint(corner))
			for bit in [1,2,4]:
				if corner & bit: continue
				var b := node.to_global(box.get_endpoint(corner | bit))
				if camera.is_position_behind(a) or camera.is_position_behind(b): continue
				draw_line(camera.unproject_position(a), camera.unproject_position(b),color,1.6,true)
