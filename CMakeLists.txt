cmake_minimum_required(VERSION 3.22)

if(POLICY CMP0091)
    cmake_policy(SET CMP0091 NEW)
endif()

# Use release MSVC runtime (/MD) across all configs (matching godot-cpp in RelWithDebInfo/Release)
# so Windows DLLs never depend on non-redistributable VCRUNTIME140D.dll / ucrtbased.dll (Error 126).
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL" CACHE STRING "MSVC runtime library" FORCE)
endif()

project(GodotRedis
    VERSION 1.0.0
    DESCRIPTION "High-performance Redis GDExtension for Godot 4 powered by C++17 and hiredis"
    LANGUAGES C CXX
)

# ------------------------------------------------------------------------------
# Build Options
# ------------------------------------------------------------------------------
option(GODOT_REDIS_USE_FETCHCONTENT "Automatically fetch godot-cpp and hiredis if thirdparty directories are missing" ON)
option(GODOT_REDIS_ENABLE_SSL "Enable TLS/SSL support via hiredis_ssl + OpenSSL" OFF)
set(GODOT_CPP_BRANCH "4.3" CACHE STRING "godot-cpp branch/tag to fetch when using FetchContent (e.g. 4.3, 4.4, 4.5, godot-4.3-stable)")
set(HIREDIS_TAG "v1.3.0" CACHE STRING "hiredis git tag to fetch when using FetchContent")

# Target build type for Godot GDExtension (template_debug / template_release)
if(NOT DEFINED GODOTCPP_TARGET)
    if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "MinSizeRel")
        set(GODOTCPP_TARGET "template_release" CACHE STRING "Godot target" FORCE)
    else()
        set(GODOTCPP_TARGET "template_debug" CACHE STRING "Godot target" FORCE)
    endif()
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include(FetchContent)

# ------------------------------------------------------------------------------
# Platform & Output Naming (matches addons/godot_redis/godot_redis.gdextension)
# ------------------------------------------------------------------------------
if(WIN32)
    set(GODOT_REDIS_PLATFORM "windows")
elseif(APPLE)
    set(GODOT_REDIS_PLATFORM "macos")
elseif(ANDROID)
    set(GODOT_REDIS_PLATFORM "android")
elseif(UNIX)
    set(GODOT_REDIS_PLATFORM "linux")
else()
    set(GODOT_REDIS_PLATFORM "unknown")
endif()

if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64|ARM64")
    set(GODOT_REDIS_ARCH "arm64")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|amd64")
    set(GODOT_REDIS_ARCH "x86_64")
else()
    set(GODOT_REDIS_ARCH "${CMAKE_SYSTEM_PROCESSOR}")
endif()

if(GODOTCPP_TARGET STREQUAL "template_release")
    set(GODOT_REDIS_BUILD_SUFFIX "release")
else()
    set(GODOT_REDIS_BUILD_SUFFIX "debug")
endif()

set(GODOT_REDIS_OUTPUT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/addons/godot_redis/bin/${GODOT_REDIS_PLATFORM}")

# ------------------------------------------------------------------------------
# 1. godot-cpp Dependency
# ------------------------------------------------------------------------------
set(GODOTCPP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GODOTCPP_DISABLE_EXCEPTIONS OFF CACHE BOOL "" FORCE)
set(GODOTCPP_USE_STATIC_CPP ON CACHE BOOL "" FORCE)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/godot-cpp/CMakeLists.txt")
    message(STATUS "[GodotRedis] Using local thirdparty/godot-cpp")
    add_subdirectory(thirdparty/godot-cpp)
elseif(GODOT_REDIS_USE_FETCHCONTENT)
    message(STATUS "[GodotRedis] Fetching godot-cpp (${GODOT_CPP_BRANCH}) via FetchContent...")
    FetchContent_Declare(
        godot-cpp
        GIT_REPOSITORY https://github.com/godotengine/godot-cpp.git
        GIT_TAG        ${GODOT_CPP_BRANCH}
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(godot-cpp)
else()
    message(FATAL_ERROR "thirdparty/godot-cpp not found. Initialize submodules or enable GODOT_REDIS_USE_FETCHCONTENT.")
endif()

# ------------------------------------------------------------------------------
# 2. hiredis Dependency (Static Library -> Zero external DLLs!)
# ------------------------------------------------------------------------------
set(_SAVED_BUILD_SHARED_LIBS "${BUILD_SHARED_LIBS}")
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build hiredis as static library" FORCE)
set(DISABLE_TESTS ON CACHE BOOL "Disable hiredis tests" FORCE)
set(ENABLE_EXAMPLES OFF CACHE BOOL "Disable hiredis examples" FORCE)
set(ENABLE_SSL ${GODOT_REDIS_ENABLE_SSL} CACHE BOOL "Enable hiredis SSL support" FORCE)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/hiredis/CMakeLists.txt")
    message(STATUS "[GodotRedis] Using local thirdparty/hiredis")
    add_subdirectory(thirdparty/hiredis)
    set(HIREDIS_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/hiredis")
elseif(GODOT_REDIS_USE_FETCHCONTENT)
    message(STATUS "[GodotRedis] Fetching hiredis (${HIREDIS_TAG}) via FetchContent...")
    FetchContent_Declare(
        hiredis
        GIT_REPOSITORY https://github.com/redis/hiredis.git
        GIT_TAG        ${HIREDIS_TAG}
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(hiredis)
    set(HIREDIS_INCLUDE_DIR "${hiredis_SOURCE_DIR}")
else()
    message(FATAL_ERROR "thirdparty/hiredis not found. Initialize submodules or enable GODOT_REDIS_USE_FETCHCONTENT.")
endif()

if(DEFINED _SAVED_BUILD_SHARED_LIBS AND NOT "${_SAVED_BUILD_SHARED_LIBS}" STREQUAL "")
    set(BUILD_SHARED_LIBS "${_SAVED_BUILD_SHARED_LIBS}" CACHE BOOL "" FORCE)
else()
    unset(BUILD_SHARED_LIBS CACHE)
endif()

# ------------------------------------------------------------------------------
# 3. GodotRedis GDExtension Shared Library
# ------------------------------------------------------------------------------
set(GODOT_REDIS_SOURCES
    src/register_types.cpp
    src/redis_utils.cpp
    src/redis_result.cpp
    src/redis_future.cpp
    src/redis_pipeline.cpp
    src/redis_client.cpp
    src/redis_pool.cpp
    src/redis_subscriber.cpp
)

set(GODOT_REDIS_HEADERS
    src/register_types.h
    src/redis_utils.h
    src/redis_result.h
    src/redis_future.h
    src/redis_pipeline.h
    src/redis_client.h
    src/redis_pool.h
    src/redis_subscriber.h
)

add_library(godot_redis SHARED ${GODOT_REDIS_SOURCES} ${GODOT_REDIS_HEADERS})

target_include_directories(godot_redis PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${HIREDIS_INCLUDE_DIR}"
)

# Link godot-cpp
if(TARGET godot::cpp)
    target_link_libraries(godot_redis PRIVATE godot::cpp)
else()
    target_link_libraries(godot_redis PRIVATE godot-cpp)
endif()

# Link static hiredis
if(TARGET hiredis::hiredis_static)
    target_link_libraries(godot_redis PRIVATE hiredis::hiredis_static)
elseif(TARGET hiredis_static)
    target_link_libraries(godot_redis PRIVATE hiredis_static)
else()
    target_link_libraries(godot_redis PRIVATE hiredis)
endif()

# Optional TLS/SSL support
if(GODOT_REDIS_ENABLE_SSL)
    target_compile_definitions(godot_redis PRIVATE GODOT_REDIS_ENABLE_SSL=1)
    if(TARGET hiredis::hiredis_ssl_static)
        target_link_libraries(godot_redis PRIVATE hiredis::hiredis_ssl_static)
    elseif(TARGET hiredis_ssl_static)
        target_link_libraries(godot_redis PRIVATE hiredis_ssl_static)
    else()
        target_link_libraries(godot_redis PRIVATE hiredis_ssl)
    endif()
endif()

# Platform libraries
if(WIN32)
    target_link_libraries(godot_redis PRIVATE ws2_32 crypt32)
    target_compile_definitions(godot_redis PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
elseif(UNIX AND NOT APPLE)
    find_package(Threads REQUIRED)
    target_link_libraries(godot_redis PRIVATE Threads::Threads)
endif()

# Compiler warnings & optimization
if(MSVC)
    target_compile_options(godot_redis PRIVATE /W4 /EHsc /utf-8)
    # Match godot-cpp's /MD release runtime (avoids LNK2038 and Error 126 missing *D.dll)
    set_property(TARGET godot_redis PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
    foreach(_hr_target IN ITEMS hiredis hiredis_static)
        if(TARGET ${_hr_target})
            set_property(TARGET ${_hr_target} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
        endif()
    endforeach()
else()
    target_compile_options(godot_redis PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# Output naming: libgodot_redis.<platform>.<debug|release>.<arch>.<ext>
set(GODOT_REDIS_LIB_NAME "libgodot_redis.${GODOT_REDIS_PLATFORM}.${GODOT_REDIS_BUILD_SUFFIX}.${GODOT_REDIS_ARCH}")
if(APPLE)
    set(GODOT_REDIS_LIB_NAME "libgodot_redis.macos.${GODOT_REDIS_BUILD_SUFFIX}")
endif()

set_target_properties(godot_redis PROPERTIES
    PREFIX ""
    OUTPUT_NAME "${GODOT_REDIS_LIB_NAME}"
    RUNTIME_OUTPUT_DIRECTORY "${GODOT_REDIS_OUTPUT_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${GODOT_REDIS_OUTPUT_DIR}"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
)

# Avoid MSVC Debug/Release subdirectories inside addons/godot_redis/bin/<platform>
foreach(CFG IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(godot_redis PROPERTIES
        "RUNTIME_OUTPUT_DIRECTORY_${CFG}" "${GODOT_REDIS_OUTPUT_DIR}"
        "LIBRARY_OUTPUT_DIRECTORY_${CFG}" "${GODOT_REDIS_OUTPUT_DIR}"
        "ARCHIVE_OUTPUT_DIRECTORY_${CFG}" "${CMAKE_BINARY_DIR}/lib/${CFG}"
    )
endforeach()

# Also copy the compiled binary into demo/addons/godot_redis/bin/<platform> for instant demo testing
add_custom_command(TARGET godot_redis POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_SOURCE_DIR}/demo/addons/godot_redis/bin/${GODOT_REDIS_PLATFORM}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:godot_redis>"
        "${CMAKE_CURRENT_SOURCE_DIR}/demo/addons/godot_redis/bin/${GODOT_REDIS_PLATFORM}/$<TARGET_FILE_NAME:godot_redis>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/addons/godot_redis/godot_redis.gdextension"
        "${CMAKE_CURRENT_SOURCE_DIR}/demo/addons/godot_redis/godot_redis.gdextension"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/addons/godot_redis/plugin.cfg"
        "${CMAKE_CURRENT_SOURCE_DIR}/demo/addons/godot_redis/plugin.cfg"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/addons/godot_redis/plugin.gd"
        "${CMAKE_CURRENT_SOURCE_DIR}/demo/addons/godot_redis/plugin.gd"
    COMMENT "[GodotRedis] Synced compiled extension binary to demo/addons/godot_redis/"
)
