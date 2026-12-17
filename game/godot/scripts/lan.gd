extends Node
## Two trusted LAN players. Poll ENet directly: no SceneTree RPCs or object decoding.

@onready var player = get_node("../Player")
var peer: ENetMultiplayerPeer
var avatar: Node3D
var partner := 0
var elapsed := 0.0
var pending := 0
var tag: Label3D
var conscious := false
var age := 0.0

func _ready() -> void:
	set_physics_process(false)
	for arg in OS.get_cmdline_user_args():
		if arg == "--host" or arg.begins_with("--join="):
			var err := start(arg)
			if err != OK: push_warning("LAN: " + error_string(err))
			break

func start(arg: String, port := 24680) -> Error:
	var host := arg == "--host"
	var ip := arg.trim_prefix("--join=")
	if not host and not ip.is_valid_ip_address(): return ERR_INVALID_PARAMETER
	peer = ENetMultiplayerPeer.new()
	var err := peer.create_server(port, 1) if host else peer.create_client(ip, port)
	if err != OK:
		peer = null
		return err
	if not host: player.position.x += 1.5
	avatar = Node3D.new()
	add_child(avatar)
	avatar.hide()
	_block(Vector3(0,1.11,0), Vector3(0.54,0.76,0.32))
	_block(Vector3(0,1.65,-0.04), Vector3.ONE * 0.3)
	for side in [-1,1]:
		_block(Vector3(side * 0.14,0.37,0), Vector3(0.2,0.74,0.23))
		_block(Vector3(side * 0.36,1.09,0), Vector3(0.15,0.65,0.2))
	tag = Label3D.new()
	tag.billboard = BaseMaterial3D.BILLBOARD_ENABLED
	tag.font_size = 32
	avatar.add_child(tag)
	peer.peer_connected.connect(func(id): partner = id; print("LAN connected"))
	peer.peer_disconnected.connect(func(_id): partner = 0; avatar.hide())
	set_physics_process(true)
	print("LAN ", arg, " UDP ", port)
	return OK

func _block(pos: Vector3, size: Vector3) -> void:
	var block := MeshInstance3D.new()
	block.mesh = BoxMesh.new()
	block.mesh.size = size
	block.position = pos
	avatar.add_child(block)

func _unhandled_input(event: InputEvent) -> void:
	if not partner or not event is InputEventKey or not event.pressed or event.echo: return
	if event.keycode == KEY_J: pending = 1
	if event.keycode == KEY_K: pending = 2

func _within_reach() -> bool:
	if not avatar.visible or age > 0.5: return false
	var a: Vector3 = player.global_position
	var b := avatar.global_position
	if a.distance_to(b) > 2.5: return false
	var ray := PhysicsRayQueryParameters3D.create(a + Vector3.UP * 0.5, b + Vector3.UP * 0.5, 1, [player.get_rid()])
	return player.get_world_3d().direct_space_state.intersect_ray(ray).is_empty()

func _physics_process(delta: float) -> void:
	age += delta
	peer.poll()
	if peer.get_connection_status() == MultiplayerPeer.CONNECTION_DISCONNECTED:
		avatar.hide()
		set_physics_process(false)
		print("LAN disconnected")
		return
	while peer.get_available_packet_count() > 0:
		var sender := peer.get_packet_peer()
		var data := peer.get_packet()
		if partner != 0 and sender == partner: _receive(data)
	if pending and partner and player.can_move() and _within_reach():
		peer.set_target_peer(partner)
		peer.transfer_mode = MultiplayerPeer.TRANSFER_MODE_RELIABLE
		peer.put_packet(PackedByteArray([pending]))
	pending = 0
	elapsed += delta
	if partner and elapsed >= 0.05:
		elapsed = 0
		var p: Vector3 = player.global_position
		peer.set_target_peer(partner)
		peer.transfer_mode = MultiplayerPeer.TRANSFER_MODE_UNRELIABLE_ORDERED
		var ph = player.ph
		peer.put_packet(PackedFloat32Array([p.x,p.y,p.z,player.rotation.y,player.body.shape.height,
			3 if ph.vital_pair_active() and not player.can_move() else ph.state,ph.bleed_rate_ml_min]).to_byte_array())

func _receive(data: PackedByteArray) -> void:
	if data.size() == 1:
		if conscious and _within_reach():
			match data[0]:
				1: player.ph.bandage()
				2: player.ph.revive()
		return
	if data.size() != 28: return
	var pose := data.to_float32_array()
	for value in pose:
		if not is_finite(value) or absf(value) > 10000: return
	avatar.global_position = Vector3(pose[0],pose[1],pose[2])
	avatar.rotation.y = pose[3]
	var state := int(pose[5])
	if state not in [0,1,2,3]: return
	age = 0.0
	conscious = state == 0
	avatar.scale.y = clampf(pose[4],0.4,1.8) / 1.8 if conscious else 0.3
	tag.position.y = 1.8 + 0.24 / avatar.scale.y
	tag.text = "%s  %d ml/min\nJ dress / K revive" % [["Partner","ARREST","DEAD","UNCONSCIOUS"][state],pose[6]]
	avatar.show()

func _exit_tree() -> void:
	if peer: peer.close()
