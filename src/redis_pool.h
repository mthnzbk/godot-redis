#ifndef GODOT_REDIS_POOL_H
#define GODOT_REDIS_POOL_H

#include "redis_client.h"
#include "redis_future.h"
#include "redis_result.h"
#include "redis_utils.h"

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/string.hpp>

#include <condition_variable>
#include <deque>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <vector>

namespace godot {

class RedisPool : public RefCounted {
    GDCLASS(RedisPool, RefCounted)

private:
    struct PoolAsyncTask {
        std::vector<std::string> args;
        Ref<RedisFuture> future;
    };

    mutable std::mutex pool_mutex_;
    std::condition_variable pool_cv_;
    RedisConnectionConfig config_;
    bool configured_ = false;
    bool closing_ = false;
    int max_connections_ = 8;
    int active_connections_ = 0;
    std::deque<Ref<RedisClient>> idle_clients_;
    String last_error_;

    // Multi-threaded worker pool for parallel execute_async()
    std::mutex worker_mutex_;
    std::condition_variable worker_cv_;
    std::queue<PoolAsyncTask> async_queue_;
    std::vector<std::thread> workers_;
    bool workers_started_ = false;
    bool workers_stop_ = false;

    Ref<RedisClient> _create_client();
    void _ensure_workers_started();
    void _stop_workers();
    void _worker_loop();

protected:
    static void _bind_methods();

public:
    RedisPool() = default;
    ~RedisPool() override;

    bool configure(
            const String &p_host = "127.0.0.1",
            int p_port = 6379,
            const String &p_password = "",
            int p_db = 0,
            int p_max_connections = 8,
            const String &p_username = "",
            int p_timeout_ms = 5000);
    bool configure_url(const String &p_url, int p_max_connections = 8, int p_timeout_ms = 5000);

    int warmup(int p_count = 2);
    Ref<RedisClient> acquire(int p_wait_timeout_ms = 5000);
    void release(const Ref<RedisClient> &p_client);

    Ref<RedisResult> execute(const Array &p_args, int p_wait_timeout_ms = 5000);
    Ref<RedisFuture> execute_async(const Array &p_args);

    void close_all();

    int get_max_connections() const;
    int get_active_count() const;
    int get_idle_count() const;
    String get_last_error() const;
};

} // namespace godot

#endif // GODOT_REDIS_POOL_H
