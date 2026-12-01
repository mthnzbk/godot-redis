<p align="center">
  <img src="icon.png" alt="GodotRedis Logo" width="320" />
</p>

# GodotRedis — Native Redis GDExtension for Godot 4

> 🌐 **English** | [Türkçe](READMETR.md)

**GodotRedis** is a high-performance, low-latency native **GDExtension** plugin that brings full Redis support to **Godot 4 (4.2+)** projects directly from **GDScript**.

It is built with **C++17**, official **`godot-cpp`** bindings, and the statically linked official **`hiredis`** C client library.

---

## Why This Architecture? (C++17 + `godot-cpp` + Static `hiredis`)

| Criteria | Pure GDScript Client | **GodotRedis (C++17 + `hiredis`)** |
| :--- | :--- | :--- |
| **Performance & Latency** | Interpreted GDScript TCP parsing overhead | Native C/C++ RESP2/RESP3 parser |
| **External Dependencies (DLL/SO)** | None | **None** (`hiredis` is statically linked into a single binary) |
| **Binary Safety** | Requires manual buffer handling | **100% binary-safe** (`PackedByteArray`, embedded NUL byte safe) |
| **Main-Thread Blocking** | Synchronous calls cause frame drops | Background worker thread with **`await`-ready Async API** |
| **Pub/Sub** | Manual socket polling in `_process` | Dedicated listener thread + **Godot signals** |
| **Connection Pooling** | Must be built manually | Built-in thread-safe **`RedisPool`** |
| **Pipeline & Transactions** | Limited | Single round-trip **`RedisPipeline` + `MULTI/EXEC`** |

---

## Key Features

* **6 GDScript-Ready Classes:**
  * `RedisClient` — Full-featured synchronous and asynchronous Redis client with auto-reconnect (`auto_reconnect`), URL connections (`redis://` / `rediss://`), Redis 6+ ACL auth, and built-in JSON & Binary helpers.
  * `RedisResult` — Type-safe reply wrapper (`ok`, `is_nil()`, `as_string()`, `as_int()`, `as_float()`, `as_bool()`, `as_array()`, `as_dict()`, `as_bytes()`).
  * `RedisFuture` — Race-free awaitable async handle (`await future.completed`) marshaled onto Godot's main thread.
  * `RedisPipeline` — Batch multiple commands in a single network round-trip with optional atomic `MULTI/EXEC` transactions.
  * `RedisPool` — Thread-safe bounded connection pool for dedicated servers and multiplayer backends with parallel `execute_async()`.
  * `RedisSubscriber` — Real-time Pub/Sub client running on a dedicated background thread, emitting Godot signals (`message_received`, `pmessage_received`, `subscribed`, `disconnected`) safely on the main thread.
* **Complete Redis Data Structure Support:** Strings, Numeric Counters (`INCR`/`DECR`), TTL/Expire, Hashes, Lists, Sets, Sorted Sets (Leaderboards), Pub/Sub, plus a generic binary-safe `command([...])` escape hatch for **any** Redis or module command (Streams, Lua `EVAL`, RedisJSON, RediSearch, etc.).
* **Cross-Platform:** Windows (`x86_64`), Linux (`x86_64`), and macOS (Universal `arm64`/`x86_64`). Automatically manages `WSAStartup` / `WSACleanup` and uses release MSVC runtime (`/MD`) on Windows for zero missing debug-DLL errors.
* **Optional TLS/SSL:** Compile with `-DGODOT_REDIS_ENABLE_SSL=ON` for `rediss://` support via `hiredis_ssl` + OpenSSL.

---

## Quick Start (GDScript)

```gdscript
extends Node

var redis: RedisClient

func _ready() -> void:
	redis = RedisClient.new()
	if not redis.connect_to_host("127.0.0.1", 6379):
		push_error("Redis connection failed: " + redis.get_last_error())
		return

	# 1. Basic Key-Value with TTL (60 seconds)
	redis.set_value("server:motd", "Welcome to the server!", 60)
	var motd: RedisResult = redis.get_value("server:motd")
	if motd.ok and not motd.is_nil():
		print("MOTD: ", motd.as_string())

	# 2. Save / Load JSON objects
	redis.set_json("player:101", { "name": "Kaan", "level": 12, "gold": 850 }, 300)
	var player: Dictionary = redis.get_json("player:101", {})
	print("Player: ", player)

	# 3. Non-blocking async read without freezing the main thread (await)
	var res: RedisResult = await redis.get_value_async("server:motd").completed
	print("Async read: ", res.as_string())

	# 4. Leaderboard (Sorted Set)
	redis.zadd("leaderboard:global", 1500.0, "Kaan")
	redis.zadd("leaderboard:global", 2300.0, "Elif")
	var top: RedisResult = await redis.zrevrange_async("leaderboard:global", 0, 9, true).completed
	print("Top players: ", top.as_dict())

func _exit_tree() -> void:
	if redis:
		redis.disconnect_from_host()
```

---

## Building from Source

### Requirements
* **CMake 3.22+** (recommended) or **SCons 4+**
* **C++17 compatible compiler:**
  * Windows: Visual Studio 2022+ (MSVC) or MinGW-w64
  * Linux: GCC 10+ or Clang 12+
  * macOS: Xcode Command Line Tools
* **Python 3.8+** (required by `godot-cpp` binding generation)
* **Git** (for automatic `FetchContent` retrieval of `godot-cpp` and `hiredis`)

### Option A: One-Command CMake Build (Recommended)

`CMakeLists.txt` automatically downloads `godot-cpp` and `hiredis` via `FetchContent` if `thirdparty/` is not present, statically links `hiredis`, and copies the compiled library into both `addons/godot_redis/bin/` and `demo/addons/godot_redis/bin/`.

#### Windows (Visual Studio / MSVC)
```powershell
cmake -B build -S . -DCMAKE_BUILD_TYPE=Debug -DGODOTCPP_TARGET=template_debug
cmake --build build --config Debug --parallel
```
For Release (export) builds:
```powershell
cmake -B build-release -S . -DCMAKE_BUILD_TYPE=Release -DGODOTCPP_TARGET=template_release
cmake --build build-release --config Release --parallel
```

#### Windows / Linux / macOS (CMake Presets + Ninja)
```bash
# Windows
cmake --preset windows-debug && cmake --build --preset windows-debug
cmake --preset windows-release && cmake --build --preset windows-release

# Linux
cmake --preset linux-debug && cmake --build --preset linux-debug
cmake --preset linux-release && cmake --build --preset linux-release

# macOS (Universal arm64 + x86_64)
cmake --preset macos-debug && cmake --build --preset macos-debug
cmake --preset macos-release && cmake --build --preset macos-release
```

#### Custom Godot Branch or TLS/SSL Support
```bash
# Select godot-cpp 4.4 / 4.5 branch and enable TLS/SSL (requires OpenSSL dev libraries)
cmake -B build -S . \
  -DGODOT_CPP_BRANCH=4.4 \
  -DGODOT_REDIS_ENABLE_SSL=ON \
  -DGODOTCPP_TARGET=template_debug
cmake --build build --parallel
```

### Option B: SCons Build (Alternative)

```bash
git clone -b 4.3 https://github.com/godotengine/godot-cpp.git thirdparty/godot-cpp
git clone -b v1.3.0 https://github.com/redis/hiredis.git thirdparty/hiredis

scons platform=windows target=template_debug
scons platform=windows target=template_release
```

---

## Installation in Your Godot Project

1. Download the prebuilt release zip from [GitHub Releases](https://github.com/mthnzbk/godot-redis/releases) (or build from source) and copy `addons/godot_redis/` into your Godot 4 project at `res://addons/godot_redis/`.
2. Open (or reload) Godot Editor and go to **Project → Project Settings → Plugins → GodotRedis → Enable**.
3. `RedisClient`, `RedisPool`, `RedisSubscriber`, `RedisPipeline`, `RedisResult`, and `RedisFuture` are immediately available in GDScript with full autocomplete.

---

## Project Structure

```text
GodotRedis/
├── CMakeLists.txt                     # Primary CMake build config (FetchContent + static hiredis)
├── CMakePresets.json                  # Ready-to-use Windows / Linux / macOS presets
├── SConstruct                         # Optional SCons build script
├── README.md                          # English README
├── READMETR.md                        # Turkish README
├── src/                               # C++17 GDExtension source code
│   ├── register_types.{h,cpp}         # GDExtension entry point + Windows Winsock initializer
│   ├── redis_utils.{h,cpp}            # URL parser, binary argv buffer, RESP2/RESP3 converter
│   ├── redis_result.{h,cpp}           # RedisResult class
│   ├── redis_future.{h,cpp}           # Awaitable RedisFuture class
│   ├── redis_pipeline.{h,cpp}         # RedisPipeline (Batch & MULTI/EXEC)
│   ├── redis_client.{h,cpp}           # RedisClient (Sync + Async core client)
│   ├── redis_pool.{h,cpp}             # RedisPool (Thread-safe connection pool)
│   └── redis_subscriber.{h,cpp}       # RedisSubscriber (Threaded Pub/Sub listener)
├── addons/godot_redis/                # Ready-to-drop Godot 4 addon folder
│   ├── godot_redis.gdextension        # Cross-platform GDExtension manifest
│   ├── plugin.cfg                     # Editor plugin metadata
│   └── plugin.gd                      # Editor plugin script
├── demo/                              # Runnable Godot 4 GDScript demo & integration test suite
│   ├── scenes/main.tscn
│   └── scripts/
│       ├── main.gd                    # Interactive demo & test runner UI
│       ├── example_leaderboard.gd     # Sorted Sets leaderboard example
│       ├── example_player_cache.gd    # JSON + Binary Checkpoint + MULTI/EXEC example
│       ├── example_chat_pubsub.gd     # Real-time Pub/Sub chat room example
│       └── test_suite.gd              # 12-part end-to-end integration test suite
├── docs/                              # Detailed documentation
│   ├── TUTORIAL.md                    # Step-by-step GDScript tutorial (English)
│   ├── TUTORIALTR.md                  # Step-by-step GDScript tutorial (Turkish)
│   ├── API_REFERENCE.md               # Complete API reference for all 6 classes
│   ├── ARCHITECTURE.md                # Internal architecture, thread & memory safety
│   └── GODOT_STORE.md                 # Godot Asset Store summary, description & tags
└── .github/workflows/build.yml        # Automated Windows, Linux & macOS CI + release packaging
```

---

## Documentation

* **[Step-by-Step GDScript Tutorial (TUTORIAL.md)](docs/TUTORIAL.md)** ([Türkçe](docs/TUTORIALTR.md)) — From local setup to production: player cache, leaderboards, real-time Pub/Sub chat, async `await`, pipelines, connection pooling, distributed locks, and security best practices.
* **[Full API Reference (API_REFERENCE.md)](docs/API_REFERENCE.md)** — Complete listing of all classes, methods, properties, enums, and signals.
* **[Architecture & Design Guide (ARCHITECTURE.md)](docs/ARCHITECTURE.md)** — Thread safety model, binary-safe buffer design, and Windows/POSIX internals.
* **[Godot Asset Store Listing (GODOT_STORE.md)](docs/GODOT_STORE.md)** — Ready-to-publish English summary, detailed description, and tags.

---

## License

This project is licensed under the **MIT License** — see the [LICENSE](LICENSE) file for details. (`hiredis` is BSD-3-Clause; `godot-cpp` is MIT.)
