extends Node3D
## Match-only skin. Region pivots and live damage volumes share player-local space.

const CLOTH := Color("655d49")
const HIDE := Color("483329")
const IRON := Color("343434")
const LINEN := Color("e2d5ad")
const BRASS := Color("c18d4e")
const REGIONS := [&"Head", &"Chest", &"Groin", &"ArmL", &"ArmR", &"LegL", &"LegR"]
var _rest: Dictionary[Area3D, Transform3D] = {}
var _parts: Dictionary[StringName, Node3D] = {}
var _kits: Array[Node3D] = []
var _dye := StandardMaterial3D.new()
var _role := "Rifleman"
var _phase := 0.0
var _fall := 0.0

func _ready() -> void:
	for child in get_parent().get_children():
		if child is Area3D:
			_rest[child as Area3D] = child.transform
			if child.name in REGIONS:
				_parts[child.name] = _pivot(self, child.name)
	_build()
	_show_kit()
	pose(0, false, false, 0.0)

func configure(team: int, role: String, local: bool) -> void:
	visible = not local
	_dye.albedo_color = Color("168d89") if team == 0 else Color("d96325")
	_role = role
	_show_kit()

func _show_kit() -> void:
	for kit in _kits: kit.visible = kit.name == _role

func _pivot(parent: Node, label: StringName) -> Node3D:
	var pivot := Node3D.new()
	pivot.name = label
	parent.add_child(pivot)
	return pivot

func _piece(parent: Node, at: Vector3, size: Vector3, color: Color, taper := 0.0) -> MeshInstance3D:
	var part := MeshInstance3D.new()
	if taper > 0:
		var shell := CylinderMesh.new()
		shell.radial_segments = 8
		shell.rings = 0
		shell.top_radius = taper * .5
		shell.bottom_radius = .5
		shell.height = 1
		part.mesh = shell
	else:
		part.mesh = BoxMesh.new()
	part.scale = size
	part.position = at
	if color == Color.TRANSPARENT:
		part.material_override = _dye
	else:
		var mat := StandardMaterial3D.new()
		mat.albedo_color = color
		part.material_override = mat
	parent.add_child(part)
	return part

func _build() -> void:
	var head := _parts[&"Head"]
	var chest := _parts[&"Chest"]
	_piece(head, Vector3.ZERO, Vector3(.3,.32,.31), HIDE, .92)
	_piece(head, Vector3(0,.13,0), Vector3(.38,.12,.39), CLOTH, .63)
	_piece(head, Vector3(0,.075,0), Vector3(.39,.03,.41), Color.TRANSPARENT, 1)
	_piece(head, Vector3(0,.026,-.137), Vector3(.27,.075,.05), IRON)
	_piece(chest, Vector3.ZERO, Vector3(.63,.67,.35), CLOTH, 1.06)
	_piece(chest, Vector3(0,.265,0), Vector3(.65,.12,.38), Color.TRANSPARENT, .69).name = "Scarf"
	_piece(chest, Vector3(0,0,-.178), Vector3(.62,.075,.045), HIDE).rotation.z = .47
	_piece(_parts[&"Groin"], Vector3.ZERO, Vector3(.52,.22,.32), HIDE, 1)
	for side in ["L", "R"]:
		var arm := _parts["Arm" + side]
		var leg := _parts["Leg" + side]
		_piece(arm, Vector3.ZERO, Vector3(.16,.59,.17), CLOTH, 1.13)
		_piece(arm, Vector3(0,.155,0), Vector3(.205,.17,.21), Color.TRANSPARENT, 1)
		_piece(arm, Vector3(0,-.246,0), Vector3(.17,.15,.185), HIDE, .95)
		_piece(leg, Vector3.ZERO, Vector3(.213,.71,.22), CLOTH, 1.14)
		_piece(leg, Vector3(0,-.32,-.03), Vector3(.21,.24,.27), HIDE, .86)
		_piece(leg, Vector3(0,-.04,-.1), Vector3(.16,.15,.04), IRON)
	for label in ["Rifleman", "Corpsman", "Doctor", "Support"]:
		_kits.append(_pivot(chest, label))
	# Cartridge row, field satchel, pale apron and framed supply pack.
	for i in 4:
		_piece(_kits[0], Vector3(-.18+i*.12,-.19,-.175), Vector3(.105,.17,.09), HIDE)
		_piece(_kits[0], Vector3(-.18+i*.12,-.16,-.226), Vector3(.034,.034,.015), BRASS)
	_piece(_kits[1], Vector3(-.22,-.23,-.19), Vector3(.32,.31,.13), LINEN).rotation.z = -.14
	_piece(_kits[1], Vector3(0,.12,.22), Vector3(.53,.15,.16), LINEN)
	_piece(_kits[2], Vector3(0,-.135,-.19), Vector3(.42,.66,.03), LINEN)
	_piece(_kits[2], Vector3(0,.11,.17), Vector3(.49,.32,.06), LINEN)
	for axis in [Vector3(.15,.05,.02), Vector3(.05,.15,.02)]:
		_piece(_kits[1], Vector3(-.22,-.23,-.26), axis, Color.TRANSPARENT)
		_piece(_kits[2], Vector3(0,.07,-.21), axis, Color.TRANSPARENT)
	_piece(_kits[3], Vector3(0,0,.25), Vector3(.61,.73,.24), HIDE)
	_piece(_kits[3], Vector3(0,.3,.25), Vector3(.75,.18,.25), CLOTH, 1)
	for i in 7:
		_piece(_kits[3], Vector3(-.24+i*.08,-.13+i*.04,-.212), Vector3(.055,.14,.045), BRASS)

func pose(stance: int, moving: bool, down: bool, delta: float) -> void:
	_fall = move_toward(_fall, 1.0 if down else 0.0, delta * 3.2)
	if moving: _phase = fmod(_phase + delta * 10.0, TAU)
	var stride := sin(_phase) * (1.0 - _fall) if moving and not down else 0.0
	var crouch := (1.0 - _fall) if stance == 1 else 0.0
	var prone := (1.0 - _fall) if stance == 2 else 0.0
	var pitch := -.43 * crouch - 1.35 * prone - PI * .5 * _fall
	var tilt := Basis(Vector3.RIGHT, pitch)
	var hip := Vector3(0,.79,0)
	var pivot := Vector3(0,.79 - .39*crouch - .49*prone - .58*_fall, .12*crouch)
	var torso := Transform3D(tilt, pivot - tilt * hip)
	for area in _rest:
		var joint := torso
		var key := area.name
		if key in [&"LegL", &"LegR", &"ArmL", &"ArmR"]:
			var side := -1.0 if key in [&"LegL", &"ArmL"] else 1.0
			var leg := key in [&"LegL", &"LegR"]
			var anchor := Vector3(_rest[area].origin.x, .79 if leg else 1.56, 0)
			var swing := stride * side * (.46 if leg else -.36) * (1.0 - prone*.9)
			if leg:
				# Lift only the trailing heel when kneeling; the planted leg is already bent.
				swing = lerpf(swing, -.61 - maxf(0, side*stride)*.22, crouch) - .19*prone
			var spread := side * (_fall*.32 + prone*.13 + absf(stride)*prone*.21)
			var bend := Basis(Vector3.FORWARD, -spread) * Basis(Vector3.RIGHT, swing)
			joint = torso * Transform3D(bend, anchor - bend * anchor)
		area.transform = joint * _rest[area]
		if _parts.has(key): _parts[key].transform = area.transform
