# GodotRedis — İç Mimari ve Tasarım Rehberi

Bu belge, `GodotRedis` GDExtension modülünün iç tasarım kararlarını, bellek/thread güvenliği garantilerini ve platform uyumluluğu detaylarını açıklar.

---

## 1. Yüksek Seviye Mimari

```mermaid
flowchart LR
    GD["GDScript (Godot Ana Thread)"] --> RC["RedisClient"]
    GD --> RP["RedisPool"]
    GD --> RS["RedisSubscriber"]
    GD --> PL["RedisPipeline"]

    RC -->|"Senkron (mutex)"| HR["Statik hiredis (C)"]
    RC -->|"Async (Lazy Worker Thread)"| HR
    PL -->|"redisAppendCommandArgv + MULTI/EXEC"| RC
    RP -->|"Bounded Pool + 1..4 Worker Threads"| RC
    RS -->|"Adanmış Listener Thread + select()"| HR

    HR <-->|"TCP / TLS (RESP2 & RESP3)"| SRV[("Redis Sunucusu")]
    RC -. "call_deferred('emit_signal')" .-> GD
    RS -. "call_deferred('emit_signal')" .-> GD
```

---

## 2. Tasarım İlkeleri ve Güvenlik Garantileri

### 2.1. Godot API İsim Çakışmalarından Kaçınma
Godot'ta `Object` sınıfı `get(property)` ve `set(property, value)` metotlarına sahiptir. Bir `RefCounted` türevi üzerinde doğrudan `get` veya `set` metodu bağlamak GDScript özellik erişim sisteminde belirsizlik yaratır. Bu nedenle `RedisClient` ve `RedisPipeline` üzerinde `get_value` / `set_value`, `del_key`, `key_type` gibi çakışmasız ve açık isimler tercih edilmiştir.

### 2.2. Yüzde Yüz Binary-Safe Komut Tamponu (`RedisArgvBuffer`)
`godot-cpp` tarafında `String::utf8()` geçici bir `CharString` döndürür; doğrudan `.utf8().get_data()` işaretçisini saklamak dangling pointer (serbest bırakılmış bellek okuma) hatasına yol açar.

`RedisArgvBuffer`, her argümanı (UTF-8 `String` veya ham `PackedByteArray`) kendi `std::vector<std::string>` deposuna uzunluğuyla (`size_t`) birlikte kopyalar ve `redisCommandArgv(ctx, argc, argv, argvlen)` çağrısına ham uzunluk dizisiyle verir. Böylece:
* Gömülü NUL (`\0`) baytları içeren `PackedByteArray` verileri bozulmadan saklanır.
* `Variant` verileri arka plan iş parçacığına taşınırken Godot `String` / `Array` nesneleri üzerinde thread-unsafe erişim yapılmaz; tüm argümanlar ana thread'de `std::vector<std::string>` olarak kopyalanır.

### 2.3. Yarış Durumu (Race Condition) Olmayan `RedisFuture`
GDScript'te şu kalıp çok yaygındır:
```gdscript
var res := await redis.get_value_async("k").completed
```
Arka plan iş parçacığı çok hızlı yanıt alsa bile `RedisFuture::resolve()` sinyali doğrudan tetiklemez; bunun yerine Godot'un `call_deferred("_emit_completed", result)` kuyruğuna bırakır. `call_deferred` mevcut karenin (frame) idle aşamasında çalıştığı için, aynı karedeki `await future.completed` ifadesi sinyale her zaman tetiklenmeden önce bağlanmış olur.

### 2.4. `select()` Tabanlı Kesilebilir Pub/Sub Dinleme Döngüsü
`hiredis`'te standart `redisGetReply()` engellenen (blocking) bir çağrıdır; bu da `SUBSCRIBE` sonrası yeni bir kanal eklemeyi veya oyun kapanırken thread'i bekletmeden sonlandırmayı zorlaştırır.

`RedisSubscriber::_listener_loop()` şu akışı uygular:
1. Ana thread'den gelen `SUBSCRIBE` / `UNSUBSCRIBE` / `PSUBSCRIBE` / `PUNSUBSCRIBE` komutlarını `redisAppendCommandArgv` + `redisBufferWrite` ile gönderir.
2. `redisGetReplyFromReader()` ile halihazırda tamponda bekleyen tüm mesajları işler.
3. Soket üzerinde 100 ms zaman aşımıyla `select()` bekler (TLS modunda 100 ms soket zaman aşımıyla `redisGetReply` kullanır).
4. Veri geldiğinde `redisBufferRead()` ile okur ve `call_deferred("emit_signal", ...)` ile GDScript sinyallerini güvenli biçimde ana thread'e iletir.
5. `disconnect_from_host()` veya nesne yıkıcısı (`~RedisSubscriber`) çağrıldığında en geç 100 ms içinde temizce sonlanır ve `listener_thread_.join()` ile bellek/thread sızıntısı bırakmaz.

### 2.5. Windows Winsock Yaşam Döngüsü
Windows'ta `hiredis` soket açmadan önce `WSAStartup()` çağrılmış olmalıdır. Godot Editor veya headless sunucu henüz ağ açmadıysa ilk Redis bağlantısı hata verebilir. `src/register_types.cpp`, modül yüklenirken `WSAStartup(MAKEWORD(2, 2), ...)` ve modül kaldırılırken `WSACleanup()` çağırarak bu sorunu tamamen ortadan kaldırır.

### 2.6. Sıfır Harici Runtime Bağımlılığı
`CMakeLists.txt`, `hiredis` alt projesini `BUILD_SHARED_LIBS=OFF` ile **statik kütüphane** olarak derler ve `godot_redis` paylaşımlı kütüphanesine gömer. Bu sayede hedef makinede fazladan `hiredis.dll` veya `libhiredis.so` dağıtmanıza gerek kalmaz.
