extends Node2D
## Original flat-shaded training prop. Coordinates relative to a centered 1280x720 canvas.
var variant_index := 0
var focus := 0.0
var impairment := 0.0
var flash := 0.0
var kick := 0.0
var stride := 0.0
var sway := 0.0
var confirm := 0.0

func update_pose(delta: float, speed: float) -> void:
	var size := get_viewport_rect().size
	scale = Vector2.ONE * size.y / 720.0
	stride += speed * delta * 2.3
	sway = move_toward(sway, minf(speed / 5.0, 1.0), delta * 6.0)
	var target := 1.0 if Input.is_action_pressed("fine_angle") else 0.0
	focus = move_toward(focus,target,delta*6.0/(1.0+impairment*2.0))
	kick = move_toward(kick, 0.0, delta * 4.3 / (1.0+impairment))
	flash = maxf(0,flash-delta)
	confirm = maxf(0.0, confirm - delta)
	queue_redraw()

func _draw() -> void:
	draw_circle(Vector2.ZERO, 2.5, Color(0,0,0,.65))
	draw_circle(Vector2.ZERO, 1.5, Color.WHITE)
	if confirm > 0:
		for x in [-1,1]:
			for y in [-1,1]: draw_line(Vector2(x,y)*6, Vector2(x,y)*12, Color("ffbb51"), 2.5)
	var punch := kick * kick
	var aim := 1.0 - focus
	var offset := Vector2(-123*focus + sin(stride)*5*sway*aim, absf(cos(stride))*6*sway - punch*26 - focus*58)
	draw_set_transform(offset,-punch*.045)
	match variant_index:
		0: block(Vector2(82,91), Vector2(142,260), Vector2(225,213),.57)
		1: block(Vector2(69,123), Vector2(195,230), Vector2(189,198),.48)
		2:
			block(Vector2(90,80), Vector2(75,225), Vector2(191,212),.62)
			block(Vector2(95,125), Vector2(210,213), Vector2(164,216),.40)
		3: block(Vector2(60,78), Vector2(310,300), Vector2(205,205), .52)
	block(Vector2(148,206), Vector2(230,243), Vector2(210,178), .36)

func block(start: Vector2, size: Vector2, depth: Vector2, shade: float) -> void:
	var a := start + Vector2(size.x*.44,-6)
	var b := start + depth
	var c := b + Vector2(size.x,-16)
	var bottom := Vector2(18,size.y)
	draw_colored_polygon([start,a,c,b],Color(shade,shade,shade))
	draw_colored_polygon([start,b,b+bottom,start+bottom*.34],Color(shade*.57,shade*.57,shade*.57))
	draw_colored_polygon([b,c,c+bottom,b+bottom],Color(shade*.75,shade*.75,shade*.75))
