extends CanvasLayer
## Passive adapter. Only the host interprets action IDs or spends supplies.
signal request(action:String)
signal closed
const Rules = preload("res://scripts/clinical_rules.gd")
const TABS := ["Wounds","Life","Chem","Theatre","History"]
const PARTS := ["","head","chest","groin","arm_l","arm_r","leg_l","leg_r"]
const BOXES := [Rect2(22,112,212,38),Rect2(87,160,82,54),Rect2(79,220,98,84),
	Rect2(79,310,98,46),Rect2(10,220,63,136),Rect2(183,220,63,136),
	Rect2(46,362,79,120),Rect2(131,362,79,120)]
const TEAL := Color("88f0d1")
const WARN := Color("ffad84")
const DIM := Color("afc5ce")
const TILE := Color("243840")
const ACTIVE := Color("235e5a")
const PANEL := Vector2(1112,676)
var view := Node2D.new()
var actor
var patient
var site := false
var tab := 0
var part := 0
var cursor := 0
var rows := []
var report := {}
var stock := {}
var hits := []
var clock := 0.0

func _ready():
	layer = 105
	add_child(view)
	view.draw.connect(_paint)
	set_open(false)

func open_for(who,target,at_hospital:bool):
	actor = who
	patient = target
	site = at_hospital
	tab = 0
	part = 0
	cursor = 0
	set_open(true)

func set_open(value:bool):
	visible = value
	hits.clear()
	if value: _refresh()

func _close():
	set_open(false)
	closed.emit()

func _process(delta):
	if not visible: return
	if not is_instance_valid(patient) or not is_instance_valid(actor):
		_close()
		return
	clock -= delta
	if clock<=0:
		clock = .1
		_refresh()

func _row(title:String,action := "",item := ""):
	rows.append([title,action,item])

func _refresh():
	var size := get_viewport().get_visible_rect().size
	view.scale = Vector2.ONE * minf(1,minf(size.x/PANEL.x,size.y/PANEL.y))
	view.position = ((size-PANEL*view.scale)/2).floor()
	stock = actor.kit.get("stock",{})
	report = actor.kit.get("report",{})
	if not actor.kit.get("equipped",false) or report.get("patient","")!=str(patient.name): report = {}
	rows.clear()
	var ph = patient.ph
	var level := Rules.tier(actor.role)
	match tab:
		0:
			var region:String = PARTS[part]
			for i in ph.wounds.size():
				var w:Dictionary = ph.wounds[i]
				if region!="" and w.region!=region: continue
				var desc := "#%d  %s  •  %s %s" % [i+1,w.region.capitalize(),w.tier,w.type]
				if w.dressed: _row(desc+"  / sealed")
				elif w.needs_pack and not w.packed: _row(desc+"  / Pack","pack:%d"%i,"packing")
				else: _row(desc+"  / Dress","dress:%d"%i,"dressing")
			if region in Rules.LIMBS:
				if ph.tourniquets.has(region): _row("Remove clamp • flow may return","release:"+region)
				else: _row("Clamp limb • prolonged use harms","clamp:"+region,"tourniquet")
				_row("Splint • "+("reinforced" if level>=2 else "temporary grade"),"splint:"+region,"splint")
			if region!="" and level>=2: _row("Rebuild region • needs sealed wounds","surgery:"+region,"surgery")
			if rows.is_empty(): _row("No visible wounds here")
		1:
			if level>=2: _row("Equip scanner + record snapshot","scan","scanner")
			_row("CPR • hold arrest clock, extend once","cpr")
			if level>=2:
				_row("Defib • restart at cost of heart strain","revive","revive")
				for bag in ["O-","A+"]:
					var hint := "unverified" if report.is_empty() else ("match" if bag in report.match else "TOX risk")
					_row("Transfuse  %s  •  %s"%[bag,hint],"bag:"+bag,bag)
			else: _row("Scanner, restart & bags need Corpsman+")
		2:
			var drugs:Dictionary = get_node("/root/MedicalData").drugs.drugs
			for key in Rules.BRANDS:
				if level<drugs[key].tier: continue
				var load_text := "?" if report.is_empty() else str(ceili(report.load.get(key,0)/60.0))
				_row("%s   [%s/%d]"%[Rules.BRANDS[key],load_text,drugs[key].od_threshold],"drug:"+key,key)
		3:
			if level<3 or not site: _row("Requires a Doctor inside the hospital")
			else:
				_row("Dialysis • clear toxin and dose stacks","dialysis","dialysis")
				if report.is_empty(): _row("Record a scan in Life to locate damage")
				else:
					for organ in report.organs:
						if report.organs[organ]<=0: continue
						if report.lost.get(organ,false):
							if organ!="brain": _row("Transplant • "+organ.capitalize(),"graft:"+organ,"graft")
						else: _row("Repair • "+organ.capitalize(),"repair:"+organ,"repair")
		4:
			if not report.is_empty():
				for entry in report.history: _row(entry)
			if rows.is_empty(): _row("No doses recorded • refresh via Life")
	cursor = clampi(cursor,0,rows.size()-1)
	view.queue_redraw()

func _press(i:int):
	if i>=rows.size(): return
	cursor = i
	var row:Array = rows[i]
	if row[1]!="" and (row[2]=="" or stock.get(row[2],0)>0): request.emit(row[1])

func _page(i:int):
	tab = posmod(i,TABS.size())
	cursor = 0
	_refresh()

func _region(i:int):
	part = posmod(i,PARTS.size())
	_page(0)

func _input(event):
	if not visible: return
	if event is InputEventMouseButton and event.pressed:
		if event.button_index==MOUSE_BUTTON_LEFT:
			for hit in hits:
				if hit[0].has_point(view.to_local(event.position)):
					hit[1].call()
					break
		elif event.button_index==MOUSE_BUTTON_WHEEL_DOWN: cursor += 1
		elif event.button_index==MOUSE_BUTTON_WHEEL_UP: cursor -= 1
	elif (event is InputEventKey or event is InputEventJoypadButton) and event.pressed:
		var key = event.keycode if event is InputEventKey else {
			JOY_BUTTON_A:KEY_ENTER,JOY_BUTTON_B:KEY_BACKSPACE,JOY_BUTTON_X:KEY_X,
			JOY_BUTTON_LEFT_SHOULDER:KEY_Q,JOY_BUTTON_RIGHT_SHOULDER:KEY_E,
			JOY_BUTTON_DPAD_LEFT:KEY_LEFT,JOY_BUTTON_DPAD_RIGHT:KEY_RIGHT,
			JOY_BUTTON_DPAD_UP:KEY_UP,JOY_BUTTON_DPAD_DOWN:KEY_DOWN}.get(event.button_index,0)
		match key:
			KEY_ENTER,KEY_SPACE: _press(cursor)
			KEY_X: request.emit("cancel")
			KEY_BACKSPACE: _close()
			KEY_Q: _page(tab-1)
			KEY_E: _page(tab+1)
			KEY_LEFT: _region(part-1)
			KEY_RIGHT: _region(part+1)
			KEY_DOWN: cursor = posmod(cursor+1,rows.size())
			KEY_UP: cursor = posmod(cursor-1,rows.size())
			_: return
	else: return
	get_viewport().set_input_as_handled()
	if visible: _refresh()

func _text(x,y,s,width,color:=Color.WHITE,size:=17):
	view.draw_string(ThemeDB.fallback_font,Vector2(x,y),str(s),HORIZONTAL_ALIGNMENT_LEFT,width,size,color)

func _button(rect:Rect2,label:String,fn:Callable,active:=false,color:=Color.WHITE):
	view.draw_rect(rect,ACTIVE if active else TILE)
	if active: view.draw_rect(rect,TEAL,false,2)
	view.draw_string(ThemeDB.fallback_font,Vector2(rect.position.x+2,rect.get_center().y+6),label,HORIZONTAL_ALIGNMENT_CENTER,rect.size.x-4,16,color)
	hits.append([rect,fn])

func _paint():
	if not visible or not is_instance_valid(patient): return
	hits.clear()
	var ph = patient.ph
	view.draw_rect(Rect2(Vector2.ZERO,PANEL),Color("101d24"))
	_text(22,36,"CARE   /   "+actor.role+"   /   "+("HOSPITAL" if site else "FIELD"),410,TEAL,20)
	_text(440,36,("Self" if patient==actor else str(patient.name))+"   •   "+["Circulation","ARREST","DEAD"][int(ph.state)],505,WARN if ph.state else Color.WHITE,19)
	_button(Rect2(975,10,115,38),"Close   B",_close)
	for i in TABS.size(): _button(Rect2(260+i*100,62,96,40),TABS[i],_page.bind(i),tab==i)
	_text(22,87,"TARGET REGION",215,DIM)
	for i in PARTS.size():
		var region:String = PARTS[i]
		var marked:bool = ph.tourniquets.has(region)
		for w in ph.wounds:
			if w.region==region and not w.dressed: marked=true
		_button(BOXES[i],"All wounds" if i==0 else region.capitalize(),_region.bind(i),part==i,WARN if marked else Color.WHITE)
	_text(20,513,"Orange: open / clamped",232,WARN)
	_text(20,543,"◀ ▶  Select region",232,DIM)
	var first := maxi(0,cursor-7)
	for i in range(first,mini(first+8,rows.size())):
		var row:Array = rows[i]
		var y := 114+(i-first)*49
		var box := Rect2(260,y,496,44)
		_button(box,"",_press.bind(i),i==cursor)
		_text(271,y+28,row[0],421,Color.WHITE if row[1]!="" else DIM)
		if row[2]!="":
			var n := int(stock.get(row[2],0))
			_text(701,y+28,"×%d"%n,53,TEAL if n else WARN)
	_text(260,532,["Select a limb for clamps, splints or surgery","Scan again after treatment for fresh values","[scan / limit]   Above limit: OD + organ damage","Operations cancel on movement","Last scan • newest first"][tab],435,DIM,16)
	_text(698,532,"%d/%d"%[cursor+1,rows.size()],65,TEAL,16)
	_text(782,88,"SCANNER   /   SNAPSHOT",318,TEAL)
	if report.is_empty():
		_text(782,135,"No scan on this patient",310)
		_text(782,165,"Life → Equip scanner",310,DIM)
	else:
		_text(782,130,"Blood  %s   %d  •  loss %d"%[report.type,report.blood,report.flow],316)
		_text(782,160,"Oxy debt %d    Tox %d  %s"%[report.oxy,report.tox,"OD" if report.od else ""],316,WARN if report.od else Color.WHITE)
		_text(782,204,"ORGAN DAMAGE",310,DIM)
		var y := 234
		for key in report.organs:
			if report.organs[key]<=0: continue
			_text(782,y,key.capitalize()+"   /   "+("LOST" if report.lost.get(key,false) else str(int(report.organs[key]))),300,WARN)
			y += 30
		if y==234: _text(782,y,"No damage detected",300)
	if ph.state==1: _text(782,490,"Arrest clock • %d ticks"%ceili(ph.window_remaining_s),317,WARN)
	_text(782,532,"Game units only",300,DIM)
	view.draw_rect(Rect2(22,559,1068,8),TILE)
	view.draw_rect(Rect2(22,559,1068*actor.kit.get("progress",0),8),TEAL)
	_text(22,599,("%.1fs  " % actor.kit.seconds_left if actor.kit.get("seconds_left",0)>0 else "")+actor.kit.get("task","")+"   "+actor.kit.get("note","Waiting for kit"),868,TEAL,18)
	_button(Rect2(905,576,185,38),"Interrupt   X",func(): request.emit("cancel"))
	_text(22,648,"Q E / LB RB   Tabs       ↑ ↓   Action       Enter / A   Apply       Backspace / B   Close       •       Simulation stays live",1070,DIM)
