extends "res://scripts/training_view.gd"
## The weapon owns the projected origin. Only the painted prop sways around it.

const STEEL := Color("626664")
const SOOT := Color("292927")
const WOOD := Color("965d39")
const WRAP := Color("b6a177")
const COPPER := Color("c68648")

func _draw() -> void:
	var punch := kick * kick
	var loose := 1.0 - focus
	var offset := Vector2(123 * loose + sin(stride)*5*sway*loose,
		79 - focus*58 + absf(cos(stride))*6*sway - punch*26)
	draw_set_transform(offset, -punch*.045)
	if flash>0:
		var strength:=flash/.055
		draw_circle(Vector2(0,-18),37*strength,Color(1,.52,.12,.38))
		draw_colored_polygon([Vector2(-11,0),Vector2(-36,-24)*strength,Vector2(-7,-15),Vector2(0,-63)*strength,Vector2(9,-14),Vector2(30,-23)*strength],Color(1,.91,.6,.9))
	if kick>.12:
		var t:=1.0-clampf(kick/1.4,0,1)
		draw_rect(Rect2(88+t*165,68-80*sin(t*PI),11,5),COPPER)
	# Patched canvas sleeve and leather glove.
	_slab(151, 411, 63, 136, 115, Color("635842"), 70)
	_slab(123, 205, 52, 85, 85, Color("5e402d"), 46)
	_slab(188, 211, 88, 92, 93, WRAP, 58)
	match variant_index:
		0: # Short slide with scored thumb ridges and a wrapped grip.
			_slab(68, 154, 32, 57, 138, WOOD, 35)
			_slab(0, 146, 23, 46, 55, STEEL)
			for i in 5: _slab(99+i*8, 102+i*8, 43, 44, 47, SOOT)
			_slab(145, 159, 47, 49, 55, STEEL)
		2: # Perforated cooling jacket, wire stock and brass end cap.
			_slab(0, 115, 16, 41, 44, STEEL)
			for i in 6:
				var y := 19 + i*15
				draw_circle(_axis(y) + Vector2(-6,0), 4+i*.55, SOOT)
			_slab(100, 213, 49, 75, 97, STEEL)
			_slab(202, 221, 78, 81, 100, COPPER)
			for x in [-47,47]:
				draw_line(_axis(215)+Vector2(x,58), _axis(387)+Vector2(x*1.6,58), SOOT, 16)
		1: # Long timber stock, cloth binding and offset bolt handle.
			_slab(0, 139, 10, 26, 29, SOOT)
			_slab(54, 355, 25, 101, 124, WOOD, 17)
			for i in 5: _slab(71+i*8, 79+i*8, 33+i*2, 35+i*2, 57, WRAP.darkened(.05*(i%3)), 11)
			_slab(118, 258, 28, 52, 51, STEEL)
			draw_line(_axis(200), _axis(200)+Vector2(91,12), SOOT, 14)
			draw_circle(_axis(200)+Vector2(91,12), 19, WOOD)
			draw_circle(_axis(200)+Vector2(86,6), 8, COPPER)
		3: # Belt-fed box with a hinged lid and exposed cartridge links.
			_slab(0, 117, 16, 44, 51, SOOT)
			for i in 4: _slab(18+i*17, 25+i*17, 25+i*4, 27+i*4, 42, STEEL)
			for i in 9:
				var p := _axis(141) + Vector2(-67-i*20, i*i*1.55)
				draw_line(p, p+Vector2(37,59), COPPER, 17)
				draw_line(p+Vector2(12,21), p+Vector2(26,42), SOOT, 20)
			_slab(87, 290, 65, 129, 150, Color("646448"))
			_slab(87, 256, 67, 123, 34, STEEL, -6)
			_slab(219, 246, 59, 66, 20, SOOT, -11)
	# Chipped front post, kept below the aim point at full focus.
	draw_rect(Rect2(-4,-14,8,17), SOOT)
	draw_rect(Rect2(-3,-14,6,5), WRAP)
	draw_set_transform(Vector2.ZERO)
	draw_circle(Vector2.ZERO, 2.5, Color(0,0,0,.65))
	draw_circle(Vector2.ZERO, 1.5, Color.WHITE)
	if confirm > 0:
		for x in [-1,1]:
			for y in [-1,1]: draw_line(Vector2(x,y)*6, Vector2(x,y)*12, Color("ffbb51"), 2.5)

func _axis(depth: float) -> Vector2:
	return Vector2(depth * .83 * (1.0 - focus), depth)

func _slab(start: float, end: float, tip: float, base: float, height: float, paint: Color, drop := 0.0) -> void:
	var a := _axis(start) + Vector2(0, drop)
	var b := _axis(end) + Vector2(0, drop)
	var left := Vector2(-1, .09)
	var lip := Vector2(4, height)
	var p := a + left * tip
	var q := b + left * base
	var r := b - left * base
	draw_colored_polygon([p,q,q+lip,p+lip*.55], paint.darkened(.47))
	draw_colored_polygon([q,r,r+lip,q+lip], paint.darkened(.3))
	draw_colored_polygon([p,a-left*tip,r,q], paint)
	draw_line(p,q,paint.lightened(.24),2)
