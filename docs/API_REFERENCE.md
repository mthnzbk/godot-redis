# GodotRedis — GDScript API Referansı

Bu doküman, `GodotRedis` GDExtension eklentisi tarafından GDScript'e açılan tüm sınıfları, metotları, özellikleri (properties), sabitleri (enums) ve sinyalleri listeler.

---

## 1. `RedisResult` (`RefCounted`)

Tüm Redis komutlarının dönüş değerini taşıyan yapılandırılmış sonuç nesnesidir.

### Enum: `RedisResult.ReplyType`
* `REPLY_NIL = 0` — Değer yok (`nil` / bulunamadı)
* `REPLY_STRING = 1` — Bulk string / binary veri
* `REPLY_ARRAY = 2` — Dizi
* `REPLY_INTEGER = 3` — 64-bit tam sayı
* `REPLY_STATUS = 4` — Durum yanıtı (ör. `"OK"`, `"PONG"`)
* `REPLY_ERROR = 5` — Redis veya ağ hatası
* `REPLY_DOUBLE = 6` — Ondalıklı sayı (RESP3)
* `REPLY_BOOL = 7` — Boolean (RESP3)
* `REPLY_MAP = 8` — Sözlük / Hash (RESP3 veya `hgetall`)
* `REPLY_SET = 9` — Küme (RESP3)

### Özellikler (Properties)
| Özellik | Tip | Açıklama |
| :--- | :--- | :--- |
| `ok` | `bool` | Komut hata olmadan tamamlandıysa `true` (`REPLY_NIL` için de `true`). |
| `type` | `RedisResult.ReplyType` | Redis yanıtının türü. |
| `value` | `Variant` | Otomatik dönüştürülmüş GDScript değeri (`String`, `int`, `float`, `bool`, `Array`, `Dictionary`, `null`). |
| `raw_bytes` | `PackedByteArray` | `REPLY_STRING` / `REPLY_STATUS` yanıtının ham binary verisi. |
| `error_message` | `String` | `ok == false` ise hata açıklaması. |

### Metotlar
| İmza | Dönüş | Açıklama |
| :--- | :--- | :--- |
| `is_ok()` | `bool` | `ok` değerini döndürür. |
| `is_nil()` | `bool` | Yanıt `REPLY_NIL` ise `true`. |
| `has_error()` | `bool` | Hata oluştuysa `true`. |
| `as_string(default_value: String = "")` | `String` | Metin olarak döndürür. |
| `as_int(default_value: int = 0)` | `int` | 64-bit tam sayı olarak döndürür. |
| `as_float(default_value: float = 0.0)` | `float` | Ondalıklı sayı olarak döndürür. |
| `as_bool(default_value: bool = false)` | `bool` | Boolean olarak yorumlar. |
| `as_array()` | `Array` | `Array` döndürür (uyumsuzsa boş `Array`). |
| `as_dict()` | `Dictionary` | `Dictionary` veya düz `[k1, v1, k2, v2]` dizisini `Dictionary` olarak döndürür. |
| `as_bytes()` | `PackedByteArray` | Ham bayt verisini döndürür. |

---

## 2. `RedisFuture` (`RefCounted`)

Asenkron komutların (`*_async` ve `RedisPool.execute_async`) döndürdüğü, `await` ile beklenen nesnedir.

### Sinyaller
* `completed(result: RedisResult)` — Arka plan sorgusu tamamlandığında Godot ana thread'inde tetiklenir.

### Metotlar
| İmza | Dönüş | Açıklama |
| :--- | :--- | :--- |
| `is_done()` | `bool` | Sorgu tamamlandıysa `true`. |
| `get_result()` | `RedisResult` | Tamamlanmış sonucu döndürür (henüz bitmediyse `null`). |

---

## 3. `RedisClient` (`RefCounted`)

Ana Redis istemci sınıfıdır. Thread-safe bağlantı korumasına ve isteğe bağlı tembel başlatılan (lazy) asenkron iş parçacığına sahiptir.

### Sinyaller
* `connected()`
* `disconnected()`
* `error_occurred(message: String)`

### Özellikler (Properties)
| Özellik | Tip | Varsayılan | Açıklama |
| :--- | :--- | :--- | :--- |
| `auto_reconnect` | `bool` | `true` | Kopan bağlantılarda komutu otomatik 1 kez yeniden dener. |
| `command_timeout_ms` | `int` | `5000` | Komut okuma/yazma zaman aşımı (milisaniye). |

### Bağlantı Metotları
* `connect_to_host(host: String = "127.0.0.1", port: int = 6379, password: String = "", db: int = 0, username: String = "", timeout_ms: int = 5000) -> bool`
* `connect_url(url: String, timeout_ms: int = 5000) -> bool`
* `disconnect_from_host() -> void`
* `is_connected_to_server() -> bool`
* `reconnect() -> bool`
* `get_last_error() -> String`

### Genel Komut & Pipeline
* `command(args: Array) -> RedisResult` — Herhangi bir Redis komutunu binary-safe çalıştırır.
* `command_async(args: Array) -> RedisFuture` — Herhangi bir Redis komutunu arka planda çalıştırır.
* `create_pipeline(transactional: bool = false) -> RedisPipeline` — Yeni pipeline/transaction oluşturur.

### Strings, Sayaçlar, Binary & JSON
* `set_value(key: String, value: Variant, ttl_seconds: int = 0) -> RedisResult`
* `set_nx(key: String, value: Variant, ttl_seconds: int = 0) -> RedisResult`
* `get_value(key: String) -> RedisResult`
* `mset(pairs: Dictionary) -> RedisResult`
* `mget(keys: PackedStringArray) -> RedisResult`
* `append_value(key: String, value: String) -> RedisResult`
* `incr(key: String) -> RedisResult`
* `incr_by(key: String, amount: int) -> RedisResult`
* `incr_by_float(key: String, amount: float) -> RedisResult`
* `decr(key: String) -> RedisResult`
* `decr_by(key: String, amount: int) -> RedisResult`
* `set_bytes(key: String, bytes: PackedByteArray, ttl_seconds: int = 0) -> RedisResult`
* `get_bytes(key: String) -> PackedByteArray`
* `set_json(key: String, data: Variant, ttl_seconds: int = 0) -> RedisResult`
* `get_json(key: String, default_value: Variant = null) -> Variant`

### Anahtar Yönetimi (Keys & TTL)
* `del_key(key: String) -> RedisResult`
* `del_keys(keys: PackedStringArray) -> RedisResult`
* `exists(key: String) -> bool`
* `expire(key: String, seconds: int) -> RedisResult`
* `pexpire(key: String, milliseconds: int) -> RedisResult`
* `ttl(key: String) -> RedisResult`
* `pttl(key: String) -> RedisResult`
* `persist(key: String) -> RedisResult`
* `rename_key(old_key: String, new_key: String) -> RedisResult`
* `key_type(key: String) -> RedisResult`
* `keys(pattern: String = "*") -> RedisResult`
* `scan(cursor: int = 0, match_pattern: String = "", count: int = 100) -> RedisResult`

### Hashes
* `hset(key: String, field: String, value: Variant) -> RedisResult`
* `hset_dict(key: String, fields: Dictionary) -> RedisResult`
* `hget(key: String, field: String) -> RedisResult`
* `hgetall(key: String) -> RedisResult` *(yanıtı otomatik `Dictionary` olarak döner)*
* `hdel(key: String, fields: PackedStringArray) -> RedisResult`
* `hexists(key: String, field: String) -> bool`
* `hkeys(key: String) -> RedisResult`
* `hvals(key: String) -> RedisResult`
* `hlen(key: String) -> RedisResult`
* `hincrby(key: String, field: String, amount: int) -> RedisResult`

### Lists
* `lpush(key: String, value: Variant) -> RedisResult`
* `rpush(key: String, value: Variant) -> RedisResult`
* `lpop(key: String) -> RedisResult`
* `rpop(key: String) -> RedisResult`
* `lrange(key: String, start: int = 0, stop: int = -1) -> RedisResult`
* `llen(key: String) -> RedisResult`
* `ltrim(key: String, start: int, stop: int) -> RedisResult`

### Sets
* `sadd(key: String, member: Variant) -> RedisResult`
* `srem(key: String, member: Variant) -> RedisResult`
* `smembers(key: String) -> RedisResult`
* `sismember(key: String, member: Variant) -> bool`
* `scard(key: String) -> RedisResult`
* `spop(key: String) -> RedisResult`

### Sorted Sets
* `zadd(key: String, score: float, member: String) -> RedisResult`
* `zrem(key: String, member: String) -> RedisResult`
* `zscore(key: String, member: String) -> RedisResult`
* `zincrby(key: String, increment: float, member: String) -> RedisResult`
* `zrank(key: String, member: String) -> RedisResult`
* `zrevrank(key: String, member: String) -> RedisResult`
* `zrange(key: String, start: int = 0, stop: int = -1, with_scores: bool = false) -> RedisResult`
* `zrevrange(key: String, start: int = 0, stop: int = -1, with_scores: bool = false) -> RedisResult`
* `zcard(key: String) -> RedisResult`

### Pub/Sub Yayın & Sunucu Yardımcıları
* `publish(channel: String, message: Variant) -> RedisResult`
* `ping(message: String = "") -> RedisResult`
* `select_db(db: int) -> RedisResult`
* `db_size() -> RedisResult`
* `flush_db(async: bool = false) -> RedisResult`
* `info(section: String = "") -> RedisResult`

### Asenkron Kolaylık Metotları
* `get_value_async(key: String) -> RedisFuture`
* `set_value_async(key: String, value: Variant, ttl_seconds: int = 0) -> RedisFuture`
* `set_json_async(key: String, data: Variant, ttl_seconds: int = 0) -> RedisFuture`
* `del_key_async(key: String) -> RedisFuture`
* `hgetall_async(key: String) -> RedisFuture`
* `zrevrange_async(key: String, start: int = 0, stop: int = -1, with_scores: bool = true) -> RedisFuture`
* `publish_async(channel: String, message: Variant) -> RedisFuture`

---

## 4. `RedisPipeline` (`RefCounted`)

Komutları toplu (batch) veya atomik (`MULTI`/`EXEC`) olarak çalıştırır. Tüm kuyruklama metotları zincirleme kullanım için `self` (`RedisPipeline`) döndürür.

### Özellikler
* `transactional: bool` — `true` ise komutları `MULTI` ve `EXEC` içine sarar.

### Metotlar
* `size() -> int`
* `clear() -> void`
* `add_command(args: Array) -> RedisPipeline`
* `set_value(key: String, value: Variant, ttl_seconds: int = 0) -> RedisPipeline`
* `get_value(key: String) -> RedisPipeline`
* `del_key(key: String) -> RedisPipeline`
* `expire(key: String, seconds: int) -> RedisPipeline`
* `incr(key: String) -> RedisPipeline`
* `incr_by(key: String, amount: int) -> RedisPipeline`
* `hset(key: String, field: String, value: Variant) -> RedisPipeline`
* `hget(key: String, field: String) -> RedisPipeline`
* `lpush(key: String, value: Variant) -> RedisPipeline`
* `rpush(key: String, value: Variant) -> RedisPipeline`
* `sadd(key: String, member: Variant) -> RedisPipeline`
* `zadd(key: String, score: float, member: String) -> RedisPipeline`
* `publish(channel: String, message: Variant) -> RedisPipeline`
* `execute() -> Array` *(elemanları `RedisResult` olan dizi döner)*
* `execute_async() -> RedisFuture` *(dönen `RedisResult.as_array()` içinde `RedisResult` listesi bulunur)*

---

## 5. `RedisPool` (`RefCounted`)

Yüksek eşzamanlı uygulamalar için thread-safe bağlantı havuzu ve çoklu iş parçacıklı paralel sorgu yürütücüsü.

### Metotlar
* `configure(host: String = "127.0.0.1", port: int = 6379, password: String = "", db: int = 0, max_connections: int = 8, username: String = "", timeout_ms: int = 5000) -> bool`
* `configure_url(url: String, max_connections: int = 8, timeout_ms: int = 5000) -> bool`
* `warmup(count: int = 2) -> int` — Başlangıçta `count` kadar bağlantıyı önceden açar.
* `acquire(wait_timeout_ms: int = 5000) -> RedisClient` — Havuzdan sağlıklı bir istemci ödünç alır.
* `release(client: RedisClient) -> void` — İstemciyi havuza iade eder.
* `execute(args: Array, wait_timeout_ms: int = 5000) -> RedisResult` — Otomatik `acquire -> command -> release`.
* `execute_async(args: Array) -> RedisFuture` — Paralel worker havuzunda yürütür.
* `close_all() -> void` — Tüm iş parçacıklarını durdurur ve havuzdaki bağlantıları kapatır.
* `get_max_connections() -> int`
* `get_active_count() -> int`
* `get_idle_count() -> int`
* `get_last_error() -> String`

---

## 6. `RedisSubscriber` (`RefCounted`)

Adanmış arka plan dinleyici thread üzerinde çalışan gerçek zamanlı Pub/Sub istemcisi.

### Sinyaller
* `connected()`
* `disconnected(reason: String)`
* `subscribed(channel: String, subscription_count: int)`
* `unsubscribed(channel: String, subscription_count: int)`
* `psubscribed(pattern: String, subscription_count: int)`
* `punsubscribed(pattern: String, subscription_count: int)`
* `message_received(channel: String, message: String, raw_bytes: PackedByteArray)`
* `pmessage_received(pattern: String, channel: String, message: String, raw_bytes: PackedByteArray)`
* `error_occurred(message: String)`

### Metotlar
* `connect_to_host(host: String = "127.0.0.1", port: int = 6379, password: String = "", db: int = 0, username: String = "", timeout_ms: int = 5000) -> bool`
* `connect_url(url: String, timeout_ms: int = 5000) -> bool`
* `disconnect_from_host() -> void`
* `is_connected_to_server() -> bool`
* `is_listening() -> bool`
* `get_last_error() -> String`
* `subscribe(channel: String) -> void`
* `subscribe_many(channels: PackedStringArray) -> void`
* `unsubscribe(channel: String) -> void`
* `unsubscribe_all() -> void`
* `psubscribe(pattern: String) -> void`
* `psubscribe_many(patterns: PackedStringArray) -> void`
* `punsubscribe(pattern: String) -> void`
* `punsubscribe_all() -> void`
