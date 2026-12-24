extends CanvasLayer

const SUPPLIES := ["dressing", "packing", "tourniquet"]
const PANEL := Vector2(960, 590)
const START := Vector2(32, 92)
const CELL := 96
const EQUIP := Rect2(636, 92, 292, 60)
const ACCENT := Color("91ebce")
const ACTIONS := {
	KEY_LEFT: JOY_BUTTON_DPAD_LEFT, KEY_RIGHT: JOY_BUTTON_DPAD_RIGHT,
	KEY_UP: JOY_BUTTON_DPAD_UP, KEY_DOWN: JOY_BUTTON_DPAD_DOWN,
	KEY_ENTER: JOY_BUTTON_A, KEY_R: JOY_BUTTON_X,
	KEY_E: JOY_BUTTON_Y, KEY_BACKSPACE: JOY_BUTTON_B,
}
var _view := Node2D.new()
var _cursor := Vector2i.ZERO
var _held := ""
var _turned := false
var _stock := {"scanner": 1, "reserve": 1, "dressing": 4, "packing": 3, "tourniquet": 2}
const GRID := Rect2i(0, 0, 6, 4)
var _cells: Dictionary[String, Rect2i] = {
	"scanner": Rect2i(0, 0, 2, 1),
	"dressing": Rect2i(2, 0, 1, 1),
	"packing": Rect2i(3, 0, 2, 1),
	"tourniquet": Rect2i(0, 1, 2, 1),
	"reserve": Rect2i(5, 0, 1, 2),
}
var _equipped := false

func has_scanner() -> bool:
	return _equipped

func count_item(key: String) -> int:
	return _stock.get(key, 0)

func consume(key: String) -> bool:
	if key not in SUPPLIES or count_item(key) == 0:
		return false
	_stock[key] -= 1
	if _stock[key] == 0:
		_cells.erase(key)
		if _held == key:
			_cancel()
	_view.queue_redraw()
	return true

func item_at(cell: Vector2i) -> String:
	for key in _cells:
		if _cells[key].has_point(cell):
			return key
	return ""

func _candidate(key: String, cell: Vector2i, rotate: bool) -> Rect2i:
	var size := _cells[key].size
	return Rect2i(cell, Vector2i(size.y, size.x) if rotate else size)

func _fits(key: String, area: Rect2i) -> bool:
	if not GRID.encloses(area):
		return false
	for other in _cells:
		if other != key and _cells[other].intersects(area):
			return false
	return true

func move_item(key: String, cell: Vector2i, rotate: bool) -> bool:
	if not _cells.has(key):
		return false
	var area := _candidate(key, cell, rotate)
	if not _fits(key, area):
		return false
	_cells[key] = area
	_view.queue_redraw()
	return true

func _ready() -> void:
	layer = 100
	add_child(_view)
	_view.draw.connect(_paint)
	get_viewport().size_changed.connect(_center)
	_center()
	set_open(false)

func _center() -> void:
	_view.position = ((get_viewport().get_visible_rect().size - PANEL) / 2).floor()
	_view.queue_redraw()

func set_open(value: bool) -> void:
	visible = value
	if not value:
		_cancel()
	_view.queue_redraw()

func _cancel() -> void:
	_held = ""
	_turned = false

func _pick_or_place() -> void:
	if _held == "":
		_held = item_at(_cursor)
		if _held != "":
			_cursor = _cells[_held].position
	elif move_item(_held, _cursor, _turned):
		_cancel()

func _input(event: InputEvent) -> void:
	if not visible:
		return
	var action := 0
	if event is InputEventMouse:
		var point: Vector2 = event.position - _view.position
		var cell := Vector2i(((point - START) / CELL).floor())
		if GRID.has_point(cell):
			_cursor = cell
		if event is InputEventMouseButton and event.pressed:
			if event.button_index == MOUSE_BUTTON_LEFT:
				if EQUIP.has_point(point):
					action = KEY_E
				elif GRID.has_point(cell):
					action = KEY_ENTER
				else:
					action = KEY_BACKSPACE
			elif event.button_index == MOUSE_BUTTON_RIGHT:
				action = KEY_R
	elif event is InputEventKey and event.pressed and not event.echo:
		action = event.keycode
	elif event is InputEventJoypadButton and event.pressed:
		action = ACTIONS.find_key(event.button_index) if ACTIONS.values().has(event.button_index) else 0
	match action:
		KEY_LEFT: _cursor.x = maxi(0, _cursor.x - 1)
		KEY_RIGHT: _cursor.x = mini(GRID.size.x - 1, _cursor.x + 1)
		KEY_UP: _cursor.y = maxi(0, _cursor.y - 1)
		KEY_DOWN: _cursor.y = mini(GRID.size.y - 1, _cursor.y + 1)
		KEY_ENTER: _pick_or_place()
		KEY_BACKSPACE: _cancel()
		KEY_E:
			if count_item("scanner")>0: _equipped = not _equipped
		KEY_R:
			if _held != "":
				_turned = not _turned
		_:
			if not event is InputEventMouse:
				return
	_view.queue_redraw()
	get_viewport().set_input_as_handled()

func _box(area: Rect2i) -> Rect2:
	return Rect2(START + Vector2(area.position * CELL), Vector2(area.size * CELL))

func _text(at: Vector2, text: String, size := 18, color := Color.WHITE) -> void:
	_view.draw_string(ThemeDB.fallback_font, at, text, HORIZONTAL_ALIGNMENT_LEFT, -1, size, color)

func _paint() -> void:
	_view.draw_rect(Rect2(-_view.position, get_viewport().get_visible_rect().size), Color(0, 0, 0, 0.68))
	_view.draw_rect(Rect2(Vector2.ZERO, PANEL), Color("172128"))
	_text(Vector2(32, 55), "FIELD PACK", 28)
	_text(Vector2(825, 52), "I   /   Close")
	for y in GRID.size.y:
		for x in GRID.size.x:
			_view.draw_rect(_box(Rect2i(x, y, 1, 1)).grow(-2), Color("283640"))
	for key in _cells:
		var box := _box(_cells[key]).grow(-5)
		_view.draw_rect(box, Color("435867") if key != _held else Color("313e46"))
		var center := box.get_center()
		_view.draw_string(ThemeDB.fallback_font, Vector2(box.position.x, center.y + 5), key.capitalize(), HORIZONTAL_ALIGNMENT_CENTER, box.size.x, 15)
		if key in SUPPLIES:
			_text(center + Vector2(-10, 30), "×%d" % count_item(key), 16, ACCENT)
	var area := Rect2i(_cursor, Vector2i.ONE)
	var selected := item_at(_cursor)
	var tint := ACCENT
	var status := "Select an item"
	if _held != "":
		selected = _held
		area = _candidate(_held, _cursor, _turned)
		status = "Ready to place"
		if not _fits(_held, area):
			tint = Color("ff9985")
			status = "Blocked / outside pack"
		area = area.intersection(GRID)
		_view.draw_rect(_box(area), Color(tint, 0.2))
	elif selected != "":
		status = "Ready to pick up"
	_view.draw_rect(_box(area).grow(-2), tint, false, 3)
	_view.draw_rect(EQUIP, Color("285e53") if _equipped else Color("435867"))
	_text(Vector2(654, 129), "Stow scanner" if _equipped else "Equip scanner", 20)
	_text(Vector2(857, 129), "E / Y", 18, ACCENT)
	_text(Vector2(636, 186), "Scanner: equipped" if _equipped else "Scanner: stowed", 18, ACCENT)
	_text(Vector2(636, 258), selected.capitalize() if selected else "Empty", 24)
	_text(Vector2(636, 292), status, 18, tint)
	for i in SUPPLIES.size():
		var key: String = SUPPLIES[i]
		_text(Vector2(636, 384 + i * 36), key.capitalize())
		_text(Vector2(896, 384 + i * 36), str(count_item(key)), 18, ACCENT)
	_text(Vector2(32, 520), "Move: arrows / D-pad / mouse                 Pick up or place: Enter / A / left click")
	_text(Vector2(32, 556), "Rotate held: R / X / right click                 Cancel: Backspace / B / click outside grid")
