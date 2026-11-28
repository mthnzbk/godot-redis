#include "register_types.h"

#include "redis_client.h"
#include "redis_future.h"
#include "redis_pipeline.h"
#include "redis_pool.h"
#include "redis_result.h"
#include "redis_subscriber.h"

#include <gdextension_interface.h>
#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/godot.hpp>

#ifdef _WIN32
#include <winsock2.h>
#endif

using namespace godot;

namespace {
#ifdef _WIN32
bool g_wsa_initialized = false;
#endif
} // namespace

void initialize_godot_redis_module(ModuleInitializationLevel p_level) {
    if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
        return;
    }

#ifdef _WIN32
    if (!g_wsa_initialized) {
        WSADATA wsa_data;
        if (WSAStartup(MAKEWORD(2, 2), &wsa_data) == 0) {
            g_wsa_initialized = true;
        }
    }
#endif

    GDREGISTER_CLASS(RedisResult);
    GDREGISTER_CLASS(RedisFuture);
    GDREGISTER_CLASS(RedisPipeline);
    GDREGISTER_CLASS(RedisClient);
    GDREGISTER_CLASS(RedisPool);
    GDREGISTER_CLASS(RedisSubscriber);
}

void uninitialize_godot_redis_module(ModuleInitializationLevel p_level) {
    if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
        return;
    }

#ifdef _WIN32
    if (g_wsa_initialized) {
        WSACleanup();
        g_wsa_initialized = false;
    }
#endif
}

extern "C" {
GDExtensionBool GDE_EXPORT godot_redis_library_init(
        GDExtensionInterfaceGetProcAddress p_get_proc_address,
        const GDExtensionClassLibraryPtr p_library,
        GDExtensionInitialization *r_initialization) {
    godot::GDExtensionBinding::InitObject init_obj(p_get_proc_address, p_library, r_initialization);

    init_obj.register_initializer(initialize_godot_redis_module);
    init_obj.register_terminator(uninitialize_godot_redis_module);
    init_obj.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);

    return init_obj.init();
}
}
