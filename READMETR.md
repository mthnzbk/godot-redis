<p align="center">
  <img src="icon.png" alt="GodotRedis Logo" width="320" />
</p>

# GodotRedis — Godot 4 İçin Native Redis GDExtension

> 🌐 [English](README.md) | **Türkçe**

**GodotRedis**, Godot 4 (4.2+) projelerinde **GDScript** üzerinden yüksek performanslı ve düşük gecikmeli Redis erişimi sağlayan native bir **GDExtension** eklentisidir.

C++17, resmi **`godot-cpp`** bağlayıcıları ve statik olarak gömülü resmi **`hiredis`** C istemcisi üzerine inşa edilmiştir.

---

## Neden Bu Mimari? (C++17 + `godot-cpp` + Statik `hiredis`)

| Kriter | Pure GDScript İstemci | **GodotRedis (C++17 + `hiredis`)** |
| :--- | :--- | :--- |
| **Performans & Gecikme** | Yorumlanan GDScript TCP ayrıştırma yükü | Native C/C++ RESP2/RESP3 ayrıştırıcı |
| **Ek Bağımlılık (DLL/SO)** | Yok | **Yok** (`hiredis` statik bağlanır; tek kütüphane dosyası) |
| **Binary Güvenliği** | Manuel buffer yönetimi gerektirir | `%100` binary-safe (`PackedByteArray`, NUL bayt destekli) |
| **Ana Thread Bloklama** | Senkron çağrılar kare hızını düşürür | Arka plan iş parçacığı ile **`await` destekli Async API** |
| **Pub/Sub** | `_process` içinde manuel soket yoklaması | Adanmış dinleyici thread + **Godot sinyalleri** |
| **Bağlantı Havuzu** | Manuel yazılmalı | Dahili thread-safe **`RedisPool`** |
| **Pipeline & Transaction** | Sınırlı | Tek gidiş-dönüş **`RedisPipeline` + `MULTI/EXEC`** |

---

## Temel Özellikler

* **6 GDScript Sınıfı:**
  * `RedisClient` — Tam kapsamlı senkron ve asenkron Redis istemcisi, otomatik yeniden bağlanma (`auto_reconnect`), URL bağlantısı (`redis://` / `rediss://`), ACL auth, JSON ve Binary yardımcı metotları.
  * `RedisResult` — Tip güvenli yanıt nesnesi (`ok`, `is_nil()`, `as_string()`, `as_int()`, `as_float()`, `as_bool()`, `as_array()`, `as_dict()`, `as_bytes()`).
  * `RedisFuture` — Arka plan sorguları için `await future.completed` ile beklenen asenkron sonuç nesnesi.
  * `RedisPipeline` — Komutları tek ağ paketinde toplu çalıştırma ve atomik `MULTI/EXEC` transaction desteği.
  * `RedisPool` — Çok oyunculu / adanmış sunucu (dedicated server) senaryoları için thread-safe bağlantı havuzu ve paralel `execute_async()`.
  * `RedisSubscriber` — Arka plan thread üzerinde çalışan, Godot ana thread'ine güvenli sinyal (`message_received`, `pmessage_received`) yayan gerçek zamanlı Pub/Sub istemcisi.
* **Tüm Redis Veri Yapıları:** Strings, Sayısal Sayaçlar (`INCR`/`DECR`), TTL/Expire, Hashes, Lists, Sets, Sorted Sets (Liderlik Tabloları), Pub/Sub ve herhangi bir Redis/modül komutu için genel `command([...])` metodu (Streams, Lua `EVAL`, RedisJSON, RediSearch vb.).
* **Çapraz Platform:** Windows (`x86_64`), Linux (`x86_64`) ve macOS (Universal `arm64`/`x86_64`). Windows'ta `WSAStartup` / `WSACleanup` otomatik yönetilir ve release MSVC runtime (`/MD`) ile eksik debug DLL hatası vermez.
* **Opsiyonel TLS/SSL:** `-DGODOT_REDIS_ENABLE_SSL=ON` ile `rediss://` (hiredis_ssl + OpenSSL) desteği.

---

## Hızlı Başlangıç (GDScript)

```gdscript
extends Node

var redis: RedisClient

func _ready() -> void:
	redis = RedisClient.new()
	if not redis.connect_to_host("127.0.0.1", 6379):
		push_error("Redis bağlantısı başarısız: " + redis.get_last_error())
		return

	# 1. Temel Key-Value ve TTL (60 saniye)
	redis.set_value("server:motd", "Sunucuya hoş geldiniz!", 60)
	var motd: RedisResult = redis.get_value("server:motd")
	if motd.ok and not motd.is_nil():
		print("MOTD: ", motd.as_string())

	# 2. JSON nesnesi kaydetme / okuma
	redis.set_json("player:101", { "name": "Kaan", "level": 12, "gold": 850 }, 300)
	var player: Dictionary = redis.get_json("player:101", {})
	print("Oyuncu: ", player)

	# 3. Ana thread'i bloklamadan asenkron okuma (await)
	var res: RedisResult = await redis.get_value_async("server:motd").completed
	print("Async okuma: ", res.as_string())

	# 4. Liderlik tablosu (Sorted Set)
	redis.zadd("leaderboard:global", 1500.0, "Kaan")
	redis.zadd("leaderboard:global", 2300.0, "Elif")
	var top: RedisResult = await redis.zrevrange_async("leaderboard:global", 0, 9, true).completed
	print("En iyi oyuncular: ", top.as_dict())

func _exit_tree() -> void:
	if redis:
		redis.disconnect_from_host()
```

---

## Derleme (Build)

### Gereksinimler
* **CMake 3.22+** (önerilen) veya **SCons 4+**
* **C++17 uyumlu derleyici:**
  * Windows: Visual Studio 2022+ (MSVC) veya MinGW-w64
  * Linux: GCC 10+ veya Clang 12+
  * macOS: Xcode Command Line Tools
* **Python 3.8+** (`godot-cpp` binding üretimi için)
* **Git** (`FetchContent` ile `godot-cpp` ve `hiredis` otomatik indirmesi için)

### Seçenek A: CMake ile Tek Komutta Derleme (Önerilen)

`CMakeLists.txt`, yerel `thirdparty/` klasörü yoksa `godot-cpp` ve `hiredis` bağımlılıklarını otomatik olarak indirir (`FetchContent`) ve derlenen çıktıyı hem `addons/godot_redis/bin/` hem de `demo/addons/godot_redis/bin/` klasörüne kopyalar.

#### Windows (Visual Studio / MSVC)
```powershell
cmake -B build -S . -DCMAKE_BUILD_TYPE=Debug -DGODOTCPP_TARGET=template_debug
cmake --build build --config Debug --parallel
```
Release (export) sürümü için:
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

#### Farklı Godot Sürümü veya TLS/SSL İle Derleme
```bash
# Godot 4.4 / 4.5 branch seçimi ve TLS/SSL aktif etme (OpenSSL kurulu olmalıdır)
cmake -B build -S . \
  -DGODOT_CPP_BRANCH=4.4 \
  -DGODOT_REDIS_ENABLE_SSL=ON \
  -DGODOTCPP_TARGET=template_debug
cmake --build build --parallel
```

### Seçenek B: SCons ile Derleme (Alternatif)

```bash
git clone -b 4.3 https://github.com/godotengine/godot-cpp.git thirdparty/godot-cpp
git clone -b v1.3.0 https://github.com/redis/hiredis.git thirdparty/hiredis

scons platform=windows target=template_debug
scons platform=windows target=template_release
```

---

## Godot Projesine Kurulum

1. Derleme sonrasında `addons/godot_redis/` klasörünü kendi Godot 4 projenizin `res://addons/godot_redis/` dizinine kopyalayın.
2. Godot Editor'ü açın (veya yeniden başlatın): **Project → Project Settings → Plugins → GodotRedis → Enable**.
3. GDScript içerisinde `RedisClient`, `RedisPool`, `RedisSubscriber`, `RedisPipeline`, `RedisResult` ve `RedisFuture` sınıfları otomatik tamamlama ile doğrudan kullanılabilir hale gelir.

---

## Proje Yapısı

```text
GodotRedis/
├── CMakeLists.txt                     # Ana CMake derleme yapılandırması (FetchContent + statik hiredis)
├── CMakePresets.json                  # Windows / Linux / macOS hazır derleme preset'leri
├── SConstruct                         # Alternatif SCons derleme betiği
├── src/                               # C++17 GDExtension kaynak kodları
│   ├── register_types.{h,cpp}         # GDExtension giriş noktası + Windows Winsock başlatıcı
│   ├── redis_utils.{h,cpp}            # URL ayrıştırıcı, binary argv buffer, RESP2/RESP3 çevirici
│   ├── redis_result.{h,cpp}           # RedisResult sınıfı
│   ├── redis_future.{h,cpp}           # Awaitable RedisFuture sınıfı
│   ├── redis_pipeline.{h,cpp}         # RedisPipeline (Batch & MULTI/EXEC)
│   ├── redis_client.{h,cpp}           # RedisClient (Sync + Async ana istemci)
│   ├── redis_pool.{h,cpp}             # RedisPool (Thread-safe bağlantı havuzu)
│   └── redis_subscriber.{h,cpp}       # RedisSubscriber (Thread'li Pub/Sub dinleyici)
├── addons/godot_redis/                # Godot projesine kopyalanacak hazır eklenti klasörü
│   ├── godot_redis.gdextension        # Çapraz platform kütüphane bildirim dosyası
│   ├── plugin.cfg                     # Eklenti meta verisi
│   └── plugin.gd                      # Editor eklenti betiği
├── demo/                              # Çalıştırılabilir Godot 4 GDScript örnekleri ve test paketi
│   ├── scenes/main.tscn
│   └── scripts/
│       ├── main.gd                    # İnteraktif demo ve test çalıştırıcı
│       ├── example_leaderboard.gd     # Sorted Sets liderlik tablosu örneği
│       ├── example_player_cache.gd    # JSON + Binary Checkpoint + MULTI/EXEC örneği
│       ├── example_chat_pubsub.gd     # Gerçek zamanlı Pub/Sub sohbet odası örneği
│       └── test_suite.gd              # 12 bölümlü entegrasyon test paketi
├── docs/                              # Detaylı dokümantasyon
│   ├── TUTORIAL.md                    # Adım adım kapsamlı GDScript eğitim rehberi
│   ├── API_REFERENCE.md               # Tüm sınıflar, metotlar ve sinyaller referansı
│   └── ARCHITECTURE.md                # İç mimari, thread güvenliği ve tasarım kararları
└── .github/workflows/build.yml        # Windows, Linux, macOS otomatik CI derleme akışı
```

---

## Dokümantasyon

* **[Adım Adım GDScript Eğitim Rehberi (TUTORIALTR.md)](docs/TUTORIALTR.md)** ([English](docs/TUTORIAL.md)) — Kurulumdan üretime kadar oyun içi cache, liderlik tablosu, sohbet/PubSub, pipeline, pool ve güvenlik pratikleri.
* **[Tam API Referansı (API_REFERENCE.md)](docs/API_REFERENCE.md)** — Tüm sınıfların, metotların, özelliklerin ve sinyallerin eksiksiz listesi.
* **[İç Mimari ve Tasarım Rehberi (ARCHITECTURE.md)](docs/ARCHITECTURE.md)** — Thread modeli, bellek/binary güvenliği ve performans tasarımı.
* **[Godot Asset Store Tanıtım Metni (GODOT_STORE.md)](docs/GODOT_STORE.md)** — İngilizce Asset Store özeti, detaylı açıklaması ve etiketleri.

---

## Lisans

Bu proje **MIT Lisansı** altında sunulmaktadır. Ayrıntılar için [LICENSE](LICENSE) dosyasına bakın. (`hiredis` BSD-3-Clause, `godot-cpp` MIT lisanslıdır.)
