extends SceneTree

const LINK := "res://scripts/session_link.gd"
var failures := 0

func _initialize() -> void:
	call_deferred("run")

func check(label: String, ok: bool) -> void:
	print("PASS " if ok else "FAIL ", label)
	if not ok: failures += 1

func endpoint():
	var link = load(LINK).new()
	root.add_child(link)
	return link

func run() -> void:
	if not ResourceLoader.exists(LINK):
		check("session link exists", false)
		quit(1)
		return
	var server = endpoint()
	var ids := []
	var commands := []
	server.joined.connect(func(id): ids.append(id))
	server.command.connect(func(id, data): commands.append([id, data]))
	check("listen", server.start("") == OK and server.host and server.connected)
	var clients := []
	for i in 7:
		var client = endpoint()
		clients.append(client)
		check("join %d" % i, client.start("127.0.0.1") == OK and not client.host)
	for i in 120:
		await physics_frame
		if ids.size() == 7 and clients.all(func(c): return c.connected): break
	check("seven guests", ids.size() == 7 and clients.all(func(c): return c.connected))
	var intent := {"aim": Vector3(1, 2, 3)}
	clients[2].send_command(intent)
	for i in 60:
		await physics_frame
		if not commands.is_empty(): break
	check("intent tagged with joined ID", commands.size() == 1 and commands[0][0] in ids and commands[0][1] == intent)
	if commands.is_empty() or not server.has_method("send_snapshot"):
		check("snapshot transport available", false)
		quit(1)
		return
	var target: int = commands[0][0]
	var received := []
	for client in clients:
		client.snapshot.connect(func(data): received.append([client, data]))
	var state := {"actors": []}
	for i in 8:
		state.actors.append({"position": Vector3(i, -1, 4), "items": [[i, Crypto.new().generate_random_bytes(3200)]]})
	server.send_snapshot(target, state)
	server.send_snapshot(target, state, true)
	for i in 60:
		await physics_frame
		if received.size() >= 2: break
	check("large nested snapshots only reach sender", received == [[clients[2], state], [clients[2], state]])
	clients[2].send_command({"bad": [root]}, true)
	clients[2].send_command({"bad": "x".repeat(10000)}, true)
	clients[2].send_command(intent, true)
	for i in 60:
		await physics_frame
		if commands.size() >= 2: break
	check("reject objects and oversized intents before reliable intent", commands == [[target, intent], [target, intent]])
	if not server.has_signal("departed"):
		check("disconnect notifications available", false)
		quit(1)
		return
	var departures := []
	var losses := []
	server.departed.connect(func(id): departures.append(id))
	clients[0].lost.connect(func(): losses.append(true))
	clients[2].queue_free()
	for i in 60:
		await physics_frame
		if not departures.is_empty(): break
	check("departed ID", departures == [target])
	server.queue_free()
	for i in 60:
		await physics_frame
		if not losses.is_empty(): break
	check("host loss", losses == [true] and not clients[0].connected)
	print("Session link failures: ", failures)
	quit(int(failures > 0))
