extends Node3D
## Offline and host run the same simulation. Clients send controls, never patient values.
const ROLES := ["Rifleman","Corpsman","Doctor","Support"]
const POINTS := [Vector3(-40,0,0),Vector3(-20,0,0),Vector3.ZERO,Vector3(20,0,0),Vector3(40,0,0)]
const FIELDS := ["blood_ml","blood_type","state","truly_dead","oxy_total","tox_total","organ_damage","organ_destroyed","region_damage","bleed_rate_ml_min","wounds","tourniquets","window_remaining_s","stamina","exhausted","arrest_cause","treated","support_oxy_s"]
var lobby = preload("res://scripts/deployment.gd").new()
var pack = preload("res://scripts/pack_grid.gd").new()
var front
var terrain
var rules
var clinic
var link
var units := []
var dev := false
var counts := Vector2i.ZERO
var strikes:=0
var pressure:=0.0
var pain:=0.0
var effects:=Node3D.new()
var edges:=ColorRect.new()
var dedicated := false
var restart_in := 8.0
var mode := ""
var slot := -1
var side := 0
var role := "Corpsman"
var patient := -1
var drags := {}
var seats := {}
var keys := {}
var actions := []
var reports := {}
var epoch := 0
var send_delay := 0.0
var timer := 0.0
var note := ""
var debug_visible := false
var overlay := CanvasLayer.new()
var info := Label.new()
var prompt := Label.new()
var mask := ColorRect.new()
var marker := []
var escaping := false
var ended := false
var mission_length := 3600
var net_age := 0.0
var needs_sync := true

func _ready():
	add_child(effects)
	add_child(lobby)
	add_child(pack)
	_make_hud()
	lobby.launch.connect(deploy)
	Input.mouse_mode=Input.MOUSE_MODE_VISIBLE
	for arg in OS.get_cmdline_user_args():
		if arg in ["--dedicated","--dev-server"]:
			dev=arg=="--dev-server"
			dedicated=true
			deploy("host","",0,"Corpsman")
			if not link: get_tree().quit(1)
			else: print("Dedicated UDP 24680 ready; waiting for 2 players")
			break
		if arg=="--solo" or arg=="--host" or arg.begins_with("--join="):
			deploy("join" if arg.contains("=") else arg.substr(2),arg.trim_prefix("--join="),0,"Corpsman")
			break

func component(script_name:String):
	var obj=load("res://scripts/"+script_name+".gd").new()
	obj.name=script_name.capitalize().replace(" ","")
	add_child(obj)
	return obj

func deploy(kind:String,address:String,team:int,job:String):
	if mode!="": return
	if kind=="range":
		get_tree().change_scene_to_file("res://scenes/main.tscn")
		return
	if kind=="join" and not address.is_valid_ip_address():
		lobby.note.text="Enter the host's LAN IP address."
		return
	if kind in ["dev","devhost"]:
		dev=true
		kind="host" if kind=="devhost" else "solo"
	mode=kind; side=team; role=job
	mission_length=[3600,600,10800][lobby.duration.selected]
	if mode!="solo":
		link=component("session_link")
		link.joined.connect(_joined)
		link.departed.connect(_departed)
		link.lost.connect(_lost)
		link.command.connect(_command)
		link.snapshot.connect(_snapshot)
		var err:int=link.start(address if kind=="join" else "")
		if err!=OK:
			lobby.note.text=error_string(err); link.queue_free();link=null;mode="";return
	lobby.hide()
	terrain=component("wastes")
	clinic=component("clinic")
	clinic.set_open(false)
	clinic.request.connect(func(action):intent({"op":"care","patient":patient,"action":action}))
	clinic.closed.connect(close_panel)
	build_round()
	if dev:set_bots(lobby.west.selected,lobby.east.selected)
	if dedicated: return
	if mode!="join":
		occupy(0,side*4,role)
		activate(side*4)
	else:
		info.text="Connecting…   Esc to leave"
		units[0].cam.make_current()

func set_bots(west:int,east:int):
	if not dev:return
	counts=Vector2i(clampi(west,0,4),clampi(east,0,4))
	front.sandbox=true
	var budget:=counts
	for i in units.size():
		var team:=i/4
		var human:bool=front.humans.has(i)
		var active:bool=human or budget[team]>0
		if active and not human:budget[team]-=1
		if active:front.inactive.erase(i)
		else:front.inactive[i]=true
		_sync_presence(i,active)

func _sync_presence(i:int,active:bool):
	var actor=units[i]
	if actor.visible==active:return
	actor.visible=active
	actor.ph.set_process(active and mode!="join")
	for area in actor.get_children():
		if area is Area3D:area.collision_layer=1 if active else 0
	if not active:
		rules.cancel(actor)
		actor.ph.reset_test_subject()
		actor.position=Vector3(-36 if i<4 else 36,.025,[0,-8,8,2][i%4])
		actor.velocity=Vector3.ZERO

func build_round():
	strikes=0;pressure=0;pain=0
	for e in effects.get_children():e.queue_free()
	if front:
		for obj in [front,rules]+units:
			remove_child(obj);obj.queue_free()
	units.clear();drags.clear();keys.clear();actions.clear();reports.clear()
	ended=false;needs_sync=true;patient=-1;escaping=false
	for i in 8:
		var actor=load("res://scenes/player.tscn").instantiate()
		actor.name="FieldUnit"+str(i)
		actor.team=i/4
		actor.role=ROLES[i%4]
		actor.collision_layer=2
		actor.collision_mask=1
		actor.position=Vector3(-36 if i<4 else 36,.025,[0,-8,8,2][i%4])
		actor.rotation.y=-PI*.5 if i<4 else PI*.5
		actor.get_node("Weapon").view.free()
		actor.get_node("Weapon").view=load("res://scripts/waste_view.gd").new()
		add_child(actor)
		actor.ph.blood_type=["A+","O+","B-","AB+","O-","A-","B+","AB-"][i]
		actor.ph.set_process(mode!="join")
		units.append(actor)
		var avatar=load("res://scripts/field_avatar.gd").new()
		avatar.name="Avatar"
		actor.add_child(avatar)
		avatar.configure(actor.team,actor.role,false)
		actor.get_node("Weapon").order.connect(_local_order)
		actor.get_node("Weapon").resolved.connect(_resolved.bind(i))
		control(i,false)
		var report:=AudioStreamPlayer3D.new()
		report.name="Report"
		report.stream=actor.get_node("Weapon/Shot").stream
		report.unit_size=7.0;report.max_distance=65.0;report.volume_db=-10
		actor.add_child(report)
		report.position.y=1.25
	front=component("front")
	front.setup(units,POINTS.duplicate())
	front.remaining=float(mission_length)
	front.humans.clear()
	rules=component("clinical_rules")
	for actor in units: rules.prepare(actor)
	for id in seats:
		var s:int=seats[id]
		front.humans[s]=true
	if slot>=0: activate(slot)

func control(i:int,active:bool):
	var a=units[i]
	a.set_physics_process(active);a.set_process_input(active)
	a.get_node("HUD").visible=active
	var tool=a.get_node("Weapon")
	tool.set_physics_process(active);tool.set_process_unhandled_input(active)
	tool.mouse_down=false;tool.trigger_down=false
	tool.proxy=active and mode=="join"
	if not active: a.ph.sprinting=false

func occupy(id:int,s:int,job:String):
	seats[id]=s;front.humans[s]=true
	if dev:set_bots(counts.x,counts.y)
	if dedicated: print("Joined slot ",s," players ",seats.size())
	var a=units[s]
	# Swap unoccupied specialities so solo squads still have a doctor.
	for i in units.size():
		var peer=units[i]
		if peer.team==a.team and peer.role==job and not front.humans.has(i):
			peer.role=a.role;peer.kit={};rules.prepare(peer)
			peer.get_node("Avatar").configure(peer.team,peer.role,false)
			break
	a.role=job;a.kit={};rules.prepare(a)
	a.get_node("Avatar").configure(a.team,job,s==slot)

func activate(index:int):
	if slot>=0 and slot!=index: control(slot,false)
	slot=index
	var actor=units[slot]
	actor.cam.make_current()
	actor.get_node("Avatar").configure(actor.team,actor.role,true)
	control(slot,true)
	Input.mouse_mode=Input.MOUSE_MODE_CAPTURED

func restart():
	if mode=="join" or (front.winner==-1 and not dev): return
	restart_in=8.0
	var jobs:Dictionary={}
	for id in seats: jobs[id]=units[seats[id]].role
	epoch+=1
	close_panel()
	build_round()
	for id in seats: occupy(id,seats[id],jobs[id])
	if dev:set_bots(counts.x,counts.y)
	if not dedicated: activate(slot)

func hospital(index:int) -> bool:
	var a=units[index]
	return a.position.distance_to(POINTS[a.team*4])<7

func reachable(i:int,j:int) -> bool:
	if i==j: return true
	if front.inactive.has(j):return false
	if j<0 or j>=units.size() or units[i].team!=units[j].team: return false
	var a:Vector3=units[i].position+Vector3.UP*.6
	var b:Vector3=units[j].position+Vector3.UP*.6
	if a.distance_to(b)>2.5: return false
	return get_world_3d().direct_space_state.intersect_ray(PhysicsRayQueryParameters3D.create(a,b,1)).is_empty()

func nearest(i:int,fallen_only:=false) -> int:
	var best:=i
	var score:=99.0
	for j in units.size():
		if i==j or not reachable(i,j): continue
		var a=units[j]
		if fallen_only and (a.can_move() or a.ph.truly_dead): continue
		var value:float=units[i].position.distance_to(a.position)+(3 if a.can_move() else 0)
		if value<score: score=value;best=j
	return best

func toggle_care(self_only:=false):
	if clinic.visible: close_panel();return
	if not units[slot].can_move(): return
	close_panel()
	patient=slot if self_only else nearest(slot)
	control(slot,false)
	Input.mouse_mode=Input.MOUSE_MODE_VISIBLE
	clinic.open_for(units[slot],units[patient],hospital(patient))

func toggle_pack():
	if pack.visible: close_panel();return
	if not units[slot].can_move(): return
	close_panel();control(slot,false)
	Input.mouse_mode=Input.MOUSE_MODE_VISIBLE
	var supply:Dictionary=units[slot].kit.get("stock",{})
	for key in ["scanner","packing","tourniquet","dressing"]:
		pack._stock[key]=supply.get(key,0)
	pack._equipped=units[slot].kit.get("equipped",false)
	pack.set_open(true)

func close_panel():
	if slot<0: return
	if pack.visible: intent({"op":"equip","on":pack.has_scanner()})
	if patient>=0: intent({"op":"cancel"})
	patient=-1
	pack.set_open(false);clinic.set_open(false)
	control(slot,true);escaping=false
	Input.mouse_mode=Input.MOUSE_MODE_CAPTURED

func say(text:String):
	note=text;timer=3

func intent(data:Dictionary):
	if mode=="join": link.send_command(data,true)
	else: apply_order(slot,data)

func apply_order(i:int,d:Dictionary):
	if i<0 or i>=units.size() or front.winner!=-1: return
	var a=units[i]
	var tool=a.get_node("Weapon")
	if d.get("op")=="cancel": rules.cancel(a);return
	if not a.can_move(): return
	var msg:=""
	match d.get("op"):
		"drag":
			if drags.has(i):
				drags.erase(i);a.towing=false;msg="Released"
			else:
				var j:=nearest(i,true)
				if j!=i and not drags.values().has(j):
					drags[i]=j;a.towing=true;msg="Evacuating • G to release"
				else: msg="Move within reach of a fallen ally"
		"care":
			if typeof(d.get("patient"))!=TYPE_INT or typeof(d.get("action"))!=TYPE_STRING: return
			var j:int=d.patient
			if reachable(i,j) and d.action.length()<128:
				msg=rules.start(a,units[j],d.action,hospital(j))
		"choose":
			if typeof(d.get("index"))==TYPE_INT: tool.select_prop(clampi(d.index,0,3))
		"fire":
			if typeof(d.get("orient"))==TYPE_VECTOR2 and d.orient.is_finite() and typeof(d.get("aim"))==TYPE_VECTOR2 and d.aim.is_finite():
				var saved:=Vector2(a.rotation.y,a.cam.rotation.x)
				var old:Vector2=tool.aim_offset
				a.rotation.y=wrapf(d.orient.x,-PI,PI)
				a.cam.rotation.x=clampf(d.orient.y,-1.4,1.4)
				tool.aim_offset=d.aim.clamp(-tool.AIM_LIMIT,tool.AIM_LIMIT)
				tool._fire()
				a.rotation.y=saved.x;a.cam.rotation.x=saved.y;tool.aim_offset=old
			else:tool._fire()
		"cycle": tool.cycle()
		"swap": tool.swap_mag()
		"equip":
			a.kit.equipped=d.get("on")==true and a.kit.stock.get("scanner",0)>0
		"supply":
			if hospital(i):
				for n in tool.feeds.size(): tool.feeds[n].spare=tool.LOADOUT[n][2]
				msg="Reserve magazines replenished"
	if msg!="":
		if i==slot: say(msg)
		else: reports[i]=msg

func _haul(delta:float):
	for i in drags.keys():
		var j:int=drags[i]
		var rescuer=units[i];var casualty=units[j]
		if not rescuer.can_move() or casualty.can_move() or not reachable(i,j):
			drags.erase(i);rescuer.towing=false;continue
		var offset:Vector3=rescuer.position-casualty.position
		offset.y=0
		if offset.length()>1.1: casualty.move_and_collide(offset.limit_length(minf(4*delta,offset.length()-1.1)))

func _joined(id:int):
	if mode=="join": link.send_command({"op":"join","side":side,"job":role},true)

func _departed(id:int):
	if not seats.has(id): return
	var i:int=seats[id]
	front.humans.erase(i);seats.erase(id);keys.erase(i)
	if dev:set_bots(counts.x,counts.y)
	if dedicated: print("Left slot ",i," players ",seats.size())
	rules.cancel(units[i]);drags.erase(i);units[i].towing=false

func _lost():
	if mode=="join":
		slot=-1; info.text="Connection closed   /   Esc to return"
		for i in units.size(): control(i,false)
		Input.mouse_mode=Input.MOUSE_MODE_VISIBLE

func _command(id:int,d:Dictionary):
	if mode!="host": return
	if not seats.has(id):
		if d.get("op")!="join" or d.get("job") not in ROLES or d.get("side") not in [0,1]: return
		for team in [d.side,1-d.side]:
			for i in units.size():
				if units[i].team==team and not front.humans.has(i) and units[i].can_move():
					occupy(id,i,d.job);return
		link.send_snapshot(id,{"denied":true},true);return
	var index:int=seats[id]
	if d.get("op")=="motion":
		if typeof(d.get("move"))!=TYPE_VECTOR2 or not d.move.is_finite(): return
		if typeof(d.get("orient"))!=TYPE_VECTOR2 or not d.orient.is_finite(): return
		if typeof(d.get("aim"))!=TYPE_VECTOR2 or not d.aim.is_finite(): return
		if typeof(d.get("lean"))!=TYPE_FLOAT: return
		var actor=units[index]
		actor.rotation.y=wrapf(d.orient.x,-PI,PI)
		actor.cam.rotation.x=clampf(d.orient.y,-1.4,1.4)
		var tool=actor.get_node("Weapon")
		tool.aim_offset=d.aim.clamp(-tool.AIM_LIMIT,tool.AIM_LIMIT)
		var last:Dictionary=keys.get(index,{})
		var k:={"move":d.move.limit_length(),"lean":clampf(d.lean,-1,1) if is_finite(d.lean) else 0.0,"age":0.0}
		for flag in ["jump","prone","crouch","dash"]:
			k[flag]=d.get(flag)==true or (flag!="dash" and last.get(flag,false))
		keys[index]=k
	elif actions.size()<100: actions.append([id,d])

func _local_order(op:String,index:int):
	if mode!="join" or slot<0:return
	var data:={"op":op,"index":index}
	if op=="fire":
		var actor=units[slot]
		data.aim=actor.get_node("Weapon").aim_offset
		data.orient=Vector2(actor.rotation.y,actor.cam.rotation.x)
	link.send_command(data,true)

func _resolved(victim,start:Vector3,end:Vector3,surface:bool,i:int):
	var j:int=units.find(victim)
	if slot>=0:present(i,j,start,end,surface)
	if mode=="host":
		for id in seats:
			if id==0:continue
			link.send_snapshot(id,{"shot":i,"target":j,"from":start,"end":end,"surface":surface,"epoch":epoch},j>=0 and seats[id] in [i,j])

func present(i:int,j:int,start:Vector3,end:Vector3,surface:bool):
	if slot<0 or ended:return
	var me=units[slot]
	var tool=me.get_node("Weapon")
	if i!=slot:units[i].get_node("Report").play()
	if i==slot and j>=0:tool.confirm_hit()
	if j==slot:
		strikes+=1;pain=1.0
		tool.get_node("Strike").play()
		say("HIT   •   M for care")
	elif i!=slot and units[i].team!=me.team:
		var eye:Vector3=me.cam.global_position
		var closest:=Geometry3D.get_closest_point_to_segment(eye,start,end)
		var gap:=eye.distance_to(closest)
		if gap<2.2 and (eye-start).dot(end-start)>0 and (eye-end).dot(end-start)<0:
			var ray:=PhysicsRayQueryParameters3D.create(eye,closest,1)
			if gap<.01 or get_world_3d().direct_space_state.intersect_ray(ray).is_empty():
				pressure=minf(1.0,pressure+.6*(1.0-gap/2.2))
				tool.get_node("Pass").play()
	if surface and me.position.distance_to(end)<10: tool.get_node("Stone").play()
	if dedicated:return
	var dir:=start.direction_to(end)
	if dir.is_zero_approx():return
	var length:=minf(3.0,start.distance_to(end)*.45)
	var point:=end-dir*.03
	if i!=slot:_streak(start+dir*.5,dir,.36,.095,Color("ffc46f"),.065)
	_streak(point-dir*length*.5,dir,length,.014,Color("ffd798"),.052)
	if surface or j>=0:
		for n in 5:
			var spread:=Vector3(cos(n*2.4),.5+sin(n*2.4),sin(n*2.4)).normalized()-dir*.75
			_streak(point,spread.normalized(),.078,.029,Color("b76545") if j>=0 else Color("ecc18a"),.19,spread*.39)

func _streak(center:Vector3,dir:Vector3,length:float,width:float,tint:Color,life:float,travel:=Vector3.ZERO):
	var fx:=MeshInstance3D.new()
	var mesh:=BoxMesh.new()
	mesh.size=Vector3(width,width,length)
	var mat:=StandardMaterial3D.new()
	mat.shading_mode=BaseMaterial3D.SHADING_MODE_UNSHADED
	mat.albedo_color=tint
	mesh.material=mat;fx.mesh=mesh
	fx.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	effects.add_child(fx)
	fx.position=center
	fx.look_at(center+dir,Vector3.RIGHT if absf(dir.y)>.99 else Vector3.UP)
	var tween:=fx.create_tween()
	tween.tween_property(fx,"position",center+travel,life)
	tween.parallel().tween_property(fx,"scale",Vector3.ONE*.03,life)
	tween.tween_callback(fx.queue_free)

func _transmit():
	if seats.is_empty() or (not dedicated and seats.size()<2):return
	var states:=[]
	for actor in units:
		var values:=[]
		for field in FIELDS: values.append(actor.ph.get(field))
		states.append([actor.position,actor.rotation.y,actor.stance,actor.role,values,actor.kit,actor.velocity])
	for id in seats:
		if id==0:continue
		var i:int=seats[id]
		var tool=units[i].get_node("Weapon")
		link.send_snapshot(id,{"dev":dev,"disabled":front.inactive,"counts":counts,"slot":i,"seq":epoch,"actors":states,"owners":front.owners,"held":front._held,"time":front.remaining,"winner":front.winner,"drags":drags,"feeds":tool.feeds,"msg":reports.get(i,"")})
		reports.erase(i)

func _snapshot(data:Dictionary):
	if mode!="join": return
	if data.has("shot"):
		if data.get("epoch",-1)==epoch:present(data.shot,data.target,data["from"],data.end,data.surface)
		return
	if data.has("denied"): info.text="No live slots • Esc to leave";return
	if data.get("seq",-1)<epoch or not data.has("actors"): return
	if data.seq!=epoch:
		epoch=data.seq;close_panel();build_round()
	if slot!=data.slot: activate(data.slot)
	dev=data.get("dev",false)
	if dev:
		counts=data.counts;front.inactive=data.disabled
		for i in units.size():_sync_presence(i,not front.inactive.has(i))
	net_age=0
	front.remaining=data.time;front.winner=data.winner
	front.owners.assign(data.owners);front._held.assign(data.held);drags=data.drags
	if data.msg!="":say(data.msg)
	for i in units.size():
		var actor=units[i]
		var state:Array=data.actors[i]
		if i!=slot or needs_sync or actor.position.distance_to(state[0])>1.5:
			actor.position=state[0];actor.rotation.y=state[1];actor.velocity=state[6]
		else: actor.position=actor.position.lerp(state[0],.12)
		if actor.role!=state[3]:
			actor.role=state[3];actor.get_node("Avatar").configure(actor.team,actor.role,i==slot)
		for f in FIELDS.size():actor.ph.set(FIELDS[f],state[4][f])
		if state[2]!=actor.stance:actor._set_stance(state[2])
		actor.kit=state[5];actor.towing=drags.has(i)
	units[slot].get_node("Weapon").feeds.assign(data.feeds)
	needs_sync=false

func _physics_process(delta:float):
	if not front:return
	if dedicated:
		if Time.get_ticks_msec()>=3600000:
			get_tree().quit();return
		if front.winner!=-1:
			restart_in-=delta
			if restart_in<=0: restart()
		var waiting:bool=seats.size()<(1 if dev else 2) or front.winner!=-1
		for a in units: a.ph.set_process(not waiting and a.visible)
		if waiting:
			actions.clear();keys.clear()
			send_delay-=delta
			if send_delay<=0:
				send_delay=.1;_transmit()
			return
	if mode=="join":
		net_age+=delta
		if slot<0 or ended:return
		var me=units[slot]
		var data:Dictionary=me.controls() if me.is_physics_processing() else {"move":Vector2.ZERO,"lean":0.0}
		data.op="motion";data.orient=Vector2(me.rotation.y,me.cam.rotation.x);data.aim=me.get_node("Weapon").aim_offset
		link.send_command(data)
	else:
		if front.winner==-1:
			for id in seats:
				if id==0:continue
				var i:int=seats[id]
				var k:Dictionary=keys.get(i,{})
				units[i].move_intent(delta,k if k.get("age",1)<.35 else {})
				k.age=k.get("age",0.0)+delta
				for flag in ["jump","prone","crouch"]: k[flag]=false
				var tool=units[i].get_node("Weapon")
				tool.cooldown=maxf(0,tool.cooldown-delta)
			for event in actions:
				if seats.has(event[0]):apply_order(seats[event[0]],event[1])
			actions.clear()
			front.advance(delta)
			_haul(delta)
			rules.advance(delta,units)
		send_delay-=delta
		if mode=="host" and send_delay<=0:
			send_delay=.08;_transmit()
	for a in units:
		a.get_node("Avatar").pose(a.stance,a.velocity.length()>.2,not a.can_move(),delta)
	if slot>=0 and not ended and front.winner!=-1:
		close_panel();ended=true;control(slot,false)
		for a in units:a.ph.set_process(false)
		Input.mouse_mode=Input.MOUSE_MODE_VISIBLE

func _make_hud():
	add_child(overlay);overlay.layer=4
	overlay.add_child(mask);mask.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	mask.mouse_filter=Control.MOUSE_FILTER_IGNORE
	mask.material=ShaderMaterial.new();mask.material.shader=preload("res://scripts/vision.gdshader")
	mask.hide()
	overlay.add_child(edges);edges.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	edges.mouse_filter=Control.MOUSE_FILTER_IGNORE
	edges.material=ShaderMaterial.new();edges.material.shader=preload("res://scripts/pressure.gdshader")
	for l in [info,prompt]:
		overlay.add_child(l)
		l.mouse_filter=Control.MOUSE_FILTER_IGNORE
		l.add_theme_color_override("font_outline_color",Color.BLACK)
		l.add_theme_constant_override("outline_size",6)
		l.add_theme_font_size_override("font_size",18)
	info.position=Vector2(22,16)
	prompt.horizontal_alignment=HORIZONTAL_ALIGNMENT_CENTER
	for i in 8:
		var l:=Label.new();l.mouse_filter=Control.MOUSE_FILTER_IGNORE
		l.add_theme_constant_override("outline_size",5)
		l.add_theme_color_override("font_outline_color",Color.BLACK)
		overlay.add_child(l);marker.append(l)

func _process(delta:float):
	if slot<0 or not front:return
	var a=units[slot];var ph=a.ph
	var vp:=get_viewport().get_visible_rect().size
	timer-=delta
	pressure=move_toward(pressure,0,delta*.63)
	pain=move_toward(pain,0,delta*2.4)
	edges.material.set_shader_parameter("pain",pain)
	edges.material.set_shader_parameter("pressure",pressure)
	var severity:=maxf(float(ph.organ_damage.get("eyes",0))/80.0,[0.0,.38,.81,1.0][ph.oxygen_band()])
	mask.visible=severity>0 and not ended
	mask.material.set_shader_parameter("severity",minf(1,severity))
	var ear:=clampf(float(ph.organ_damage.get("ears",0))/80,0,1)
	AudioServer.set_bus_volume_db(0,-55*ear)
	if not a.can_move() and (clinic.visible or pack.visible):close_panel()
	if patient>=0 and not reachable(slot,patient):close_panel();say("Out of reach")
	terrain.set_owners(front.owners)
	for j in units.size():
		var other=units[j];var label=marker[j]
		var pos:Vector3=other.position+Vector3.UP*(2 if other.can_move() else .7)
		label.visible=other.visible and not ended and j!=slot and other.team==a.team and not a.cam.is_position_behind(pos) and not clinic.visible and not pack.visible
		if label.visible:
			label.position=a.cam.unproject_position(pos)-Vector2(45,10)
			label.modulate=Color("8bf0dc") if other.can_move() else Color("ffc389")
			label.text=(other.role if other.can_move() else ("Lost" if other.ph.state==2 else "+ Aid"))+"  %dm"%int(a.position.distance_to(other.position))
	var faction:String=["TIDE    →","←    KILN"][a.team]
	var flags:=PackedStringArray()
	for i in front.owners.size():
		var owner:int=front.owners[i]
		var progress:float=front._held[i]
		flags.append("%02d %s"%[i+1,["—","Tide","Kiln"][owner+1]]+(" %d%%"%int(progress*100/front.HOLD) if progress>0 else ""))
	info.text="%s   %s    /    %s   •   %02d:%02d\n%s"%[faction,a.role,mode.to_upper(),int(front.remaining/60),int(front.remaining)%60,"    |    ".join(flags)]
	if dev:
		info.text="DEV   /   Tide %d    Kiln %d    •    No round end"%[units.slice(0,4).filter(func(u):return u.visible).size(),units.slice(4).filter(func(u):return u.visible).size()]
		if mode!="join":info.text+="\nF6 / F7  bots per side    F8  reset"
	prompt.position=Vector2(0,vp.y-91);prompt.size=Vector2(vp.x,80)
	prompt.visible=not clinic.visible and not pack.visible
	var status:String=[""," • Blurred"," • Delirium"," • Unconscious"][ph.oxygen_band()]
	var hint:="M  Care     G  Drag     I  Pack"
	if hospital(slot):hint+="     /   Hospital   H  Resupply"
	if drags.has(slot):hint="Evacuating   /   G  Release"
	if ph.bleed_rate_ml_min>0:status+=" • Bleeding"
	if not a.can_move():hint="Awaiting aid" if ph.state==0 else a.status()
	if timer>0:hint=note
	if a.kit.get("receiving","")!="":hint="Receiving care  /  "+a.kit.receiving
	prompt.text="%s     Stamina %d%s\n%s"%[a.get_node("Weapon").counter(),ph.stamina,status,hint]
	if mode=="join" and net_age>2:prompt.text="Connection interrupted"
	if escaping or ended:
		prompt.position.y=vp.y*.45
		if ended:
			prompt.text=("DRAW" if front.winner==2 else ("VICTORY" if front.winner==a.team else "DEFEAT"))+"\n"+("Wait for host" if mode=="join" else "Enter / A   Rematch")+"     Esc / View   Return"
		else: prompt.text="Leave match?   Enter / A   Leave     Esc / View   Resume"

func _input(event:InputEvent):
	if not event.is_pressed() or event.is_echo():return
	var k:int=event.keycode if event is InputEventKey else 0
	var b:int=event.button_index if event is InputEventJoypadButton else -1
	var back:=k==KEY_ESCAPE or b==JOY_BUTTON_BACK
	var accept:=k==KEY_ENTER or b==JOY_BUTTON_A
	if slot<0:
		if back and mode!="":get_tree().reload_current_scene()
		return
	if dev and mode!="join" and k in [KEY_F6,KEY_F7,KEY_F8]:
		if k==KEY_F6:set_bots((counts.x+1)%5,counts.y)
		if k==KEY_F7:set_bots(counts.x,(counts.y+1)%5)
		if k==KEY_F8:restart()
	elif ended:
		if accept:restart()
		elif back:get_tree().reload_current_scene()
	elif clinic.visible or pack.visible:
		if back or k==KEY_M or k==KEY_I or b==JOY_BUTTON_START:close_panel()
		else:return
	elif escaping:
		if accept:get_tree().reload_current_scene()
		elif back:close_panel()
	else:
		if back:
			escaping=true;control(slot,false);Input.mouse_mode=Input.MOUSE_MODE_VISIBLE
		elif k==KEY_M or b==JOY_BUTTON_START:toggle_care(Input.is_key_pressed(KEY_SHIFT))
		elif k==KEY_I or b==JOY_BUTTON_DPAD_DOWN:toggle_pack()
		elif k==KEY_G or b==JOY_BUTTON_RIGHT_STICK:intent({"op":"drag"})
		elif k==KEY_H or b==JOY_BUTTON_DPAD_UP:intent({"op":"supply"})
		else:return
	get_viewport().set_input_as_handled()

func _exit_tree():
	AudioServer.set_bus_volume_db(0,0)
