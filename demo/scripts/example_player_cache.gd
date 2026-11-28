class_name PlayerCacheExample
extends RefCounted

## Oyuncu profili cache (JSON), binary Godot Variant (Vector3 vb.) ve
## MULTI/EXEC atomik islem ornegi.

var _redis: RedisClient


func _init(redis: RedisClient) -> void:
	_redis = redis


func save_profile(player_id: String, profile: Dictionary, ttl_seconds: int = 600) -> bool:
	var key := "player:%s:profile" % player_id
	var res: RedisResult = _redis.set_json(key, profile, ttl_seconds)
	return res.ok


func load_profile(player_id: String) -> Dictionary:
	var key := "player:%s:profile" % player_id
	var data: Variant = _redis.get_json(key, {})
	return data if data is Dictionary else {}


func save_checkpoint_binary(player_id: String, state: Variant, ttl_seconds: int = 600) -> bool:
	# Godot'un Vector2/Vector3/Transform3D gibi yerel tiplerini kayipsiz saklar
	var key := "player:%s:checkpoint" % player_id
	var bytes: PackedByteArray = var_to_bytes(state)
	var res: RedisResult = _redis.set_bytes(key, bytes, ttl_seconds)
	return res.ok


func load_checkpoint_binary(player_id: String) -> Variant:
	var key := "player:%s:checkpoint" % player_id
	var bytes: PackedByteArray = _redis.get_bytes(key)
	if bytes.is_empty():
		return null
	return bytes_to_var(bytes)


func transfer_gold_atomic(from_player: String, to_player: String, amount: int) -> bool:
	# MULTI/EXEC transaction ile tek seferde atomik bakiye guncelleme
	var pipe: RedisPipeline = _redis.create_pipeline(true)
	pipe.hset("wallet:" + from_player, "last_tx", str(Time.get_unix_time_from_system()))
	pipe.add_command(["HINCRBY", "wallet:" + from_player, "gold", -amount])
	pipe.add_command(["HINCRBY", "wallet:" + to_player, "gold", amount])

	var results: Array = pipe.execute()
	if results.is_empty():
		return false
	for r in results:
		if r is RedisResult and r.has_error():
			return false
	return true
