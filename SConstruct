#!/usr/bin/env python
"""
Optional SCons build script for GodotRedis GDExtension.
Requires thirdparty/godot-cpp and thirdparty/hiredis to be checked out.
For automatic dependency fetching, use CMake (recommended):
    cmake --preset windows-debug && cmake --build --preset windows-debug
"""
import os
import sys

godot_cpp_path = "thirdparty/godot-cpp"
hiredis_path = "thirdparty/hiredis"

if not os.path.exists(os.path.join(godot_cpp_path, "SConstruct")):
    print("ERROR: thirdparty/godot-cpp not found.")
    print("Run: git clone -b 4.3 https://github.com/godotengine/godot-cpp.git thirdparty/godot-cpp")
    sys.exit(1)

if not os.path.exists(os.path.join(hiredis_path, "hiredis.c")):
    print("ERROR: thirdparty/hiredis not found.")
    print("Run: git clone -b v1.3.0 https://github.com/redis/hiredis.git thirdparty/hiredis")
    sys.exit(1)

env = SConscript(os.path.join(godot_cpp_path, "SConstruct"))

# Build static hiredis C sources
hiredis_sources = [
    os.path.join(hiredis_path, f)
    for f in [
        "alloc.c",
        "async.c",
        "hiredis.c",
        "net.c",
        "read.c",
        "sds.c",
        "sockcompat.c",
    ]
]

hiredis_env = env.Clone()
hiredis_env.Append(CPPPATH=[hiredis_path])
if env["platform"] == "windows":
    hiredis_env.Append(CPPDEFINES=["WIN32_LEAN_AND_MEAN", "_CRT_SECURE_NO_WARNINGS"])

hiredis_lib = hiredis_env.StaticLibrary(
    target=os.path.join("build", "scons_hiredis", "hiredis"),
    source=hiredis_sources,
)

# Build GodotRedis GDExtension
env.Append(CPPPATH=["src/", hiredis_path])
if env["platform"] == "windows":
    env.Append(CPPDEFINES=["WIN32_LEAN_AND_MEAN", "NOMINMAX", "_CRT_SECURE_NO_WARNINGS"])
    env.Append(LIBS=["ws2_32", "crypt32"])
    if not env.get("use_mingw", False):
        env.Append(CCFLAGS=["/EHsc", "/utf-8"])

sources = Glob("src/*.cpp")

target_suffix = "release" if env["target"] == "template_release" else "debug"
platform = env["platform"]
arch = env["arch"]

if platform == "macos":
    lib_name = "addons/godot_redis/bin/macos/libgodot_redis.macos.{}{}".format(
        target_suffix, env["SHLIBSUFFIX"]
    )
else:
    lib_name = "addons/godot_redis/bin/{}/libgodot_redis.{}.{}.{}{}".format(
        platform, platform, target_suffix, arch, env["SHLIBSUFFIX"]
    )

library = env.SharedLibrary(target=lib_name, source=sources + [hiredis_lib])
Default(library)
