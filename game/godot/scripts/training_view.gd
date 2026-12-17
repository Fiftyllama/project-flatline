extends Node2D
## Original flat-shaded training prop. Coordinates relative to a centered 1280x720 canvas.
var kick := 0.0
var stride := 0.0
var sway := 0.0
var confirm := 0.0

func update_pose(delta: float, speed: float) -> void:
	var size := get_viewport_rect().size
	scale = Vector2.ONE * size.y / 720.0
	stride += speed * delta * 2.3
	sway = move_toward(sway, minf(speed / 5.0, 1.0), delta * 6.0)
	position = size * 0.5
	kick = move_toward(kick, 0.0, delta * 4.3)
	confirm = maxf(0.0, confirm - delta)
	queue_redraw()

func face(hex: String, vertices: PackedVector2Array) -> void:
	draw_colored_polygon(vertices, Color(hex))

func _draw() -> void:
	if confirm > 0:
		for x in [-1,1]:
			for y in [-1,1]: draw_line(Vector2(x,y)*6, Vector2(x,y)*12, Color("ffbb51"), 2.5)
	var punch := kick * kick
	draw_set_transform(Vector2(sin(stride)*6*sway + punch*11, absf(cos(stride))*7*sway - punch*31), -punch*.067)
	# Dusty canvas sleeve, leather mitt, and a battered painted block prop.
	_slab("302b24", [-135,390, 59,224, 141,248, 83,392])
	_slab("716b4a", [-125,390, 55,227, 98,263, -10,390])
	_slab("998962", [-125,390, 55,227, 65,237, -95,390])
	_slab("4c4936", [-47,317, 44,279, 75,300, 19,294])
	_slab("30251f", [29,245, 74,173, 124,148, 186,213, 113,306])
	_slab("775039", [29,245, 72,182, 123,155, 144,212, 86,276])
	_slab("b79c66", [9,262, 30,243, 103,287, 96,310])
	_slab("242323", [36,74, 87,69, 150,120, 200,113, 399,233, 517,395, 181,395, 45,140])
	_slab("635f55", [39,77, 85,72, 153,125, 99,138])
	_slab("a46539", [46,99, 93,89, 169,146, 101,165])
	_slab("623926", [46,99, 101,165, 116,238, 51,140])
	for i in 3:
		var x := i*10
		_slab("bca77c" if i!=1 else "94835f", [63+x,119+x, 117+x,106+x, 127+x,115+x, 72+x,130+x])
		_slab("796a4c", [63+x,119+x, 72+x,130+x, 78+x,185+x, 69+x,171+x])
	_slab("383633", [98,146, 209,123, 411,240, 498,403, 197,403, 108,248])
	_slab("83796b", [98,146, 209,123, 411,240, 239,279])
	_slab("524f48", [113,150, 207,132, 383,234, 244,263])
	_slab("252525", [98,146, 239,279, 259,404, 193,404, 108,248])
	_slab("50453b", [110,173, 224,286, 232,367, 120,245])
	_slab("191a19", [137,127, 184,118, 215,145, 164,156])
	_slab("34332e", [164,156, 215,145, 212,177, 171,186])
	_slab("c98943", [232,220, 334,198, 356,211, 248,236])
	_slab("242421", [239,279, 411,240, 513,406, 259,406])
	_slab("854a2b", [260,293, 402,263, 483,393, 287,400])
	_slab("b47544", [260,293, 402,263, 414,282, 267,312])
	for p in [Vector2(138,237),Vector2(209,309),Vector2(294,326),Vector2(395,304)]:
		draw_circle(p,6,Color("26231f"))
		draw_circle(p-Vector2(1,1),4,Color("988976"))
	for i in 4:
		draw_line(Vector2(303+i*11,351),Vector2(298+i*11,333),Color("dbc58d"),3)
	if kick > .82: draw_circle(Vector2(43,79), 28*kick, Color(1,.72,.27,.85))

func _slab(tint: String, coords: Array) -> void:
	var points := PackedVector2Array()
	for i in range(0,coords.size(),2): points.append(Vector2(coords[i],coords[i+1]))
	face(tint,points)
