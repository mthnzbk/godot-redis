class_name RedisTestSuite
extends RefCounted

## GodotRedis GDExtension kapsamli entegrasyon test paketi.

var _passed: int = 0
var _failed: int = 0
var _logs: Array[String] = []


func _assert(condition: bool, name: String) -> void:
	if condition:
		_passed += 1
		_logs.append("  [color=green][PASS][/color] " + name)
	else:
		_failed += 1
		_logs.append("  [color=red][FAIL][/color] " + name)


func run_all(host: String = "127.0.0.1", port: int = 6379, password: String = "", db: int = 0) -> Dictionary:
	_passed = 0
	_failed = 0
	_logs.clear()

	var client := RedisClient.new()
	var connected := client.connect_to_host(host, port, password, db)
	_assert(connected, "connect_to_host")
	if not connected:
		return { "passed": _passed, "failed": _failed, "logs": _logs }

	var prefix := "godot_redis_test:%d:" % Time.get_ticks_msec()

	# 1. PING
	var ping_res := client.ping("hello")
	_assert(ping_res.ok and ping_res.as_string() == "hello", "PING echo")

	# 2. Strings + TTL + INCR/DECR
	_assert(client.set_value(prefix + "str", "Merhaba Dünya 🚀", 30).ok, "SET UTF-8 string with TTL")
	_assert(client.get_value(prefix + "str").as_string() == "Merhaba Dünya 🚀", "GET UTF-8 string")
	_assert(client.ttl(prefix + "str").as_int() > 0, "TTL > 0")
	_assert(client.incr(prefix + "counter").as_int() == 1, "INCR -> 1")
	_assert(client.incr_by(prefix + "counter", 9).as_int() == 10, "INCRBY 9 -> 10")
	_assert(client.decr_by(prefix + "counter", 4).as_int() == 6, "DECRBY 4 -> 6")

	# 3. Binary safety (with embedded null bytes!)
	var raw_in := PackedByteArray([0, 1, 2, 0, 255, 128, 0, 42])
	_assert(client.set_bytes(prefix + "bin", raw_in, 30).ok, "SET binary with NUL bytes")
	var raw_out := client.get_bytes(prefix + "bin")
	_assert(raw_out == raw_in, "GET binary exact round-trip")

	# 4. JSON helpers
	var obj := { "name": "Hero", "hp": 100, "tags": ["warrior", "vip"] }
	_assert(client.set_json(prefix + "json", obj, 30).ok, "set_json")
	var obj_out: Variant = client.get_json(prefix + "json")
	_assert(obj_out is Dictionary and obj_out["name"] == "Hero" and int(obj_out["hp"]) == 100, "get_json")

	# 5. Hashes
	_assert(client.hset_dict(prefix + "hash", { "hp": "100", "mp": "50" }).ok, "hset_dict")
	_assert(client.hincrby(prefix + "hash", "hp", 25).as_int() == 125, "hincrby -> 125")
	var hdict := client.hgetall(prefix + "hash").as_dict()
	_assert(hdict.get("hp") == "125" and hdict.get("mp") == "50", "hgetall as_dict")

	# 6. Lists
	client.rpush(prefix + "list", "a")
	client.rpush(prefix + "list", "b")
	client.lpush(prefix + "list", "start")
	var lrange := client.lrange(prefix + "list", 0, -1).as_array()
	_assert(lrange == ["start", "a", "b"], "LPUSH/RPUSH/LRANGE")

	# 7. Sets
	client.sadd(prefix + "set", "sword")
	client.sadd(prefix + "set", "shield")
	_assert(client.sismember(prefix + "set", "sword"), "SISMEMBER true")
	_assert(client.scard(prefix + "set").as_int() == 2, "SCARD == 2")

	# 8. Sorted Sets
	client.zadd(prefix + "zset", 100.0, "alice")
	client.zadd(prefix + "zset", 250.0, "bob")
	client.zadd(prefix + "zset", 175.0, "charlie")
	var top := client.zrevrange(prefix + "zset", 0, 0).as_array()
	_assert(top.size() == 1 and top[0] == "bob", "ZREVRANGE top scorer")

	# 9. Pipeline & MULTI/EXEC Transaction
	var pipe := client.create_pipeline(true)
	pipe.set_value(prefix + "tx1", "ok")
	pipe.incr_by(prefix + "tx_num", 5)
	pipe.incr_by(prefix + "tx_num", 7)
	var pipe_res := pipe.execute()
	_assert(pipe_res.size() == 3 and pipe_res[2].as_int() == 12, "MULTI/EXEC pipeline")

	# 10. Async await (RedisFuture)
	var f_set: RedisResult = await client.set_value_async(prefix + "async_k", "async_val", 30).completed
	var f_get: RedisResult = await client.get_value_async(prefix + "async_k").completed
	_assert(f_set.ok and f_get.ok and f_get.as_string() == "async_val", "Async SET/GET await")

	# 11. Connection Pool (sync + parallel async)
	var pool := RedisPool.new()
	pool.configure(host, port, password, db, 4)
	_assert(pool.warmup(2) == 2, "RedisPool warmup(2)")
	var pool_res := pool.execute(["PING"])
	_assert(pool_res.ok and pool_res.as_string() == "PONG", "RedisPool execute")
	var pool_async_res: RedisResult = await pool.execute_async(["GET", prefix + "async_k"]).completed
	_assert(pool_async_res.ok and pool_async_res.as_string() == "async_val", "RedisPool execute_async")
	pool.close_all()

	# 12. Pub/Sub
	var sub := RedisSubscriber.new()
	var received := { "msg": "" }
	sub.message_received.connect(func(_ch: String, msg: String, _raw: PackedByteArray):
		received["msg"] = msg
	)
	if sub.connect_to_host(host, port, password, db):
		sub.subscribe(prefix + "chan")
		# Wait briefly for subscription to register and message to arrive
		var wait_loops := 0
		await Engine.get_main_loop().create_timer(0.15).timeout
		client.publish(prefix + "chan", "ping_pubsub")
		while received["msg"] == "" and wait_loops < 20:
			await Engine.get_main_loop().create_timer(0.05).timeout
			wait_loops += 1
		sub.disconnect_from_host()
	_assert(received["msg"] == "ping_pubsub", "RedisSubscriber Pub/Sub delivery")

	# Cleanup test keys
	client.del_keys(PackedStringArray([
		prefix + "str", prefix + "counter", prefix + "bin", prefix + "json",
		prefix + "hash", prefix + "list", prefix + "set", prefix + "zset",
		prefix + "tx1", prefix + "tx_num", prefix + "async_k"
	]))
	client.disconnect_from_host()

	return { "passed": _passed, "failed": _failed, "logs": _logs }
