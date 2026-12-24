extends Node3D
## Saltworks relay. Static scenery only; ownership comes from the match.

const TEAMS := [Color("12bdb1"), Color("ff7026")]
const IRON := Color("394449")
const CLAY := Color("97634c")
const SALT := Color("eedaa9")

var _signals: Array[StandardMaterial3D] = []
var _body := StaticBody3D.new()
var _pieces: Array[Transform3D] = []
var _colors: Array[Color] = []

func _ready() -> void:
	add_child(_body)
	_solid(Vector3(0, -0.5, 0), Vector3(102, 1, 38), Color("c29469"))
	for s in [-1, 1]:
		_solid(Vector3(50.5*s, 1.75, 0), Vector3(1, 3.5, 38), CLAY)
		_solid(Vector3(0, 1.75, 18.5*s), Vector3(100, 3.5, 1), CLAY)
		_base(s, TEAMS[0 if s < 0 else 1])
		_works(s)
	_sky()
	_landscape()
	for i in 5:
		_relay(i)
	_batch()

func _solid(pos: Vector3, size: Vector3, color: Color, rot := Vector3.ZERO) -> void:
	_collide(pos, size, rot)
	_box(pos, size, color, rot)

func _collide(pos: Vector3, size: Vector3, rot: Vector3) -> void:
	var shape := BoxShape3D.new()
	shape.size = size
	var collider := CollisionShape3D.new()
	collider.shape = shape
	collider.transform = Transform3D(Basis.from_euler(rot), pos)
	_body.add_child(collider)

func _box(pos: Vector3, size: Vector3, color: Color, rot := Vector3.ZERO) -> void:
	_pieces.append(Transform3D(Basis.from_euler(rot) * Basis.from_scale(size), pos))
	_colors.append(color.srgb_to_linear())

# One opaque batch, including the distant skyline.
func _batch() -> void:
	var boxes := MultiMesh.new()
	boxes.transform_format = MultiMesh.TRANSFORM_3D
	boxes.use_colors = true
	boxes.mesh = BoxMesh.new()
	boxes.instance_count = _pieces.size()
	for i in _pieces.size():
		boxes.set_instance_transform(i, _pieces[i])
		boxes.set_instance_color(i, _colors[i])
	var surface := StandardMaterial3D.new()
	surface.vertex_color_use_as_albedo = true
	var scenery := MultiMeshInstance3D.new()
	scenery.multimesh = boxes
	scenery.material_override = surface
	add_child(scenery)
	_pieces.clear()
	_colors.clear()

func _sky() -> void:
	var atmosphere := ProceduralSkyMaterial.new()
	atmosphere.sky_top_color = Color("41647a")
	atmosphere.sky_horizon_color = Color("ffdda9")
	atmosphere.sky_curve = 0.28
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	env.sky = Sky.new()
	env.sky.sky_material = atmosphere
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color("abbad0")
	env.ambient_light_energy = 0.78
	env.fog_enabled = true
	env.fog_light_color = Color("eec99e")
	env.fog_density = 0.0035
	var world := WorldEnvironment.new()
	world.environment = env
	add_child(world)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-39, -32, 0)
	sun.light_color = Color("ffe2b9")
	sun.light_energy = 1.65
	sun.shadow_enabled = true
	sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_2_SPLITS
	sun.directional_shadow_max_distance = 55
	add_child(sun)

func _base(s: int, color: Color) -> void:
	var tent := Vector3(40*s, 0, 4.5*s)
	for side in [-1, 1]:
		_solid(tent + Vector3(2*side, 1.22, 0), Vector3(0.16, 2.44, 4), SALT)
		_solid(tent + Vector3(1.1*side, 2.82, 0), Vector3(2.48, 0.16, 4.6), color, Vector3(0, 0, -0.4*side))
		_box(tent + Vector3(2*side, 1.2, -2.05*s), Vector3(0.2, 2.4, 0.16), IRON)
	_solid(tent + Vector3(0, 2.55, -2.12*s), Vector3(3.6, 0.65, 0.12), IRON)
	var sign_text := Label3D.new()
	sign_text.text = "MED   //   0%d" % (1 if s < 0 else 2)
	sign_text.font_size = 86
	sign_text.pixel_size = 0.005
	sign_text.position = tent + Vector3(0, 2.55, -2.2*s)
	sign_text.rotation.y = PI if s > 0 else 0.0
	add_child(sign_text)
	# Striped intake stacks give each home end a visible silhouette.
	for i in 3:
		var foot := Vector3(46*s, 0, (11 + i*2)*-s)
		var h := 9.0 - i*1.5
		_solid(foot + Vector3.UP*h/2, Vector3(2, h, 1.8), IRON)
		_box(foot + Vector3.UP*(h-1.6), Vector3(2.04, 2, 1.84), color)
		_box(foot + Vector3.UP*h, Vector3(2.3, 0.25, 2), SALT)
	_box(Vector3(49.94*s, 2.4, 0), Vector3(0.15, 1.3, 36), color)

func _works(s: int) -> void:
	# Stagger the broken pipeline shields, keeping the two halves rotationally fair.
	for point in [Vector3(-29, 1.1, 4), Vector3(-15, 2.3, 4), Vector3(-6, 1.25, 4),
			Vector3(10, 1.4, 4), Vector3(25, 2.15, 4), Vector3(-31, 2.6, 12),
			Vector3(-21, 1.3, 12), Vector3(-9, 2.2, 12), Vector3(4, 1.2, 12),
			Vector3(16, 2.6, 12), Vector3(29, 1.4, 12)]:
		var foot := Vector3(point.x*s, 0, point.z*s)
		var h: float = point.y
		var width := 1.6 if h > 2 else 0.75
		_solid(foot + Vector3.UP*h/2, Vector3(width, h, 3), IRON if h > 2 else CLAY)
		_box(foot + Vector3.UP*(h-0.22), Vector3(width+0.04, 0.18, 3.04), SALT)
		if h > 2:
			_solid(foot + Vector3(1.65*s, 0.5, s), Vector3(1.7, 1, 1), CLAY)
	for x in range(-48, 49, 6):
		_box(Vector3(x, 1.9, 18*s), Vector3(0.5, 3.8, 0.56), IRON)
		_box(Vector3(x, 0.009, 1.38*s), Vector3(3, 0.01, 0.1), SALT)
		_box(Vector3(x, 0.006, 8*s), Vector3(5.8, 0.01, 2.8), Color("ae805e"))

func _landscape() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 348
	for i in 70:
		var angle := TAU*i/70
		var foot := Vector3(80*cos(angle), 0, 50*sin(angle))
		var height := rng.randf_range(5, 21)
		var rot := Vector3(0, angle, rng.randf_range(-0.2, 0.2))
		_box(foot, Vector3(15, height*2, 13), CLAY.darkened(rng.randf_range(0, 0.45)), rot)
		_box(foot, Vector3(18, height*1.3, 16), CLAY, rot)
	for i in 450:
		var pos := Vector3(rng.randf_range(-49,49), 0, rng.randf_range(-17,17))
		if absf(pos.z) < 1.6 or absf(absf(pos.z)-8) < 1.5:
			continue
		_box(pos, Vector3(rng.randf_range(0.1,0.55), 0.07, 0.17), CLAY, Vector3(0,i,0))

func _relay(i: int) -> void:
	var x := 20*i - 40
	for side in [-1, 1]:
		# Leave an unobstructed approach into both field stations.
		if (i == 0 and side < 0) or (i == 4 and side > 0):
			continue
		_solid(Vector3(x, 2.05, 2.3*side), Vector3(0.32, 4.1, 0.32), IRON)
		_box(Vector3(x, 1.4, 2.3*side), Vector3(0.34, 0.55, 0.34), SALT)
	_solid(Vector3(x, 4.1, 0), Vector3(0.4, 0.28, 5), IRON)
	var signal_color := StandardMaterial3D.new()
	signal_color.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	signal_color.albedo_color = SALT
	_signals.append(signal_color)
	var panel := BoxMesh.new()
	panel.size = Vector3(0.46, 0.9, 2.1)
	var marker := MeshInstance3D.new()
	marker.name = "Relay%d" % i
	_collide(Vector3(x, 3.65, 0), panel.size, Vector3.ZERO)
	marker.mesh = panel
	marker.material_override = signal_color
	marker.position = Vector3(x, 3.65, 0)
	add_child(marker)
	for side in [-1, 1]:
		var number := Label3D.new()
		number.text = "0%d" % (i+1)
		number.font_size = 100
		number.modulate = IRON
		number.outline_size = 0
		number.pixel_size = 0.009
		number.rotation.y = side*PI/2
		number.position = marker.position + Vector3.RIGHT*0.245*side
		add_child(number)
	var ring := TorusMesh.new()
	ring.inner_radius = 3.84
	ring.outer_radius = 4.0
	ring.rings = 48
	ring.ring_segments = 6
	var paint := MeshInstance3D.new()
	paint.mesh = ring
	paint.position = Vector3(x, 0.018, 0)
	paint.scale.y = 0.05
	paint.material_override = signal_color
	paint.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(paint)

func set_owners(owners: Array) -> void:
	for i in _signals.size():
		var team := int(owners[i]) if i < owners.size() else -1
		var tint: Color = TEAMS[team] if team == 0 or team == 1 else SALT
		if _signals[i].albedo_color != tint:
			_signals[i].albedo_color = tint
