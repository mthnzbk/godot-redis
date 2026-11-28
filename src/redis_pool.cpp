#include "redis_pool.h"

#include <godot_cpp/core/class_db.hpp>

#include <algorithm>
#include <chrono>

namespace godot {

RedisPool::~RedisPool() {
    close_all();
}

void RedisPool::_bind_methods() {
    ClassDB::bind_method(
            D_METHOD("configure", "host", "port", "password", "db", "max_connections", "username", "timeout_ms"),
            &RedisPool::configure,
            DEFVAL("127.0.0.1"),
            DEFVAL(6379),
            DEFVAL(""),
            DEFVAL(0),
            DEFVAL(8),
            DEFVAL(""),
            DEFVAL(5000));
    ClassDB::bind_method(
            D_METHOD("configure_url", "url", "max_connections", "timeout_ms"),
            &RedisPool::configure_url,
            DEFVAL(8),
            DEFVAL(5000));

    ClassDB::bind_method(D_METHOD("warmup", "count"), &RedisPool::warmup, DEFVAL(2));
    ClassDB::bind_method(D_METHOD("acquire", "wait_timeout_ms"), &RedisPool::acquire, DEFVAL(5000));
    ClassDB::bind_method(D_METHOD("release", "client"), &RedisPool::release);

    ClassDB::bind_method(D_METHOD("execute", "args", "wait_timeout_ms"), &RedisPool::execute, DEFVAL(5000));
    ClassDB::bind_method(D_METHOD("execute_async", "args"), &RedisPool::execute_async);

    ClassDB::bind_method(D_METHOD("close_all"), &RedisPool::close_all);

    ClassDB::bind_method(D_METHOD("get_max_connections"), &RedisPool::get_max_connections);
    ClassDB::bind_method(D_METHOD("get_active_count"), &RedisPool::get_active_count);
    ClassDB::bind_method(D_METHOD("get_idle_count"), &RedisPool::get_idle_count);
    ClassDB::bind_method(D_METHOD("get_last_error"), &RedisPool::get_last_error);
}

bool RedisPool::configure(
        const String &p_host,
        int p_port,
        const String &p_password,
        int p_db,
        int p_max_connections,
        const String &p_username,
        int p_timeout_ms) {
    close_all();

    std::lock_guard<std::mutex> lock(pool_mutex_);
    config_ = RedisConnectionConfig();
    config_.host = redis_utils::godot_string_to_utf8(p_host);
    config_.port = p_port;
    config_.password = redis_utils::godot_string_to_utf8(p_password);
    config_.username = redis_utils::godot_string_to_utf8(p_username);
    config_.db = p_db;
    config_.connect_timeout_ms = p_timeout_ms;
    config_.command_timeout_ms = p_timeout_ms;
    config_.auto_reconnect = true;
    max_connections_ = std::max(1, p_max_connections);
    configured_ = true;
    closing_ = false;
    last_error_ = "";
    return true;
}

bool RedisPool::configure_url(const String &p_url, int p_max_connections, int p_timeout_ms) {
    close_all();

    RedisConnectionConfig cfg;
    cfg.connect_timeout_ms = p_timeout_ms;
    cfg.command_timeout_ms = p_timeout_ms;
    cfg.auto_reconnect = true;

    String err;
    if (!redis_utils::parse_redis_url(p_url, cfg, err)) {
        std::lock_guard<std::mutex> lock(pool_mutex_);
        last_error_ = err;
        return false;
    }

    std::lock_guard<std::mutex> lock(pool_mutex_);
    config_ = cfg;
    max_connections_ = std::max(1, p_max_connections);
    configured_ = true;
    closing_ = false;
    last_error_ = "";
    return true;
}

Ref<RedisClient> RedisPool::_create_client() {
    RedisConnectionConfig cfg_copy;
    {
        std::lock_guard<std::mutex> lock(pool_mutex_);
        cfg_copy = config_;
    }

    Ref<RedisClient> client;
    client.instantiate();
    if (!client->connect_with_config(cfg_copy)) {
        std::lock_guard<std::mutex> lock(pool_mutex_);
        last_error_ = client->get_last_error();
        return Ref<RedisClient>();
    }
    return client;
}

int RedisPool::warmup(int p_count) {
    int target = 0;
    {
        std::lock_guard<std::mutex> lock(pool_mutex_);
        if (!configured_ || closing_) {
            return 0;
        }
        int available_slots = max_connections_ - active_connections_ - static_cast<int>(idle_clients_.size());
        target = std::min(std::max(0, p_count), std::max(0, available_slots));
    }

    int created = 0;
    for (int i = 0; i < target; ++i) {
        Ref<RedisClient> client = _create_client();
        if (!client.is_valid()) {
            break;
        }
        std::lock_guard<std::mutex> lock(pool_mutex_);
        if (closing_) {
            client->disconnect_from_host();
            break;
        }
        idle_clients_.push_back(client);
        ++created;
    }
    pool_cv_.notify_all();
    return created;
}

Ref<RedisClient> RedisPool::acquire(int p_wait_timeout_ms) {
    bool should_create = false;
    Ref<RedisClient> client;

    {
        std::unique_lock<std::mutex> lock(pool_mutex_);
        if (!configured_ || closing_) {
            last_error_ = "RedisPool is not configured or is closing.";
            return Ref<RedisClient>();
        }

        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(std::max(1, p_wait_timeout_ms));

        while (true) {
            if (closing_) {
                return Ref<RedisClient>();
            }
            if (!idle_clients_.empty()) {
                client = idle_clients_.front();
                idle_clients_.pop_front();
                ++active_connections_;
                break;
            }
            if (active_connections_ < max_connections_) {
                // Reserve slot before performing network I/O outside the lock
                ++active_connections_;
                should_create = true;
                break;
            }
            if (pool_cv_.wait_until(lock, deadline) == std::cv_status::timeout) {
                last_error_ = "Timed out waiting for an available Redis connection from pool.";
                return Ref<RedisClient>();
            }
        }
    }

    if (should_create) {
        client = _create_client();
        if (!client.is_valid()) {
            std::lock_guard<std::mutex> lock(pool_mutex_);
            --active_connections_;
            pool_cv_.notify_one();
            return Ref<RedisClient>();
        }
        return client;
    }

    // Health check / reconnect if pooled client dropped
    if (client.is_valid() && !client->is_connected_to_server()) {
        if (!client->reconnect()) {
            std::lock_guard<std::mutex> lock(pool_mutex_);
            last_error_ = client->get_last_error();
            --active_connections_;
            pool_cv_.notify_one();
            return Ref<RedisClient>();
        }
    }
    return client;
}

void RedisPool::release(const Ref<RedisClient> &p_client) {
    std::lock_guard<std::mutex> lock(pool_mutex_);
    if (active_connections_ > 0) {
        --active_connections_;
    }

    if (p_client.is_valid()) {
        if (!closing_ && p_client->is_connected_to_server() &&
                static_cast<int>(idle_clients_.size()) + active_connections_ < max_connections_) {
            idle_clients_.push_back(p_client);
        } else {
            p_client->disconnect_from_host();
        }
    }
    pool_cv_.notify_one();
}

Ref<RedisResult> RedisPool::execute(const Array &p_args, int p_wait_timeout_ms) {
    Ref<RedisClient> client = acquire(p_wait_timeout_ms);
    if (!client.is_valid()) {
        return RedisResult::make_error(get_last_error().is_empty() ? "Failed to acquire Redis connection." : get_last_error());
    }
    Ref<RedisResult> res = client->command(p_args);
    release(client);
    return res;
}

void RedisPool::_ensure_workers_started() {
    std::lock_guard<std::mutex> lock(worker_mutex_);
    if (workers_started_) {
        return;
    }
    workers_stop_ = false;
    workers_started_ = true;

    int thread_count = std::min(std::max(1, get_max_connections()), 4);
    workers_.reserve(static_cast<size_t>(thread_count));
    for (int i = 0; i < thread_count; ++i) {
        workers_.emplace_back(&RedisPool::_worker_loop, this);
    }
}

void RedisPool::_stop_workers() {
    {
        std::lock_guard<std::mutex> lock(worker_mutex_);
        if (!workers_started_) {
            return;
        }
        workers_stop_ = true;
    }
    worker_cv_.notify_all();
    for (auto &t : workers_) {
        if (t.joinable()) {
            t.join();
        }
    }
    std::lock_guard<std::mutex> lock(worker_mutex_);
    workers_.clear();
    workers_started_ = false;
    while (!async_queue_.empty()) {
        PoolAsyncTask task = std::move(async_queue_.front());
        async_queue_.pop();
        if (task.future.is_valid()) {
            task.future->resolve(RedisResult::make_error("RedisPool closed before async task executed."));
        }
    }
}

void RedisPool::_worker_loop() {
    while (true) {
        PoolAsyncTask task;
        {
            std::unique_lock<std::mutex> lock(worker_mutex_);
            worker_cv_.wait(lock, [this]() { return workers_stop_ || !async_queue_.empty(); });
            if (workers_stop_ && async_queue_.empty()) {
                return;
            }
            task = std::move(async_queue_.front());
            async_queue_.pop();
        }

        if (!task.future.is_valid()) {
            continue;
        }

        Ref<RedisClient> client = acquire(5000);
        if (!client.is_valid()) {
            task.future->resolve(RedisResult::make_error(
                    get_last_error().is_empty() ? "Failed to acquire Redis connection." : get_last_error()));
            continue;
        }

        Ref<RedisResult> res = client->execute_raw(task.args);
        release(client);
        task.future->resolve(res);
    }
}

Ref<RedisFuture> RedisPool::execute_async(const Array &p_args) {
    _ensure_workers_started();
    Ref<RedisFuture> future;
    future.instantiate();

    {
        std::lock_guard<std::mutex> lock(worker_mutex_);
        PoolAsyncTask task;
        task.args = redis_utils::array_to_binary_args(p_args);
        task.future = future;
        async_queue_.push(std::move(task));
    }
    worker_cv_.notify_one();
    return future;
}

void RedisPool::close_all() {
    {
        std::lock_guard<std::mutex> lock(pool_mutex_);
        closing_ = true;
    }
    pool_cv_.notify_all();

    _stop_workers();

    std::deque<Ref<RedisClient>> to_close;
    {
        std::lock_guard<std::mutex> lock(pool_mutex_);
        to_close.swap(idle_clients_);
    }

    for (auto &client : to_close) {
        if (client.is_valid()) {
            client->disconnect_from_host();
        }
    }
}

int RedisPool::get_max_connections() const {
    std::lock_guard<std::mutex> lock(pool_mutex_);
    return max_connections_;
}

int RedisPool::get_active_count() const {
    std::lock_guard<std::mutex> lock(pool_mutex_);
    return active_connections_;
}

int RedisPool::get_idle_count() const {
    std::lock_guard<std::mutex> lock(pool_mutex_);
    return static_cast<int>(idle_clients_.size());
}

String RedisPool::get_last_error() const {
    std::lock_guard<std::mutex> lock(pool_mutex_);
    return last_error_;
}

} // namespace godot
