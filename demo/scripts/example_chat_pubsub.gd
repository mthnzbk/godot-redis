class_name ChatPubSubExample
extends RefCounted

## RedisSubscriber (arka plan dinleyici) + RedisClient (yayinci) ile
## gercek zamanli oyun ici sohbet / bildirim sistemi ornegi.

signal chat_message_received(room: String, sender: String, text: String)

var _publisher: RedisClient
var _subscriber: RedisSubscriber


func start(host: String = "127.0.0.1", port: int = 6379, password: String = "", db: int = 0) -> bool:
	stop()

	_publisher = RedisClient.new()
	if not _publisher.connect_to_host(host, port, password, db):
		push_error("Chat publisher baglanamadi: " + _publisher.get_last_error())
		return false

	_subscriber = RedisSubscriber.new()
	_subscriber.pmessage_received.connect(_on_pmessage)
	_subscriber.error_occurred.connect(func(err: String): push_error("Subscriber hata: " + err))

	if not _subscriber.connect_to_host(host, port, password, db):
		push_error("Chat subscriber baglanamadi: " + _subscriber.get_last_error())
		return false

	return true


func join_room(room_name: String) -> void:
	if _subscriber:
		_subscriber.psubscribe("chat:room:" + room_name)


func leave_room(room_name: String) -> void:
	if _subscriber:
		_subscriber.punsubscribe("chat:room:" + room_name)


func send_message_async(room_name: String, sender: String, text: String) -> int:
	if not _publisher:
		return 0
	var payload := JSON.stringify({
		"sender": sender,
		"text": text,
		"ts": Time.get_unix_time_from_system()
	})
	var res: RedisResult = await _publisher.publish_async("chat:room:" + room_name, payload).completed
	return res.as_int(0) if res.ok else 0


func stop() -> void:
	if _subscriber:
		_subscriber.disconnect_from_host()
		_subscriber = null
	if _publisher:
		_publisher.disconnect_from_host()
		_publisher = null


func _on_pmessage(_pattern: String, channel: String, message: String, _raw: PackedByteArray) -> void:
	var room := channel.trim_prefix("chat:room:")
	var parsed: Variant = JSON.parse_string(message)
	if parsed is Dictionary:
		chat_message_received.emit(room, str(parsed.get("sender", "?")), str(parsed.get("text", "")))
	else:
		chat_message_received.emit(room, "raw", message)
