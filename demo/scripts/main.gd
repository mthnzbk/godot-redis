extends Control

@export var redis_host: String = "127.0.0.1"
@export var redis_port: int = 6379
@export var redis_password: String = ""
@export var redis_db: int = 0

@onready var output: RichTextLabel = $MarginContainer/VBox/Output
@onready var btn_run_tests: Button = $MarginContainer/VBox/Buttons/BtnRunTests
@onready var btn_leaderboard: Button = $MarginContainer/VBox/Buttons/BtnLeaderboard
@onready var btn_player_cache: Button = $MarginContainer/VBox/Buttons/BtnPlayerCache
@onready var btn_pubsub: Button = $MarginContainer/VBox/Buttons/BtnPubSub

var _client: RedisClient
var _chat_demo: ChatPubSubExample


func _ready() -> void:
	btn_run_tests.pressed.connect(_on_run_tests)
	btn_leaderboard.pressed.connect(_on_demo_leaderboard)
	btn_player_cache.pressed.connect(_on_demo_player_cache)
	btn_pubsub.pressed.connect(_on_demo_pubsub)

	if not ClassDB.class_exists(&"RedisClient"):
		_log("[color=red]HATA:[/color] GodotRedis GDExtension yuklu degil! Once CMake/SCons ile derleyin.")
		return

	_client = RedisClient.new()
	_client.error_occurred.connect(func(msg: String): _log("[color=red][Redis Error][/color] %s" % msg))

	var ok: bool = _client.connect_to_host(redis_host, redis_port, redis_password, redis_db)
	if ok:
		var pong: RedisResult = _client.ping("Merhaba GodotRedis!")
		_log("[color=green]Redis baglantisi basarili![/color] PING -> %s" % pong.as_string())
	else:
		_log("[color=red]Redis'e baglanilamadi:[/color] %s" % _client.get_last_error())
		_log("Yerel Redis baslatmak icin: [code]docker run -p 6379:6379 redis:7-alpine[/code]")


func _exit_tree() -> void:
	if _chat_demo:
		_chat_demo.stop()
	if _client:
		_client.disconnect_from_host()


func _log(text: String) -> void:
	output.append_text(text + "\n")
	print(text)


func _on_run_tests() -> void:
	_log("\n=== Entegrasyon Test Paketi Basliyor ===")
	var suite := RedisTestSuite.new()
	var report: Dictionary = await suite.run_all(redis_host, redis_port, redis_password, redis_db)
	for line in report.get("logs", []):
		_log(line)
	_log("[b]Sonuc: %d gecti / %d kaldi[/b]" % [report.get("passed", 0), report.get("failed", 0)])


func _on_demo_leaderboard() -> void:
	if not _client or not _client.is_connected_to_server():
		_log("[color=orange]Once Redis sunucusuna baglanin.[/color]")
		return

	_log("\n=== Leaderboard (Sorted Set) Ornegi ===")
	var lb := LeaderboardExample.new(_client, "demo:leaderboard:season1")
	lb.reset()
	lb.submit_score("player:ahmet", 1250.0)
	lb.submit_score("player:zeynep", 2400.0)
	lb.submit_score("player:can", 1850.0)
	lb.add_bonus("player:ahmet", 750.0) # 2000.0

	var top_players: Array = await lb.get_top_players_async(5)
	for entry in top_players:
		_log("  #%d  %-16s -> %.0f puan" % [entry["rank"], entry["player_id"], entry["score"]])


func _on_demo_player_cache() -> void:
	if not _client or not _client.is_connected_to_server():
		_log("[color=orange]Once Redis sunucusuna baglanin.[/color]")
		return

	_log("\n=== Oyuncu Profil Cache & Transaction Ornegi ===")
	var cache := PlayerCacheExample.new(_client)
	var profile := {
		"id": "p_42",
		"username": "ShadowKnight",
		"level": 18,
		"gold": 4250,
		"inventory": ["iron_sword", "health_potion", "dragon_shield"]
	}
	cache.save_profile("p_42", profile, 300)
	var loaded: Dictionary = cache.load_profile("p_42")
	_log("  JSON Profil yuklendi: %s" % JSON.stringify(loaded))

	# Binary Godot Variant (Vector3, Transform vb. kayipsiz)
	var checkpoint := {
		"pos": Vector3(12.5, 4.0, -8.25),
		"hp": 95.5,
		"timestamp": Time.get_unix_time_from_system()
	}
	cache.save_checkpoint_binary("p_42", checkpoint, 300)
	var loaded_cp: Variant = cache.load_checkpoint_binary("p_42")
	_log("  Binary Checkpoint yuklendi: %s" % str(loaded_cp))

	# Atomik Altin Transferi (MULTI/EXEC)
	var transfer_ok: bool = cache.transfer_gold_atomic("p_42", "p_99", 250)
	_log("  Atomik altin transferi (250): %s" % str(transfer_ok))


func _on_demo_pubsub() -> void:
	if not _client or not _client.is_connected_to_server():
		_log("[color=orange]Once Redis sunucusuna baglanin.[/color]")
		return

	_log("\n=== Gercek Zamanli Pub/Sub Sohbet Ornegi ===")
	if _chat_demo:
		_chat_demo.stop()

	_chat_demo = ChatPubSubExample.new()
	_chat_demo.chat_message_received.connect(func(room: String, sender: String, text: String):
		_log("  [color=cyan][#%s][/color] [b]%s:[/b] %s" % [room, sender, text])
	)
	if _chat_demo.start(redis_host, redis_port, redis_password, redis_db):
		_chat_demo.join_room("lobby")
		# Aboneligin oturmasini kisa sure bekle ve ornek mesaj gonder
		await get_tree().create_timer(0.15).timeout
		await _chat_demo.send_message_async("lobby", "Sistem", "Odaya hos geldiniz!")
		await _chat_demo.send_message_async("lobby", "Oyuncu1", "Merhaba herkese, mac basliyor!")
