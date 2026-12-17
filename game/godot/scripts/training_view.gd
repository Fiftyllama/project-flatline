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
	kick = move_toward(kick, 0.0, delta * 7.5)
	confirm = maxf(0.0, confirm - delta)
	queue_redraw()

func face(hex: String, vertices: PackedVector2Array) -> void:
	draw_colored_polygon(vertices, Color(hex))

func _draw() -> void:
	if confirm > 0:
		for x in [-1,1]:
			for y in [-1,1]: draw_line(Vector2(x,y)*6, Vector2(x,y)*12, Color("ffbb51"), 2.5)
	draw_set_transform(Vector2(sin(stride)*6*sway, absf(cos(stride))*7*sway - kick*18), -kick*.035)
	# Glove and sleeve
	face("344251", [Vector2(-90,390),Vector2(98,204),Vector2(164,236),Vector2(75,410)])
	face("1a2430", [Vector2(50,249),Vector2(97,181),Vector2(168,191),Vector2(185,270),Vector2(108,302)])
	face("fd9032", [Vector2(24,277),Vector2(38,262),Vector2(112,303),Vector2(102,321)])
	# Two-tone block silhouette with orange safety paint
	face("162332", [Vector2(56,83),Vector2(109,78),Vector2(355,246),Vector2(435,415),Vector2(200,420),Vector2(59,164)])
	face("8094a3", [Vector2(56,83),Vector2(109,78),Vector2(323,218),Vector2(181,232)])
	face("3f5266", [Vector2(56,83),Vector2(181,232),Vector2(212,367),Vector2(59,164)])
	face("fc9137", [Vector2(82,114),Vector2(151,106),Vector2(171,119),Vector2(96,131)])
	face("c35b26", [Vector2(82,114),Vector2(96,131),Vector2(104,241),Vector2(86,211)])
	face("263646", [Vector2(133,154),Vector2(202,148),Vector2(296,212),Vector2(195,221)])
	face("14212c", [Vector2(143,119),Vector2(203,115),Vector2(220,161),Vector2(153,167)])
	face("65ded2", [Vector2(155,132),Vector2(195,129),Vector2(199,141),Vector2(158,144)])
	face("273948", [Vector2(181,232),Vector2(323,218),Vector2(425,390),Vector2(224,390)])
	for i in 3: draw_line(Vector2(218,258+i*12),Vector2(270,253+i*12),Color("81dad1"),5)
	if kick > .65: draw_circle(Vector2(60,80), 21*kick, Color(1,.8,.4,.8))
