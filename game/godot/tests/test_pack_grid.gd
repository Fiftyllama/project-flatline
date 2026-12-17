extends SceneTree

var failures := 0
var pack

func _initialize() -> void:
	call_deferred("run")

func check(label: String, ok: bool) -> void:
	print("PASS " if ok else "FAIL ", label)
	if not ok:
		failures += 1

func keypress(code: Key) -> void:
	var event := InputEventKey.new()
	event.keycode = code
	event.pressed = true
	root.push_input(event, true)

func pad(button: JoyButton) -> void:
	var event := InputEventJoypadButton.new()
	event.button_index = button
	event.pressed = true
	root.push_input(event, true)

func click(point: Vector2, button := MOUSE_BUTTON_LEFT) -> void:
	var event := InputEventMouseButton.new()
	event.position = point
	event.button_index = button
	event.pressed = true
	root.push_input(event, true)

func run() -> void:
	pack = load("res://scripts/pack_grid.gd").new()
	root.add_child(pack)
	check("scanner stowed", not pack.has_scanner() and pack.count_item("scanner") == 1)
	keypress(KEY_E)
	check("hidden ignores input", not pack.visible and not pack.has_scanner())
	pack.set_open(true)
	await process_frame
	keypress(KEY_E)
	check("keyboard equips", pack.visible and pack.has_scanner())
	pad(JOY_BUTTON_Y)
	check("pad stows", not pack.has_scanner())
	keypress(KEY_ENTER)
	keypress(KEY_R)
	keypress(KEY_ENTER)
	check("blocked preview stays held", pack.item_at(Vector2i(1, 0)) == "scanner")
	pad(JOY_BUTTON_DPAD_DOWN)
	pad(JOY_BUTTON_DPAD_DOWN)
	pad(JOY_BUTTON_A)
	check("pad places rotated scanner", pack.item_at(Vector2i(0, 3)) == "scanner")
	var origin := root.get_visible_rect().size * 0.5 - Vector2(480, 295)
	click(origin + Vector2(64, 316))
	click(origin + Vector2(64, 316), MOUSE_BUTTON_RIGHT)
	click(origin + Vector2(64, 124))
	check("mouse restores scanner", pack.item_at(Vector2i(1, 0)) == "scanner")
	click(origin + Vector2(780, 122))
	pack.set_open(false)
	check("mouse equip persists", not pack.visible and pack.has_scanner())
	for key in ["scanner", "reserve", "missing"]:
		check(key + " not consumable", not pack.consume(key))
	for key in ["dressing", "packing", "tourniquet"]:
		var stock: int = pack.count_item(key)
		check(key + " stocked", stock > 0)
		for i in stock:
			var used: bool = pack.consume(key)
			check(key + " decrements", used and pack.count_item(key) == stock - i - 1)
		check(key + " exhausted", not pack.consume(key))
	check("empty stack frees cells", pack.item_at(Vector2i(2, 0)) == "")
	check("reserve spans two cells", pack.item_at(Vector2i(5, 1)) == "reserve")
	check("reject bottom", not pack.move_item("reserve", Vector2i(2, 3), false))
	check("reject negative", not pack.move_item("reserve", Vector2i(-1, 0), true))
	check("reject overlap", not pack.move_item("reserve", Vector2i(1, 0), true))
	check("no mutation on failure", pack.item_at(Vector2i(5, 1)) == "reserve")
	check("move rotated", pack.move_item("reserve", Vector2i(4, 3), true))
	check("new footprint", pack.item_at(Vector2i(5, 3)) == "reserve" and pack.item_at(Vector2i(5, 1)) == "")
	print("pack failures: ", failures)
	quit(int(failures > 0))