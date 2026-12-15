extends SceneTree
## Debug probe: run _setup_visuals step by step to find the failure point.

func _initialize() -> void:
	var scene := load("res://scenes/mannequin.tscn")
	var m = scene.instantiate()
	root.add_child(m)
	print("STEP1 state after add: anim=", m.anim, " pool=", m.blood_pool)
	var model = m.get_node_or_null("Model")
	print("STEP2 model=", model)
	if model:
		var size = m._model_height(model)
		print("STEP3 model height=", size)
		var ap = m._find_anim(model)
		print("STEP4 anim found=", ap)
		if ap:
			ap.play("Lie_Down")
			print("STEP5 played, current=", ap.current_animation)
	print("casualty.anim after manual run: ", m.anim)
	quit(0)
