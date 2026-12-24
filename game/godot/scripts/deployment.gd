extends CanvasLayer
signal launch(mode:String,address:String,side:int,role:String)
var ip := LineEdit.new()
var side := OptionButton.new()
var job := OptionButton.new()
var west:=OptionButton.new()
var east:=OptionButton.new()
var duration := OptionButton.new()
var note := Label.new()
var first: Button
const ROLES := ["Rifleman","Corpsman","Doctor","Support"]
func label(parent:Control,txt:String,size:int,col:String) -> Label:
	var l:=Label.new()
	l.text=txt
	l.add_theme_font_size_override("font_size",size)
	l.add_theme_color_override("font_color", Color(col))
	parent.add_child(l)
	return l
func option(col:Control,b:OptionButton,items:Array):
	for entry in items: b.add_item(entry)
	b.custom_minimum_size=Vector2(180,39)
	b.size_flags_horizontal=Control.SIZE_EXPAND_FILL
	col.add_child(b)
func button(col:Control,txt:String,mode:String) -> Button:
	var b:=Button.new()
	b.text=txt
	b.custom_minimum_size=Vector2(192,47)
	b.size_flags_horizontal=Control.SIZE_EXPAND_FILL
	b.pressed.connect(func(): launch.emit(mode,ip.text.strip_edges(),side.selected,ROLES[job.selected]))
	col.add_child(b)
	return b
func _ready():
	layer=110
	var canvas:=Control.new()
	add_child(canvas)
	canvas.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	canvas.draw.connect(func():
		var s:=canvas.size
		canvas.draw_rect(Rect2(Vector2.ZERO,s),Color("101d23"))
		canvas.draw_circle(s*Vector2(.85,.18),s.y*.12,Color("d98356"))
		for i in 3:
			var ridge:=PackedVector2Array([Vector2(0,s.y)])
			for j in 26: ridge.append(Vector2(s.x*j/25,s.y*(.28+i*.22+.07*sin(j*1.5+i)+.04*cos(j*.6))))
			ridge.append(s)
			canvas.draw_colored_polygon(ridge,Color(["503e3b","293437","15252a"][i]))
	)
	canvas.resized.connect(canvas.queue_redraw)
	var col:=VBoxContainer.new()
	canvas.add_child(col)
	col.set_anchors_and_offsets_preset(Control.PRESET_CENTER)
	col.offset_left=-406;col.offset_right=406;col.offset_top=-310;col.offset_bottom=310
	col.add_theme_constant_override("separation",10)
	label(col,"F L A T L I N E     /     01     •     THE SALT CUT",17,"8ed8c4")
	label(col,"Hold the crossing.",46,"fff0d4")
	label(col,"One life. Capture the linked posts, then the opposing base. Bring casualties home.",18,"ffffff")
	var options:=HBoxContainer.new()
	col.add_child(options)
	option(options,side,["Tide Union   /   West","Kiln Pact   /   East"])
	option(options,job,ROLES)
	job.select(1)
	option(options,duration,["Standard   /   60 min","Practice   /   10 min","Extended   /   180 min"])
	var row:=HBoxContainer.new()
	col.add_child(row)
	first=button(row,"Deploy solo","solo")
	button(row,"Host LAN","host")
	button(row,"Training range","range")
	var dev:=HBoxContainer.new()
	col.add_child(dev)
	option(dev,west,["Tide bots: 0","Tide bots: 1","Tide bots: 2","Tide bots: 3","Tide bots: 4"])
	option(dev,east,["Kiln bots: 0","Kiln bots: 1","Kiln bots: 2","Kiln bots: 3","Kiln bots: 4"])
	button(dev,"Dev solo","dev")
	button(dev,"Dev LAN host","devhost")
	var lan:=HBoxContainer.new()
	col.add_child(lan)
	ip.placeholder_text="Host LAN IP address   /   UDP 24680"
	ip.custom_minimum_size=Vector2(500,44)
	lan.add_child(ip)
	button(lan,"Join LAN","join")
	label(col,"4 v 4   /   Bots fill empty slots. LAN joins take over living bots, not fresh lives.",16,"f1c59c")
	label(col,"WASD   Move      Shift   Sprint      C / Z   Stance      Q / E   Lean      RMB   Focus",16,"e1eae6")
	label(col,"1–4   Switch      R   Magazine      F   Cycle      M   Care      G   Drag      I   Pack",16,"e1eae6")
	label(col,"Start   Care      View   Back      Stick click R   Drag      D-pad ↓   Pack      Esc   Leave",16,"e1eae6")
	col.add_child(note)
	note.add_theme_color_override("font_color",Color("ffb488"))
	first.grab_focus()
