# GodotRedis GDScript Eğitim Rehberi (Kurulumdan Üretime)

> 🌐 [English](TUTORIAL.md) | **Türkçe**

Bu rehber, **GodotRedis** GDExtension eklentisini Godot 4 projelerinizde **GDScript** ile en verimli, güvenli ve kare hızını (FPS) düşürmeden nasıl kullanacağınızı gerçek oyun senaryoları üzerinden adım adım öğretir.

---

## İçindekiler

1. [Geliştirme Ortamını Hazırlama (Yerel Redis + Derleme)](#1-geliştirme-ortamını-hazırlama)
2. [Bağlantı Yönetimi ve Autoload (Singleton) Kurulumu](#2-bağlantı-yönetimi-ve-autoload-kurulumu)
3. [`RedisResult` ile Güvenli Okuma ve Hata Yönetimi](#3-redisresult-ile-güvenli-okuma-ve-hata-yönetimi)
4. [Veri Tipleri Rehberi (String, JSON, Binary, Hash, List, Set, Sorted Set)](#4-veri-tipleri-rehberi)
5. [FPS Düşürmeden Asenkron Sorgular (`await` & `RedisFuture`)](#5-fps-düşürmeden-asenkron-sorgular)
6. [Pipeline ve Atomik İşlemler (`MULTI` / `EXEC`)](#6-pipeline-ve-atomik-işlemler)
7. [`RedisPool` ile Yüksek Eşzamanlı Bağlantı Havuzu](#7-redispool-ile-bağlantı-havuzu)
8. [`RedisSubscriber` ile Gerçek Zamanlı Pub/Sub (Sohbet ve Bildirim)](#8-redissubscriber-ile-gerçek-zamanlı-pubsub)
9. [`command()` ile İleri Düzey Redis Özellikleri (Lock, Streams, Lua, Rate Limit)](#9-command-ile-ileri-düzey-redis-özellikleri)
10. [Üretim Mimarisi, Güvenlik ve Sorun Giderme](#10-üretim-mimarisi-güvenlik-ve-sorun-giderme)

---

## 1. Geliştirme Ortamını Hazırlama

### 1.1. Yerel Redis Sunucusu Başlatma

En kolay yöntem Docker kullanmaktır:

```bash
# Şifresiz geliştirme sunucusu
docker run -d --name godot-redis -p 6379:6379 redis:7-alpine

# Şifreli test sunucusu (önerilen)
docker run -d --name godot-redis-auth -p 6379:6379 redis:7-alpine redis-server --requirepass gizlisifre123
```

Docker kullanmıyorsanız:
* **Windows:** WSL2 (Ubuntu) üzerinde `sudo apt install redis-server && sudo service redis-server start` veya Memurai / Redis Windows binary.
* **macOS:** `brew install redis && brew services start redis`
* **Linux:** `sudo apt install redis-server && sudo systemctl enable --now redis-server`

### 1.2. Eklentiyi Derleme ve Projenize Ekleme

`GodotRedis/` klasöründe CMake ile derleyin:

```powershell
cmake -B build -S . -DCMAKE_BUILD_TYPE=Debug -DGODOTCPP_TARGET=template_debug
cmake --build build --config Debug --parallel
```

Derleme bitince `addons/godot_redis/` klasörünü kendi Godot 4 projenizin `res://addons/godot_redis/` dizinine kopyalayın ve **Project Settings → Plugins** sekmesinden **GodotRedis** eklentisini etkinleştirin.

> **Not:** `demo/` projesini doğrudan Godot Editor ile açarsanız derlenen binary'ler post-build adımıyla `demo/addons/godot_redis/` altına otomatik kopyalanmış olur. `F5` ile çalıştırıp **Run Full Test Suite** butonuna basarak kurulumunuzu doğrulayabilirsiniz.

---

## 2. Bağlantı Yönetimi ve Autoload Kurulumu

### 2.1. Temel Bağlantı Yöntemleri

```gdscript
var redis := RedisClient.new()

# Yöntem 1: Parametrelerle bağlantı
# connect_to_host(host, port, password, db, username, timeout_ms)
var ok := redis.connect_to_host("127.0.0.1", 6379, "gizlisifre123", 0, "", 3000)

# Yöntem 2: Redis URL ile bağlantı (Redis 6+ ACL kullanıcı adı destekler)
var ok_url := redis.connect_url("redis://oyun_user:gizlisifre123@127.0.0.1:6379/1", 3000)

# Yöntem 3: TLS/SSL (GODOT_REDIS_ENABLE_SSL=ON ile derlendiyse)
var ok_tls := redis.connect_url("rediss://default:token@redis.sunucum.com:6380/0", 5000)

if not ok:
	push_error("Bağlantı hatası: " + redis.get_last_error())
```

### 2.2. Otomatik Yeniden Bağlanma ve Zaman Aşımı

```gdscript
redis.auto_reconnect = true        # Kopan bağlantılarda komutu 1 kez otomatik yeniler (varsayılan: true)
redis.command_timeout_ms = 3000    # Her komut için maksimum 3 saniye bekleme

redis.connected.connect(func(): print("Redis bağlandı."))
redis.disconnected.connect(func(): print("Redis bağlantısı kapandı."))
redis.error_occurred.connect(func(msg: String): push_warning("Redis uyarısı: " + msg))
```

### 2.3. Önerilen Desen: Autoload (`RedisManager.gd`)

Oyun veya adanmış sunucu (dedicated server) boyunca tek merkezden yönetmek için **Project Settings → Globals → Autoload** olarak `RedisManager` ekleyin:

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
		push_error("[RedisManager] Ana bağlantı kurulamadı: " + client.get_last_error())

	pool = RedisPool.new()
	if pool.configure_url(url, 8, 5000):
		pool.warmup(2)

func _exit_tree() -> void:
	if pool:
		pool.close_all()
	if client:
		client.disconnect_from_host()
```

Artık oyunun herhangi bir sahnesinden `RedisManager.client` veya `RedisManager.pool` üzerinden erişebilirsiniz.

---

## 3. `RedisResult` ile Güvenli Okuma ve Hata Yönetimi

`RedisClient` üzerindeki neredeyse her komut bir **`RedisResult`** nesnesi döndürür. Redis'te "anahtar bulunamadı" (`NIL`) bir **hata değildir**; `ok == true` ve `is_nil() == true` olur.

```gdscript
var res: RedisResult = redis.get_value("player:42:nickname")

if res.has_error():
	push_error("Redis komutu başarısız: " + res.error_message)
	return

if res.is_nil():
	print("Bu anahtar Redis'te bulunmuyor (veya süresi dolmuş).")
	return

print("Oyuncu adı: ", res.as_string())
```

### Tip Dönüşüm Yardımcıları

Redis protokolünde pek çok değer metin olarak döner (ör. `GET` ile okunan sayılar). `RedisResult` bunları güvenle GDScript tiplerine çevirir:

| Metot | Açıklama |
| :--- | :--- |
| `res.as_string("varsayılan")` | Metin olarak döndürür; `NIL` veya hata durumunda varsayılanı verir. |
| `res.as_int(0)` | Tam sayı (`int`) olarak döndürür (string `"42"` dahil). |
| `res.as_float(0.0)` | Ondalıklı sayı (`float`) olarak döndürür (ör. `ZSCORE`, `INCRBYFLOAT`). |
| `res.as_bool(false)` | `"1"`, `"true"`, `"OK"`, `1` değerlerini `true` olarak yorumlar. |
| `res.as_array()` | `LRANGE`, `SMEMBERS`, `MGET`, `ZRANGE` yanıtlarını `Array` olarak verir. |
| `res.as_dict()` | `HGETALL` veya `ZRANGE ... WITHSCORES` düz dizilerini `Dictionary` yapar. |
| `res.as_bytes()` | Ham binary `PackedByteArray` döndürür (UTF-8 dönüşümünden etkilenmez). |

---

## 4. Veri Tipleri Rehberi

### 4.1. Strings, Sayaçlar ve TTL (Süre Sonu)

```gdscript
# 10 dakika (600 sn) ömürlü oturum anahtarı
redis.set_value("session:abc123", "user_42", 600)

# Sadece anahtar yoksa yaz (SET ... NX EX)
var created := redis.set_nx("daily_reward:user_42", "claimed", 86400)
if created.is_nil():
	print("Günlük ödül zaten alınmış!")

# Atomik sayaçlar (yarış durumu / race condition olmaz)
var kills := redis.incr("stats:user_42:kills").as_int()
var xp := redis.incr_by("stats:user_42:xp", 250).as_int()
var rating := redis.incr_by_float("stats:user_42:elo", 12.5).as_float()

# Çoklu yazma ve okuma (tek ağ isteği)
redis.mset({ "cfg:drop_rate": "1.5", "cfg:event_active": "1" })
var vals: Array = redis.mget(PackedStringArray(["cfg:drop_rate", "cfg:event_active"])).as_array()
```

### 4.2. JSON Nesneleri (Profil, Envanter, Ayarlar)

```gdscript
var inventory := {
	"slots": 20,
	"gold": 1450,
	"items": [
		{ "id": "sword_01", "durability": 88 },
		{ "id": "potion_hp", "count": 5 }
	]
}

# JSON'a çevirip 1 saat TTL ile sakla
redis.set_json("player:42:inventory", inventory, 3600)

# Geri oku (bulunamazsa boş Dictionary döner)
var loaded: Dictionary = redis.get_json("player:42:inventory", {})
print("Altın: ", loaded.get("gold", 0))
```

### 4.3. Binary Veri ve Godot Tipleri (`Vector3`, `Transform3D`, Görseller)

JSON, `Vector3` veya `Color` gibi Godot tiplerini doğrudan saklayamaz. `set_bytes` / `get_bytes` tam binary-safe olduğu için Godot'un `var_to_bytes()` ve `bytes_to_var()` fonksiyonlarıyla sıfır veri kaybıyla çalışır:

```gdscript
var save_state := {
	"position": Vector3(14.2, 3.0, -28.7),
	"rotation": Basis.IDENTITY,
	"tint": Color.CORNFLOWER_BLUE,
	"hp": 92.5
}

# Kaydet
var packed: PackedByteArray = var_to_bytes(save_state)
redis.set_bytes("checkpoint:player_42", packed, 1800)

# Geri yükle
var raw: PackedByteArray = redis.get_bytes("checkpoint:player_42")
if not raw.is_empty():
	var restored: Dictionary = bytes_to_var(raw)
	print("Konum: ", restored["position"]) # Gerçek Vector3!
```

> **Güvenlik Notu:** Güvenilmeyen istemci verisi için `bytes_to_var(raw, false)` kullanın (object deserialization kapalı) veya JSON tercih edin.

### 4.4. Hashes (Oyuncu Nitelikleri / Anlık Alan Güncelleme)

Tüm JSON'ı tekrar yazmak yerine sadece tek bir alanı atomik güncellemek için Hash kullanın:

```gdscript
redis.hset_dict("player:42:stats", {
	"hp": 100,
	"mp": 60,
	"gold": 500,
	"guild": "Dragons"
})

# Sadece altını atomik olarak 150 artır
var new_gold := redis.hincrby("player:42:stats", "gold", 150).as_int()

# Tüm alanları Dictionary olarak çek
var stats: Dictionary = redis.hgetall("player:42:stats").as_dict()
print(stats) # {"hp": "100", "mp": "60", "gold": "650", "guild": "Dragons"}
```

### 4.5. Lists (Sohbet Geçmişi, İş Kuyruğu, Son Etkinlikler)

```gdscript
# Son 50 savaş kaydını (combat log) tutan dairesel liste
redis.lpush("combat:log:match_9", "OyuncuA -> OyuncuB (45 hasar)")
redis.ltrim("combat:log:match_9", 0, 49) # En fazla 50 kayıt tut

var recent: Array = redis.lrange("combat:log:match_9", 0, 9).as_array()
```

### 4.6. Sets (Çevrimiçi Oyuncular, Rozetler, Engellenenler)

```gdscript
redis.sadd("online_players", "player_42")
redis.sadd("online_players", "player_99")

if redis.sismember("online_players", "player_42"):
	print("Oyuncu 42 şu an çevrimiçi! Toplam: ", redis.scard("online_players").as_int())

redis.srem("online_players", "player_42")
```

### 4.7. Sorted Sets (Liderlik Tabloları ve Eşleştirme / Matchmaking)

```gdscript
# Puan ekle / güncelle
redis.zadd("lb:season1", 1200.0, "Ahmet")
redis.zadd("lb:season1", 2150.0, "Zeynep")
redis.zadd("lb:season1", 1800.0, "Can")

# Maç sonrası bonus ekle
redis.zincrby("lb:season1", 500.0, "Ahmet") # 1700.0

# En yüksek 10 oyuncu (skorlarla birlikte)
var top10: Dictionary = redis.zrevrange("lb:season1", 0, 9, true).as_dict()
for player_name in top10:
	print(player_name, " -> ", top10[player_name])

# Belirli bir oyuncunun sırası (0-tabanlı olduğu için +1)
var rank_res := redis.zrevrank("lb:season1", "Ahmet")
if not rank_res.is_nil():
	print("Ahmet'in sırası: #", rank_res.as_int() + 1)
```

---

## 5. FPS Düşürmeden Asenkron Sorgular

Oyun çalışırken ana thread (main thread) üzerinde ağ çağrısı yapmak, özellikle uzak bir Redis sunucusunda (20–100 ms RTT) gözle görülür takılmalara (stutter) yol açar.

**GodotRedis**, her `*_async` çağrısını arka plan iş parçacığında yürütür ve tamamlandığında sonucu Godot ana thread'inde `RedisFuture.completed` sinyali ile teslim eder.

```gdscript
func load_player_dashboard(player_id: String) -> void:
	# Ana thread bu sırada 60+ FPS çizmeye devam eder!
	var profile_res: RedisResult = await redis.get_value_async("player:%s:profile" % player_id).completed
	if profile_res.ok and not profile_res.is_nil():
		var profile: Dictionary = JSON.parse_string(profile_res.as_string())
		update_ui_profile(profile)

	var stats_res: RedisResult = await redis.hgetall_async("player:%s:stats" % player_id).completed
	if stats_res.ok:
		update_ui_stats(stats_res.as_dict())
```

### Herhangi Bir Komutu Asenkron Çalıştırma

Özel bir yardımcı metodu olmayan herhangi bir Redis komutunu `command_async()` ile çalıştırabilirsiniz:

```gdscript
var res: RedisResult = await redis.command_async(["ZCOUNT", "lb:season1", "1000", "2000"]).completed
print("1000-2000 puan arası oyuncu sayısı: ", res.as_int())
```

---

## 6. Pipeline ve Atomik İşlemler

Arka arkaya 10 ayrı `redis.set_value(...)` çağırmak 10 ağ gidiş-dönüşü (10 × RTT) demektir. **`RedisPipeline`** tüm komutları tek bir TCP yazımında gönderir ve yanıtları topluca alır.

### 6.1. Standart Pipeline (Toplu Hızlandırma)

```gdscript
var pipe: RedisPipeline = redis.create_pipeline(false)
pipe.set_value("match:1:map", "desert_arena", 3600)
pipe.sadd("match:1:players", "p_1")
pipe.sadd("match:1:players", "p_2")
pipe.incr("stats:total_matches")

# Tek seferde gönder (veya execute_async() ile non-blocking çalıştır)
var results: Array = pipe.execute()
for r in results:
	if r.has_error():
		push_error("Pipeline hatası: " + r.error_message)
```

### 6.2. Atomik Transaction (`MULTI` / `EXEC`)

Oyun ekonomisinde (altın transferi, takas, market satın alımı) işlemlerin yarıda kalmaması için `create_pipeline(true)` kullanın:

```gdscript
func buy_item_atomic(player_id: String, item_id: String, price: int) -> bool:
	var pipe := redis.create_pipeline(true) # MULTI ... EXEC
	pipe.add_command(["HINCRBY", "wallet:" + player_id, "gold", -price])
	pipe.sadd("inventory:" + player_id, item_id)
	pipe.lpush("audit:" + player_id, "BUY:%s:-%d" % [item_id, price])

	# Asenkron olarak çalıştır
	var future_res: RedisResult = await pipe.execute_async().completed
	if not future_res.ok:
		return false

	var cmd_results: Array = future_res.as_array()
	for r in cmd_results:
		if r is RedisResult and r.has_error():
			return false
	return true
```

---

## 7. `RedisPool` ile Bağlantı Havuzu

Tek bir `RedisClient` arka planda sıralı (FIFO) tek bir bağlantı kullanır. Çok oyunculu adanmış bir Godot sunucusunda (Dedicated Server) aynı anda yüzlerce oyuncu isteği geldiğinde **`RedisPool`** birden fazla bağlantıyı paralel olarak yönetir.

```gdscript
var pool := RedisPool.new()
pool.configure("127.0.0.1", 6379, "", 0, 12) # En fazla 12 eşzamanlı bağlantı
pool.warmup(4) # Başlangıçta 4 bağlantıyı hazır beklet

# Yöntem A: Tek komutluk otomatik ödünç al / bırak (Paralel Async!)
var res: RedisResult = await pool.execute_async(["GET", "player:42:profile"]).completed
print(res.as_string())

# Yöntem B: Birden fazla işlem için istemciyi manuel ödünç alma (acquire / release)
var conn: RedisClient = pool.acquire(3000)
if conn != null:
	var pipe := conn.create_pipeline(true)
	pipe.incr("counter:a")
	pipe.incr("counter:b")
	pipe.execute()
	# ÖNEMLİ: İşiniz bitince mutlaka geri bırakın!
	pool.release(conn)

print("Havuz durumu -> Aktif: %d, Boşta: %d" % [pool.get_active_count(), pool.get_idle_count()])
```

---

## 8. `RedisSubscriber` ile Gerçek Zamanlı Pub/Sub

Redis protokolü gereği bir bağlantı `SUBSCRIBE` moduna geçtiğinde artık `GET`/`SET` yapamaz. Bu yüzden **GodotRedis** dinleme işini tamamen izole bir `RedisSubscriber` sınıfına ayırır.

* Dinleme arka planda ayrı bir thread üzerinde çalışır (0 FPS kaybı).
* Gelen mesajlar Godot ana thread'inde `message_received` / `pmessage_received` sinyalleriyle otomatik teslim edilir.
* Mesaj yayınlamak için normal `RedisClient.publish()` veya `publish_async()` kullanılır.

```gdscript
extends Node

var subscriber: RedisSubscriber
var publisher: RedisClient

func _ready() -> void:
	publisher = RedisClient.new()
	publisher.connect_to_host("127.0.0.1", 6379)

	subscriber = RedisSubscriber.new()
	subscriber.subscribed.connect(func(ch: String, count: int):
		print("Abone olundu: %s (toplam %d kanal)" % [ch, count])
	)
	subscriber.message_received.connect(_on_redis_message)
	subscriber.pmessage_received.connect(_on_redis_pmessage)
	subscriber.disconnected.connect(func(reason: String):
		push_warning("Pub/Sub bağlantısı koptu: " + reason)
	)

	if subscriber.connect_to_host("127.0.0.1", 6379):
		# Doğrudan kanal aboneliği
		subscriber.subscribe("global:announcements")
		# Joker karakterli (pattern) abonelik
		subscriber.psubscribe("chat:room:*")

func _on_redis_message(channel: String, message: String, _raw: PackedByteArray) -> void:
	print("[DUYURU - %s]: %s" % [channel, message])

func _on_redis_pmessage(pattern: String, channel: String, message: String, _raw: PackedByteArray) -> void:
	var room_id := channel.trim_prefix("chat:room:")
	print("[SOHBET #%s]: %s" % [room_id, message])

func send_room_chat(room_id: String, text: String) -> void:
	publisher.publish_async("chat:room:" + room_id, text)

func _exit_tree() -> void:
	if subscriber:
		subscriber.disconnect_from_host()
	if publisher:
		publisher.disconnect_from_host()
```

---

## 9. `command()` ile İleri Düzey Redis Özellikleri

`RedisClient.command(Array)` ve `command_async(Array)` metotları, Redis'in bugünkü ve gelecekteki **tüm** komutlarını (ve Redis modüllerini) doğrudan çalıştırmanızı sağlar.

### 9.1. Dağıtık Kilit (Distributed Lock)

Birden fazla oyun sunucusunun aynı anda aynı lonca hazinesini değiştirmesini engellemek için:

```gdscript
func acquire_lock(lock_key: String, token: String, ttl_ms: int = 5000) -> bool:
	var res := redis.command(["SET", lock_key, token, "NX", "PX", ttl_ms])
	return res.ok and not res.is_nil()

func release_lock_safe(lock_key: String, token: String) -> void:
	# Sadece kilidi elinde tutan token'ın silebilmesi için atomik Lua betiği
	var lua := """
	if redis.call('GET', KEYS[1]) == ARGV[1] then
		return redis.call('DEL', KEYS[1])
	else
		return 0
	end
	"""
	redis.command(["EVAL", lua, 1, lock_key, token])
```

### 9.2. Rate Limiting (Spam / Flood Koruması)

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
# Olay akışına kayıt ekle (en fazla ~1000 kayıt tut)
redis.command(["XADD", "events:economy", "MAXLEN", "~", "1000", "*",
	"player", "p_42", "action", "trade", "amount", "500"])

# Son 5 olayı oku
var events := redis.command(["XREVRANGE", "events:economy", "+", "-", "COUNT", "5"])
print(events.as_array())
```

### 9.4. `KEYS` Yerine Güvenli `SCAN` Kullanımı

Üretimde `KEYS *` komutu milyonlarca anahtar varsa Redis sunucusunu bloke eder. Bunun yerine `scan()` kullanın:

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

## 10. Üretim Mimarisi, Güvenlik ve Sorun Giderme

### Kritik Güvenlik Kuralı
* **Redis'e asla doğrudan oyuncu istemcisinden (client build) bağlanmayın!** Redis bilgileri (host, parola, yetkiler) derlenen oyundan çıkarılabilir.
* **Doğru Mimari:** `GodotRedis`'i **Godot Dedicated Server (Headless Sunucu)** üzerinde çalıştırın; oyuncular Godot `MultiplayerAPI` / WebSocket / HTTP ile sizin sunucunuza bağlansın, sunucunuz ise yerel ağdaki Redis ile konuşsun.

### Anahtar Adlandırma Standardı
İki nokta (`:`) ile hiyerarşik adlandırma kullanın:
* `player:<id>:profile`
* `player:<id>:inventory`
* `lb:season:<no>`
* `chat:room:<room_id>`
* `lock:guild:<guild_id>`

### Sık Karşılaşılan Sorunlar

| Sorun | Olası Neden ve Çözüm |
| :--- | :--- |
| `ClassDB.class_exists(&"RedisClient")` `false` dönüyor | Eklenti henüz mevcut platform/mimari için derlenmemiştir veya `.dll`/`.so`/`.dylib` dosyası `addons/godot_redis/bin/<platform>/` yolunda eksiktir. |
| `Connection refused` | Redis sunucusu çalışmıyor veya yalnızca `127.0.0.1` dinliyor. Docker / `redis-server` servisini kontrol edin. |
| `NOAUTH Authentication required` | Redis sunucusu parola istiyor. `connect_to_host` içine `password` ekleyin veya `redis://:sifre@host:6379/0` kullanın. |
| `rediss://` çalışmıyor | Eklenti varsayılan olarak SSL kapalı derlenir. `-DGODOT_REDIS_ENABLE_SSL=ON` bayrağı ve OpenSSL geliştirme paketleriyle yeniden derleyin. |
| Oyun kapanırken kısa bekleme oluyor | `RedisSubscriber` veya `RedisClient` iş parçacıklarının düzgün kapanması için `_exit_tree()` içinde `disconnect_from_host()` / `pool.close_all()` çağırın. |
