#ifndef GODOT_REDIS_RESULT_H
#define GODOT_REDIS_RESULT_H

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace godot {

class RedisResult : public RefCounted {
    GDCLASS(RedisResult, RefCounted)

public:
    enum ReplyType {
        REPLY_NIL = 0,
        REPLY_STRING = 1,
        REPLY_ARRAY = 2,
        REPLY_INTEGER = 3,
        REPLY_STATUS = 4,
        REPLY_ERROR = 5,
        REPLY_DOUBLE = 6,
        REPLY_BOOL = 7,
        REPLY_MAP = 8,
        REPLY_SET = 9
    };

private:
    bool ok = false;
    ReplyType reply_type = REPLY_NIL;
    Variant value;
    PackedByteArray raw_bytes;
    String error_message;

protected:
    static void _bind_methods();

public:
    RedisResult() = default;
    ~RedisResult() override = default;

    // Factory helpers for internal C++ use
    static Ref<RedisResult> make_error(const String &p_message);
    static Ref<RedisResult> make_nil();
    static Ref<RedisResult> make_ok(ReplyType p_type, const Variant &p_value, const PackedByteArray &p_raw = PackedByteArray());

    // Property getters/setters
    bool is_ok() const { return ok; }
    void set_ok(bool p_ok) { ok = p_ok; }

    ReplyType get_type() const { return reply_type; }
    void set_type(ReplyType p_type) { reply_type = p_type; }

    Variant get_value() const { return value; }
    void set_value(const Variant &p_value) { value = p_value; }

    PackedByteArray get_raw_bytes() const { return raw_bytes; }
    void set_raw_bytes(const PackedByteArray &p_bytes) { raw_bytes = p_bytes; }

    String get_error_message() const { return error_message; }
    void set_error_message(const String &p_error) { error_message = p_error; }

    // Convenience typed helpers for GDScript
    bool is_nil() const { return reply_type == REPLY_NIL; }
    bool has_error() const { return !ok || reply_type == REPLY_ERROR; }

    String as_string(const String &p_default = String()) const;
    int64_t as_int(int64_t p_default = 0) const;
    double as_float(double p_default = 0.0) const;
    bool as_bool(bool p_default = false) const;
    Array as_array() const;
    Dictionary as_dict() const;
    PackedByteArray as_bytes() const;

    String _to_string() const;
};

} // namespace godot

VARIANT_ENUM_CAST(godot::RedisResult::ReplyType);

#endif // GODOT_REDIS_RESULT_H
