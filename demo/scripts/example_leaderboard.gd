class_name LeaderboardExample
extends RefCounted

## Redis Sorted Sets (ZSET) kullanarak gercek zamanli oyun liderlik tablosu ornegi.

var _redis: RedisClient
var _key: String


func _init(redis: RedisClient, leaderboard_key: String = "game:leaderboard") -> void:
	_redis = redis
	_key = leaderboard_key


func reset() -> void:
	_redis.del_key(_key)


func submit_score(player_id: String, score: float) -> bool:
	var res: RedisResult = _redis.zadd(_key, score, player_id)
	return res.ok


func add_bonus(player_id: String, bonus: float) -> float:
	var res: RedisResult = _redis.zincrby(_key, bonus, player_id)
	return res.as_float(0.0)


func get_player_rank(player_id: String) -> int:
	# 1-tabanli siralama dondurur; oyuncu yoksa -1
	var res: RedisResult = _redis.zrevrank(_key, player_id)
	if not res.ok or res.is_nil():
		return -1
	return res.as_int() + 1


func get_top_players_async(limit: int = 10) -> Array:
	var res: RedisResult = await _redis.zrevrange_async(_key, 0, limit - 1, true).completed
	var output: Array = []
	if not res.ok:
		return output

	var flat: Array = res.as_array()
	var rank: int = 1
	for i in range(0, flat.size() - 1, 2):
		output.append({
			"rank": rank,
			"player_id": str(flat[i]),
			"score": float(flat[i + 1])
		})
		rank += 1
	return output
