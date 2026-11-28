# GodotRedis GDScript Tutorial (From Setup to Production)

> 🌐 **English** | [Türkçe](TUTORIALTR.md)

This step-by-step guide teaches you how to use the **GodotRedis** GDExtension plugin in **Godot 4** with **GDScript** — safely, idiomatically, and without dropping frames — using real-world game development scenarios.

---

## Table of Contents

1. [Setting Up Your Environment (Local Redis + Build)](#1-setting-up-your-environment)
2. [Connection Management & Autoload (Singleton) Pattern](#2-connection-management--autoload-pattern)
3. [Safe Reading & Error Handling with `RedisResult`](#3-safe-reading--error-handling-with-redisresult)
4. [Data Structures Guide (String, JSON, Binary, Hash, List, Set, Sorted Set)](#4-data-structures-guide)
5. [Non-Blocking Async Queries Without Frame Drops (`await` & `RedisFuture`)](#5-non-blocking-async-queries-without-frame-drops)
6. [Pipelines & Atomic Transactions (`MULTI` / `EXEC`)](#6-pipelines--atomic-transactions)
7. [High-Concurrency Connection Pooling with `RedisPool`](#7-high-concurrency-connection-pooling-with-redispool)
8. [Real-Time Pub/Sub with `RedisSubscriber` (Chat & Live Events)](#8-real-time-pubsub-with-redissubscriber)
9. [Advanced Redis Features with `command()` (Locks, Streams, Lua, Rate Limiting)](#9-advanced-redis-features-with-command)
10. [Production Architecture, Security & Troubleshooting](#10-production-architecture-security--troubleshooting)

---

## 1. Setting Up Your Environment

### 1.1. Starting a Local Redis Server

The fastest way to spin up Redis locally is Docker:

```bash
# Development server without password
docker run -d --name godot-redis -p 6379:6379 redis:7-alpine

# Password-protected test server (recommended)
docker run -d --name godot-redis-auth -p 6379:6379 redis:7-alpine redis-server --requirepass secretpass123
```

Without Docker:
* **Windows:** WSL2 (Ubuntu) via `sudo apt install redis-server && sudo service redis-server start`, or Memurai.
* **macOS:** `brew install redis && brew services start redis`
* **Linux:** `sudo apt install redis-server && sudo systemctl enable --now redis-server`

### 1.2. Building and Installing the Addon

From the `GodotRedis/` directory:

```powershell
cmake -B build -S . -DCMAKE_BUILD_TYPE=Debug -DGODOTCPP_TARGET=template_debug
cmake --build build --config Debug --parallel
```

After compiling (or after downloading a prebuilt zip from GitHub Releases), copy `addons/godot_redis/` into your Godot 4 project's `res://addons/godot_redis/` folder and enable **GodotRedis** under **Project → Project Settings → Plugins**.

> **Tip:** The CMake post-build step automatically syncs compiled binaries into `demo/addons/godot_redis/`. Open `demo/` in Godot 4, press `F5`, and click **Run Full Test Suite** to verify all 12 integration tests against your Redis instance.

---

## 2. Connection Management & Autoload Pattern

### 2.1. Connecting to Redis

```gdscript
var redis := RedisClient.new()

# Method 1: Explicit parameters
# connect_to_host(host, port, password, db, username, timeout_ms)
var ok := redis.connect_to_host("127.0.0.1", 6379, "secretpass123", 0, "", 3000)

# Method 2: Connection URL (supports Redis 6+ ACL username + password)
var ok_url := redis.connect_url("redis://game_user:secretpass123@127.0.0.1:6379/1", 3000)

# Method 3: TLS/SSL (when built with -DGODOT_REDIS_ENABLE_SSL=ON)
var ok_tls := redis.connect_url("rediss://default:token@redis.mygame.com:6380/0", 5000)

if not ok:
	push_error("Connection failed: " + redis.get_last_error())
```

### 2.2. Auto-Reconnect & Timeouts

```gdscript
redis.auto_reconnect = true        # Automatically reconnects & retries once on dropped connections (default: true)
redis.command_timeout_ms = 3000    # Max 3 seconds wait per command

redis.connected.connect(func(): print("Redis connected."))
redis.disconnected.connect(func(): print("Redis disconnected."))
redis.error_occurred.connect(func(msg: String): push_warning("Redis warning: " + msg))
```

### 2.3. Recommended Pattern: Autoload Singleton (`RedisManager.gd`)

Register `RedisManager` under **Project Settings → Globals → Autoload** so every scene or server module shares cleanly managed connections:

```gdscript
# res://autoload/redis_manager.gd
extends Node

var client: RedisClient
var pool: RedisPool

func _ready() -> void:
	var url: String = OS.get_environment("REDIS_URL")
	if url.is_empty():
		url = "redis://127.0.0.1:6379/0"

	client = RedisClient.new()
	if not client.connect_url(url, 5000):
		push_error("[RedisManager] Primary connection failed: " + client.get_last_error())

	pool = RedisPool.new()
	if pool.configure_url(url, 8, 5000):
		pool.warmup(2)

func _exit_tree() -> void:
	if pool:
		pool.close_all()
	if client:
		client.disconnect_from_host()
```

---

## 3. Safe Reading & Error Handling with `RedisResult`

Almost every `RedisClient` command returns a **`RedisResult`** object. In Redis, a missing key (`NIL`) is **not an error** — `res.ok` is `true` and `res.is_nil()` is `true`.

```gdscript
var res: RedisResult = redis.get_value("player:42:nickname")

if res.has_error():
	push_error("Redis command failed: " + res.error_message)
	return

if res.is_nil():
	print("Key does not exist (or has expired).")
	return

print("Nickname: ", res.as_string())
```

### Typed Helper Methods

Because Redis returns many values as bulk strings (e.g., numbers read via `GET`), `RedisResult` provides safe conversion helpers:

| Method | Description |
| :--- | :--- |
| `res.as_string("default")` | Returns value as `String`, or fallback on `NIL`/error. |
| `res.as_int(0)` | Parses integers safely (including numeric strings like `"42"`). |
| `res.as_float(0.0)` | Parses floating-point values (e.g., `ZSCORE`, `INCRBYFLOAT`). |
| `res.as_bool(false)` | Interprets `"1"`, `"true"`, `"OK"`, or non-zero ints as `true`. |
| `res.as_array()` | Returns `Array` for `LRANGE`, `SMEMBERS`, `MGET`, `ZRANGE`, etc. |
| `res.as_dict()` | Returns `Dictionary` (automatically converts flat RESP2 `[k, v, ...]` arrays). |
| `res.as_bytes()` | Returns exact binary `PackedByteArray` untouched by UTF-8 conversion. |

---

## 4. Data Structures Guide

### 4.1. Strings, Counters & TTL

```gdscript
# Session token expiring in 10 minutes (600 seconds)
redis.set_value("session:abc123", "user_42", 600)

# Write only if key does not exist (SET ... NX EX)
var claimed := redis.set_nx("daily_reward:user_42", "1", 86400)
if claimed.is_nil():
	print("Daily reward was already claimed!")

# Atomic counters (no race conditions across servers)
var kills := redis.incr("stats:user_42:kills").as_int()
var xp := redis.incr_by("stats:user_42:xp", 250).as_int()
var rating := redis.incr_by_float("stats:user_42:elo", 12.5).as_float()

# Batch get/set in a single network request
redis.mset({ "cfg:drop_rate": "1.5", "cfg:event_active": "1" })
var vals: Array = redis.mget(PackedStringArray(["cfg:drop_rate", "cfg:event_active"])).as_array()
```

### 4.2. JSON Objects (Profiles, Inventory, Configs)

```gdscript
var inventory := {
	"slots": 20,
	"gold": 1450,
	"items": [
		{ "id": "sword_01", "durability": 88 },
		{ "id": "potion_hp", "count": 5 }
	]
}

# Serialize to JSON with 1-hour TTL
redis.set_json("player:42:inventory", inventory, 3600)

# Load back (returns {} if missing)
var loaded: Dictionary = redis.get_json("player:42:inventory", {})
print("Gold: ", loaded.get("gold", 0))
```

### 4.3. Binary Data & Native Godot Types (`Vector3`, `Transform3D`, `Color`)

JSON cannot directly preserve native Godot types like `Vector3` or `Basis`. Because `set_bytes` / `get_bytes` are 100% binary-safe, you can store Godot's `var_to_bytes()` output losslessly:

```gdscript
var save_state := {
	"position": Vector3(14.2, 3.0, -28.7),
	"rotation": Basis.IDENTITY,
	"tint": Color.CORNFLOWER_BLUE,
	"hp": 92.5
}

# Save binary snapshot
var packed: PackedByteArray = var_to_bytes(save_state)
redis.set_bytes("checkpoint:player_42", packed, 1800)

# Restore snapshot
var raw: PackedByteArray = redis.get_bytes("checkpoint:player_42")
if not raw.is_empty():
	var restored: Dictionary = bytes_to_var(raw)
	print("Restored Vector3: ", restored["position"])
```

> **Security Tip:** For untrusted client data, use `bytes_to_var(raw, false)` (disables object deserialization) or prefer JSON.

### 4.4. Hashes (Per-Field Atomic Player Stats)

Use Hashes to update individual fields without rewriting an entire JSON blob:

```gdscript
redis.hset_dict("player:42:stats", {
	"hp": 100,
	"mp": 60,
	"gold": 500,
	"guild": "Dragons"
})

# Atomically add 150 gold
var new_gold := redis.hincrby("player:42:stats", "gold", 150).as_int()

# Fetch all fields as a GDScript Dictionary
var stats: Dictionary = redis.hgetall("player:42:stats").as_dict()
print(stats) # {"hp": "100", "mp": "60", "gold": "650", "guild": "Dragons"}
```

### 4.5. Lists (Combat Logs, Job Queues, Recent Activity)

```gdscript
# Keep a capped ring-buffer of the latest 50 combat events
redis.lpush("combat:log:match_9", "PlayerA -> PlayerB (45 dmg)")
redis.ltrim("combat:log:match_9", 0, 49)

var recent: Array = redis.lrange("combat:log:match_9", 0, 9).as_array()
```

### 4.6. Sets (Online Players, Achievements, Blocklists)

```gdscript
redis.sadd("online_players", "player_42")
redis.sadd("online_players", "player_99")

if redis.sismember("online_players", "player_42"):
	print("Player 42 is online! Total online: ", redis.scard("online_players").as_int())

redis.srem("online_players", "player_42")
```

### 4.7. Sorted Sets (Real-Time Leaderboards & Matchmaking)

```gdscript
# Submit scores
redis.zadd("lb:season1", 1200.0, "Alice")
redis.zadd("lb:season1", 2150.0, "Zoe")
redis.zadd("lb:season1", 1800.0, "Liam")

# Award bonus points
redis.zincrby("lb:season1", 500.0, "Alice") # 1700.0

# Fetch Top 10 with scores
var top10: Dictionary = redis.zrevrange("lb:season1", 0, 9, true).as_dict()
for player_name in top10:
	print(player_name, " -> ", top10[player_name])

# Fetch a player's 1-based rank
var rank_res := redis.zrevrank("lb:season1", "Alice")
if not rank_res.is_nil():
	print("Alice's rank: #", rank_res.as_int() + 1)
```

---

## 5. Non-Blocking Async Queries Without Frame Drops

Executing synchronous network I/O on Godot's main thread causes visible stutters whenever latency spikes (20–100 ms RTT).

**GodotRedis** executes every `*_async` call on a background worker thread and emits `RedisFuture.completed` back on Godot's main thread via `call_deferred`, making it completely safe to update UI nodes right after `await`:

```gdscript
func load_player_dashboard(player_id: String) -> void:
	# Main thread keeps rendering at 60+ FPS while Redis responds!
	var profile_res: RedisResult = await redis.get_value_async("player:%s:profile" % player_id).completed
	if profile_res.ok and not profile_res.is_nil():
		var profile: Dictionary = JSON.parse_string(profile_res.as_string())
		update_ui_profile(profile)

	var stats_res: RedisResult = await redis.hgetall_async("player:%s:stats" % player_id).completed
	if stats_res.ok:
		update_ui_stats(stats_res.as_dict())
```

### Running Any Command Asynchronously

```gdscript
var res: RedisResult = await redis.command_async(["ZCOUNT", "lb:season1", "1000", "2000"]).completed
print("Players between 1000-2000 points: ", res.as_int())
```

---

## 6. Pipelines & Atomic Transactions

Calling 10 individual commands incurs 10 network round-trips (`10 × RTT`). **`RedisPipeline`** flushes all queued commands in a single TCP write and reads all replies back together.

### 6.1. Standard Batch Pipeline

```gdscript
var pipe: RedisPipeline = redis.create_pipeline(false)
pipe.set_value("match:1:map", "desert_arena", 3600)
pipe.sadd("match:1:players", "p_1")
pipe.sadd("match:1:players", "p_2")
pipe.incr("stats:total_matches")

# Send in one round-trip (or use pipe.execute_async() for non-blocking execution)
var results: Array = pipe.execute()
for r in results:
	if r.has_error():
		push_error("Pipeline error: " + r.error_message)
```

### 6.2. Atomic Transactions (`MULTI` / `EXEC`)

For in-game economies (gold transfers, marketplace purchases, crafting), pass `true` to wrap the batch in `MULTI` / `EXEC`:

```gdscript
func buy_item_atomic(player_id: String, item_id: String, price: int) -> bool:
	var pipe := redis.create_pipeline(true) # MULTI ... EXEC
	pipe.add_command(["HINCRBY", "wallet:" + player_id, "gold", -price])
	pipe.sadd("inventory:" + player_id, item_id)
	pipe.lpush("audit:" + player_id, "BUY:%s:-%d" % [item_id, price])

	var future_res: RedisResult = await pipe.execute_async().completed
	if not future_res.ok:
		return false

	for r in future_res.as_array():
		if r is RedisResult and r.has_error():
			return false
	return true
```

---

## 7. High-Concurrency Connection Pooling with `RedisPool`

A single `RedisClient` executes commands sequentially over one TCP socket. On a dedicated multiplayer Godot server handling hundreds of concurrent player actions, **`RedisPool`** manages multiple reusable connections and executes `execute_async()` queries in parallel:

```gdscript
var pool := RedisPool.new()
pool.configure("127.0.0.1", 6379, "", 0, 12) # Up to 12 concurrent connections
pool.warmup(4) # Pre-connect 4 sockets on startup

# Pattern A: One-shot automatic acquire -> execute -> release (Parallel Async!)
var res: RedisResult = await pool.execute_async(["GET", "player:42:profile"]).completed
print(res.as_string())

# Pattern B: Manual checkout for multi-command pipelines
var conn: RedisClient = pool.acquire(3000)
if conn != null:
	var pipe := conn.create_pipeline(true)
	pipe.incr("counter:a")
	pipe.incr("counter:b")
	pipe.execute()
	# IMPORTANT: Always return the connection to the pool!
	pool.release(conn)

print("Pool stats -> Active: %d, Idle: %d" % [pool.get_active_count(), pool.get_idle_count()])
```

---

## 8. Real-Time Pub/Sub with `RedisSubscriber`

By Redis protocol design, once a connection enters `SUBSCRIBE` mode it cannot run normal commands (`GET`/`SET`). **GodotRedis** isolates subscriptions inside `RedisSubscriber`:

* Listens on a dedicated background thread (0 FPS impact).
* Delivers messages on Godot's main thread via `message_received` and `pmessage_received` signals.
* Publish messages using any normal `RedisClient.publish()` or `publish_async()`.

```gdscript
extends Node

var subscriber: RedisSubscriber
var publisher: RedisClient

func _ready() -> void:
	publisher = RedisClient.new()
	publisher.connect_to_host("127.0.0.1", 6379)

	subscriber = RedisSubscriber.new()
	subscriber.subscribed.connect(func(ch: String, count: int):
		print("Subscribed to %s (total active: %d)" % [ch, count])
	)
	subscriber.message_received.connect(_on_redis_message)
	subscriber.pmessage_received.connect(_on_redis_pmessage)
	subscriber.disconnected.connect(func(reason: String):
		push_warning("Pub/Sub disconnected: " + reason)
	)

	if subscriber.connect_to_host("127.0.0.1", 6379):
		subscriber.subscribe("global:announcements")
		subscriber.psubscribe("chat:room:*")

func _on_redis_message(channel: String, message: String, _raw: PackedByteArray) -> void:
	print("[ANNOUNCEMENT - %s]: %s" % [channel, message])

func _on_redis_pmessage(_pattern: String, channel: String, message: String, _raw: PackedByteArray) -> void:
	var room_id := channel.trim_prefix("chat:room:")
	print("[CHAT #%s]: %s" % [room_id, message])

func send_room_chat(room_id: String, text: String) -> void:
	publisher.publish_async("chat:room:" + room_id, text)

func _exit_tree() -> void:
	if subscriber:
		subscriber.disconnect_from_host()
	if publisher:
		publisher.disconnect_from_host()
```

---

## 9. Advanced Redis Features with `command()`

`RedisClient.command(Array)` and `command_async(Array)` allow executing **any** Redis command or server module command.

### 9.1. Distributed Lock (Multi-Server Synchronization)

```gdscript
func acquire_lock(lock_key: String, token: String, ttl_ms: int = 5000) -> bool:
	var res := redis.command(["SET", lock_key, token, "NX", "PX", ttl_ms])
	return res.ok and not res.is_nil()

func release_lock_safe(lock_key: String, token: String) -> void:
	var lua := """
	if redis.call('GET', KEYS[1]) == ARGV[1] then
		return redis.call('DEL', KEYS[1])
	else
		return 0
	end
	"""
	redis.command(["EVAL", lua, 1, lock_key, token])
```

### 9.2. Rate Limiting (Anti-Spam / Flood Protection)

```gdscript
func is_rate_limited(player_id: String, max_requests: int = 10, window_sec: int = 60) -> bool:
	var key := "rl:chat:" + player_id
	var count := redis.incr(key).as_int()
	if count == 1:
		redis.expire(key, window_sec)
	return count > max_requests
```

### 9.3. Redis Streams (`XADD` / `XREVRANGE`)

```gdscript
redis.command(["XADD", "events:economy", "MAXLEN", "~", "1000", "*",
	"player", "p_42", "action", "trade", "amount", "500"])

var events := redis.command(["XREVRANGE", "events:economy", "+", "-", "COUNT", "5"])
print(events.as_array())
```

### 9.4. Safe Key Iteration with `SCAN` (Never Use `KEYS *` in Production)

```gdscript
func find_keys_safe(pattern: String) -> Array[String]:
	var found: Array[String] = []
	var cursor: int = 0
	while true:
		var res := redis.scan(cursor, pattern, 200)
		if not res.ok:
			break
		var arr := res.as_array()
		if arr.size() < 2:
			break
		cursor = int(arr[0])
		for k in arr[1]:
			found.append(str(k))
		if cursor == 0:
			break
	return found
```

---

## 10. Production Architecture, Security & Troubleshooting

### Golden Security Rule
* **Never connect to Redis directly from a shipped player client binary!** Embedded Redis credentials can be extracted by reverse engineering.
* **Recommended Architecture:** Run **GodotRedis** inside your **Godot Dedicated Server (Headless Server)**. Players connect to your game server over Godot `MultiplayerAPI`, WebSockets, or HTTPS, and your server talks to Redis over a private network.

### Key Naming Conventions
Use colon-separated namespaces (`:`):
* `player:<id>:profile`
* `player:<id>:inventory`
* `lb:season:<number>`
* `chat:room:<room_id>`
* `lock:guild:<guild_id>`

### Troubleshooting FAQ

| Issue | Likely Cause & Fix |
| :--- | :--- |
| `ClassDB.class_exists(&"RedisClient")` is `false` | The GDExtension binary for your OS/architecture is missing under `addons/godot_redis/bin/<platform>/`. Download the release zip or build with CMake. |
| `Connection refused` | Redis server is not running or only bound to localhost. Verify Docker or `redis-server`. |
| `NOAUTH Authentication required` | Redis requires a password. Pass it via `connect_to_host()` or `redis://:password@host:6379/0`. |
| `rediss://` fails with SSL not enabled | Default builds omit OpenSSL to keep zero external dependencies. Rebuild with `-DGODOT_REDIS_ENABLE_SSL=ON`. |
| Slight delay on game exit | Always call `disconnect_from_host()` / `pool.close_all()` in `_exit_tree()` so background threads join cleanly. |
