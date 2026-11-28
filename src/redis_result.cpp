#include "redis_result.h"

#include <godot_cpp/core/class_db.hpp>

namespace godot {

void RedisResult::_bind_methods() {
    BIND_ENUM_CONSTANT(REPLY_NIL);
    BIND_ENUM_CONSTANT(REPLY_STRING);
    BIND_ENUM_CONSTANT(REPLY_ARRAY);
    BIND_ENUM_CONSTANT(REPLY_INTEGER);
    BIND_ENUM_CONSTANT(REPLY_STATUS);
    BIND_ENUM_CONSTANT(REPLY_ERROR);
    BIND_ENUM_CONSTANT(REPLY_DOUBLE);
    BIND_ENUM_CONSTANT(REPLY_BOOL);
    BIND_ENUM_CONSTANT(REPLY_MAP);
    BIND_ENUM_CONSTANT(REPLY_SET);

    ClassDB::bind_method(D_METHOD("is_ok"), &RedisResult::is_ok);
    ClassDB::bind_method(D_METHOD("set_ok", "ok"), &RedisResult::set_ok);
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "ok"), "set_ok", "is_ok");

    ClassDB::bind_method(D_METHOD("get_type"), &RedisResult::get_type);
    ClassDB::bind_method(D_METHOD("set_type", "type"), &RedisResult::set_type);
    ADD_PROPERTY(PropertyInfo(Variant::INT, "type", PROPERTY_HINT_ENUM, "Nil,String,Array,Integer,Status,Error,Double,Bool,Map,Set"), "set_type", "get_type");

    ClassDB::bind_method(D_METHOD("get_value"), &RedisResult::get_value);
    ClassDB::bind_method(D_METHOD("set_value", "value"), &RedisResult::set_value);
    ADD_PROPERTY(PropertyInfo(Variant::NIL, "value", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_NIL_IS_VARIANT), "set_value", "get_value");

    ClassDB::bind_method(D_METHOD("get_raw_bytes"), &RedisResult::get_raw_bytes);
    ClassDB::bind_method(D_METHOD("set_raw_bytes", "bytes"), &RedisResult::set_raw_bytes);
    ADD_PROPERTY(PropertyInfo(Variant::PACKED_BYTE_ARRAY, "raw_bytes"), "set_raw_bytes", "get_raw_bytes");

    ClassDB::bind_method(D_METHOD("get_error_message"), &RedisResult::get_error_message);
    ClassDB::bind_method(D_METHOD("set_error_message", "message"), &RedisResult::set_error_message);
    ADD_PROPERTY(PropertyInfo(Variant::STRING, "error_message"), "set_error_message", "get_error_message");

    ClassDB::bind_method(D_METHOD("is_nil"), &RedisResult::is_nil);
    ClassDB::bind_method(D_METHOD("has_error"), &RedisResult::has_error);
    ClassDB::bind_method(D_METHOD("as_string", "default_value"), &RedisResult::as_string, DEFVAL(String()));
    ClassDB::bind_method(D_METHOD("as_int", "default_value"), &RedisResult::as_int, DEFVAL(0));
    ClassDB::bind_method(D_METHOD("as_float", "default_value"), &RedisResult::as_float, DEFVAL(0.0));
    ClassDB::bind_method(D_METHOD("as_bool", "default_value"), &RedisResult::as_bool, DEFVAL(false));
    ClassDB::bind_method(D_METHOD("as_array"), &RedisResult::as_array);
    ClassDB::bind_method(D_METHOD("as_dict"), &RedisResult::as_dict);
    ClassDB::bind_method(D_METHOD("as_bytes"), &RedisResult::as_bytes);
}

Ref<RedisResult> RedisResult::make_error(const String &p_message) {
    Ref<RedisResult> res;
    res.instantiate();
    res->ok = false;
    res->reply_type = REPLY_ERROR;
    res->error_message = p_message;
    return res;
}

Ref<RedisResult> RedisResult::make_nil() {
    Ref<RedisResult> res;
    res.instantiate();
    res->ok = true;
    res->reply_type = REPLY_NIL;
    res->value = Variant();
    return res;
}

Ref<RedisResult> RedisResult::make_ok(ReplyType p_type, const Variant &p_value, const PackedByteArray &p_raw) {
    Ref<RedisResult> res;
    res.instantiate();
    res->ok = true;
    res->reply_type = p_type;
    res->value = p_value;
    res->raw_bytes = p_raw;
    return res;
}

String RedisResult::as_string(const String &p_default) const {
    if (!ok || reply_type == REPLY_NIL) {
        return p_default;
    }
    if (value.get_type() == Variant::STRING) {
        return value;
    }
    return String(value);
}

int64_t RedisResult::as_int(int64_t p_default) const {
    if (!ok || reply_type == REPLY_NIL) {
        return p_default;
    }
    switch (value.get_type()) {
        case Variant::INT:
            return static_cast<int64_t>(value);
        case Variant::FLOAT:
            return static_cast<int64_t>(static_cast<double>(value));
        case Variant::BOOL:
            return static_cast<bool>(value) ? 1 : 0;
        case Variant::STRING: {
            String s = value;
            if (s.is_valid_int()) {
                return s.to_int();
            }
            return p_default;
        }
        default:
            return p_default;
    }
}

double RedisResult::as_float(double p_default) const {
    if (!ok || reply_type == REPLY_NIL) {
        return p_default;
    }
    switch (value.get_type()) {
        case Variant::FLOAT:
            return static_cast<double>(value);
        case Variant::INT:
            return static_cast<double>(static_cast<int64_t>(value));
        case Variant::STRING: {
            String s = value;
            if (s.is_valid_float()) {
                return s.to_float();
            }
            return p_default;
        }
        default:
            return p_default;
    }
}

bool RedisResult::as_bool(bool p_default) const {
    if (!ok || reply_type == REPLY_NIL) {
        return p_default;
    }
    switch (value.get_type()) {
        case Variant::BOOL:
            return static_cast<bool>(value);
        case Variant::INT:
            return static_cast<int64_t>(value) != 0;
        case Variant::STRING: {
            String s = String(value).to_lower().strip_edges();
            if (s == "1" || s == "true" || s == "ok" || s == "yes") {
                return true;
            }
            if (s == "0" || s == "false" || s == "no" || s.is_empty()) {
                return false;
            }
            return p_default;
        }
        default:
            return p_default;
    }
}

Array RedisResult::as_array() const {
    if (!ok) {
        return Array();
    }
    if (value.get_type() == Variant::ARRAY) {
        return value;
    }
    return Array();
}

Dictionary RedisResult::as_dict() const {
    if (!ok) {
        return Dictionary();
    }
    if (value.get_type() == Variant::DICTIONARY) {
        return value;
    }
    // Convert flat key-value RESP2 array (e.g. HGETALL, ZRANGE WITHSCORES) into a Dictionary
    if (value.get_type() == Variant::ARRAY) {
        Array arr = value;
        Dictionary dict;
        for (int64_t i = 0; i + 1 < arr.size(); i += 2) {
            dict[arr[i]] = arr[i + 1];
        }
        return dict;
    }
    return Dictionary();
}

PackedByteArray RedisResult::as_bytes() const {
    if (!ok) {
        return PackedByteArray();
    }
    if (!raw_bytes.is_empty()) {
        return raw_bytes;
    }
    if (value.get_type() == Variant::STRING) {
        return String(value).to_utf8_buffer();
    }
    return PackedByteArray();
}

String RedisResult::_to_string() const {
    if (!ok) {
        return String("RedisResult(ERROR: ") + error_message + String(")");
    }
    if (reply_type == REPLY_NIL) {
        return String("RedisResult(NIL)");
    }
    return String("RedisResult(OK, value=") + String(value) + String(")");
}

} // namespace godot
