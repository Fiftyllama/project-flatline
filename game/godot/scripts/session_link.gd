extends Node

signal joined(id: int)
signal departed(id: int)
signal lost()
signal command(id: int, payload: Dictionary)
signal snapshot(payload: Dictionary)

const MAX_COMMAND := 4096
const MAX_STATE := 131072
const PORT := 24680
var host := false
var connected := false
var _socket: ENetConnection
var _server: ENetPacketPeer
var _peers := {}
var _next_id := 2

func start(address: String) -> Error:
	if _socket: return ERR_ALREADY_IN_USE
	host = address.is_empty()
	if not host and not address.is_valid_ip_address(): return ERR_INVALID_PARAMETER
	_socket = ENetConnection.new()
	var err := _socket.create_host_bound("*", PORT, 7, 2) if host else _socket.create_host(1, 2)
	if err != OK:
		_socket = null
		return err
	if host:
		connected = true
	else:
		_server = _socket.connect_to_host(address, PORT, 2)
		if not _server:
			_socket = null
			return ERR_CANT_CONNECT
	return OK

func _process(_delta: float) -> void:
	while _socket:
		var event := _socket.service()
		if event[0] == ENetConnection.EVENT_NONE: return
		if event[0] == ENetConnection.EVENT_ERROR:
			_close()
			lost.emit()
			return
		var peer: ENetPacketPeer = event[1]
		match event[0]:
			ENetConnection.EVENT_CONNECT:
				if host:
					_peers[_next_id] = peer
					_next_id += 1
					joined.emit(_next_id - 1)
				else:
					connected = true
					joined.emit(1) # Notify client it can now submit its deployment choice.
			ENetConnection.EVENT_RECEIVE:
				_receive(peer, peer.get_packet())
			ENetConnection.EVENT_DISCONNECT:
				if host:
					var id: int = _peers.find_key(peer)
					_peers.erase(id)
					departed.emit(id)
				else:
					_close()
					lost.emit()
					return

func _exit_tree() -> void:
	_close()

func _close() -> void:
	if not _socket: return
	for peer in _socket.get_peers():
		peer.peer_disconnect_now()
	_socket.destroy()
	_socket = null
	_server = null
	_peers.clear()
	connected = false

func send_command(payload: Dictionary, reliable: bool = false) -> void:
	if connected and not host:
		_send(_server, payload, reliable)

func send_snapshot(id: int, payload: Dictionary, reliable: bool = false) -> void:
	if host and _peers.has(id):
		_send(_peers[id], payload, reliable)

func _send(peer: ENetPacketPeer, payload: Dictionary, reliable: bool) -> void:
	var data := var_to_bytes(payload)
	if data.size() > (MAX_STATE if host else MAX_COMMAND): return
	if host:
		var packet := PackedByteArray([0, 0, 0, 0])
		packet.encode_u32(0, data.size())
		packet.append_array(data.compress(FileAccess.COMPRESSION_ZSTD))
		data = packet
	# Separate reliable events from sequenced, droppable updates.
	peer.send(int(reliable), data, ENetPacketPeer.FLAG_RELIABLE if reliable else ENetPacketPeer.FLAG_UNRELIABLE_FRAGMENT)

func _receive(peer: ENetPacketPeer, data: PackedByteArray) -> void:
	if host:
		if data.size() > MAX_COMMAND: return
	else:
		if peer != _server or data.size() <= 4 or data.size() > MAX_STATE + 1024: return
		var size := data.decode_u32(0)
		if size < 8 or size > MAX_STATE: return
		data = data.slice(4).decompress(size, FileAccess.COMPRESSION_ZSTD)
		if data.size() != size: return
	if data.size() < 8 or data[0] != TYPE_DICTIONARY: return
	var payload = bytes_to_var(data)
	if not payload is Dictionary or not _plain(payload): return
	if host:
		command.emit(_peers.find_key(peer), payload)
	else:
		snapshot.emit(payload)

# bytes_to_var never instantiates serialized scripts; also exclude object ID wrappers.
func _plain(value: Variant) -> bool:
	if value is Dictionary:
		for key in value:
			if not _plain(key) or not _plain(value[key]): return false
	elif value is Array:
		for item in value:
			if not _plain(item): return false
	return typeof(value) not in [TYPE_OBJECT, TYPE_CALLABLE, TYPE_SIGNAL, TYPE_RID]