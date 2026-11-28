# Godot Asset Store / Asset Library Listing Copy

Use the fields below when submitting **GodotRedis** to the **Godot Asset Store** or **Godot Asset Library**.

---

## Asset Name
```text
GodotRedis — Native Redis Client (GDExtension)
```

## Category
```text
Networking / Backend / Tools
```

## Compatibility
```text
Godot 4.2+ (4.2, 4.3, 4.4, 4.5, 4.6+)
```

## License
```text
MIT
```

---

## Asset Summary (Short Description)

```text
High-performance native Redis client GDExtension for Godot 4 powered by C++17 and statically linked hiredis. Designed for GDScript with async/await queries, thread-safe connection pooling, atomic MULTI/EXEC pipelines, real-time Pub/Sub signals, JSON & binary helpers, and zero external DLL dependencies.
```

---

## Detailed Description

```markdown
**GodotRedis** is a production-ready, native **GDExtension** Redis client built specifically for **Godot 4** and **GDScript**. Powered by **C++17**, official **`godot-cpp`**, and a statically linked **`hiredis` (v1.3.0)** core, it delivers microsecond-level latency with **zero external runtime DLLs or shared libraries** to deploy.

Whether you are building a Godot Dedicated Server, multiplayer matchmaking, real-time leaderboards, cross-server chat, or in-game caching, GodotRedis provides an intuitive, idiomatic GDScript API without blocking the main thread.

### Key Highlights
* **Zero External Runtime Dependencies:** `hiredis` is statically compiled into the GDExtension binary — just drop `addons/godot_redis` into your project and enable the plugin.
* **Non-Blocking Async API (`await`):** Run Redis commands off the main thread using `RedisFuture` (`await redis.get_value_async("key").completed`) with race-free main-thread signal marshaling — no frame drops or stutters.
* **Full Redis Data Structure Coverage:** First-class GDScript methods for **Strings**, **Counters (`INCR`/`DECR`)**, **TTL/Expire**, **Hashes**, **Lists**, **Sets**, **Sorted Sets** (Leaderboards), and **Pub/Sub** — plus a binary-safe `command()` / `command_async()` escape hatch for **any** Redis or module command (Streams, Lua `EVAL`, RedisJSON, RediSearch, etc.).
* **100% Binary-Safe & Godot-Friendly Helpers:** Built-in `set_json()` / `get_json()` for Dictionaries and Arrays, plus binary-safe `set_bytes()` / `get_bytes()` so you can persist `var_to_bytes()` Godot types (`Vector3`, `Transform3D`, `Color`, compressed buffers) with embedded NUL bytes safely intact.
* **Pipelines & Atomic `MULTI`/`EXEC` Transactions:** Use `RedisPipeline` to send dozens of commands in a single network round-trip, optionally wrapped in an atomic `MULTI`/`EXEC` transaction (sync or async).
* **Thread-Safe Connection Pooling (`RedisPool`):** Manage bounded concurrent connections for headless multiplayer servers with `warmup()`, `acquire()` / `release()`, and parallel multi-threaded `execute_async()`.
* **Real-Time Threaded Pub/Sub (`RedisSubscriber`):** Dedicated background listener thread supporting `SUBSCRIBE` and `PSUBSCRIBE` patterns that emits safe Godot signals (`message_received`, `pmessage_received`, `subscribed`, `disconnected`) directly onto the main thread.
* **Resilient Connections:** Supports `redis://` URLs, Redis 6+ ACL username/password auth, database selection, configurable timeouts, automatic reconnection (`auto_reconnect`), Windows Winsock lifecycle management, and optional TLS/SSL (`rediss://`) via `-DGODOT_REDIS_ENABLE_SSL=ON`.

### Included Classes
1. `RedisClient` — Primary synchronous & asynchronous Redis client.
2. `RedisResult` — Structured reply wrapper (`ok`, `is_nil()`, `as_string()`, `as_int()`, `as_float()`, `as_bool()`, `as_array()`, `as_dict()`, `as_bytes()`).
3. `RedisFuture` — Awaitable async handle emitting `completed(result: RedisResult)`.
4. `RedisPipeline` — Command batching and atomic `MULTI`/`EXEC` transactions.
5. `RedisPool` — Thread-safe connection pool with parallel async execution.
6. `RedisSubscriber` — Dedicated background Pub/Sub subscriber with Godot signals.

### Quick GDScript Example
```gdscript
var redis := RedisClient.new()
if redis.connect_to_host("127.0.0.1", 6379):
	# Save JSON with 5-minute TTL
	redis.set_json("player:42", { "name": "Hero", "gold": 500 }, 300)

	# Non-blocking async read
	var res: RedisResult = await redis.get_value_async("player:42").completed
	if res.ok and not res.is_nil():
		print("Loaded: ", res.as_string())

	# Leaderboard query
	redis.zadd("lb:season1", 2400.0, "Hero")
	var top: RedisResult = await redis.zrevrange_async("lb:season1", 0, 9, true).completed
	print("Top players: ", top.as_dict())
```

### Supported Platforms
* **Windows** (`x86_64`, `arm64`)
* **Linux** (`x86_64`, `arm64`)
* **macOS** (Universal `arm64` + `x86_64`)
* **Android** (`arm64` — source build supported)

### Demo, Tests & Documentation
Includes a runnable Godot 4 demo project featuring **Leaderboard**, **Player Cache / Binary Checkpoint / Atomic Gold Transfer**, **Real-Time Pub/Sub Chat**, a **12-part Integration Test Suite**, and full **English & Turkish** documentation (`README.md`, `docs/TUTORIAL.md`, `docs/API_REFERENCE.md`, `docs/ARCHITECTURE.md`).

> **Security Note:** For production multiplayer games, connect to Redis from your **Godot Dedicated Server**, not directly from shipped client builds.
```

---

## Tags / Keywords

```text
redis, gdextension, database, networking, multiplayer, backend, dedicated-server, cache, pubsub, leaderboard, async, connection-pool, hiredis, cpp, gdscript, key-value, nosql, real-time, transactions, pipeline
```

### Compact Tag List (if Store limits to 5–8 tags)
```text
redis, gdextension, database, networking, multiplayer, backend, cache, pubsub
```
