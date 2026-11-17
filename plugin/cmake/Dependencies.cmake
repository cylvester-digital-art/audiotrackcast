# Third-party code, fetched at configure time into build/_deps.
#
#   JUCE            plugin framework (VST3 / AU / Standalone)
#   Opus            audio codec
#   Mbed TLS        TLS for the signaling WebSocket and DTLS for WebRTC
#                   (statically linked, so the plugin has no system deps)
#   libdatachannel  WebRTC peer connections + WebSocket client
#   QR-Code-generator  QR code in the plugin window

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

# Everything below is linked statically into the plugin binary.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

FetchContent_Declare(juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.15
    GIT_SHALLOW    TRUE)

FetchContent_Declare(opus
    GIT_REPOSITORY https://github.com/xiph/opus.git
    GIT_TAG        v1.5.2
    GIT_SHALLOW    TRUE)

FetchContent_Declare(mbedtls
    URL https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.7/mbedtls-3.6.7.tar.bz2
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)

FetchContent_Declare(libdatachannel
    GIT_REPOSITORY https://github.com/paullouisageneau/libdatachannel.git
    GIT_TAG        v0.24.6
    GIT_SHALLOW    TRUE
    GIT_SUBMODULES deps/plog deps/usrsctp deps/libjuice deps/libsrtp deps/json)

FetchContent_Declare(qrcodegen
    GIT_REPOSITORY https://github.com/nayuki/QR-Code-generator.git
    GIT_TAG        v1.8.0
    GIT_SHALLOW    TRUE)

# --- Opus
set(OPUS_BUILD_SHARED_LIBRARY OFF CACHE BOOL "" FORCE)
set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
# Opus picks SIMD code per CPU at configure time, which cannot work for a
# universal (arm64 + x86_64) macOS build. Plain C is plenty fast for one
# stereo stream.
list(LENGTH CMAKE_OSX_ARCHITECTURES audiotrackcast_arch_count)
if(APPLE AND audiotrackcast_arch_count GREATER 1)
    set(OPUS_DISABLE_INTRINSICS ON CACHE BOOL "" FORCE)
endif()

# --- Mbed TLS
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
# Keep install rules: libSRTP's export set references these targets.
set(DISABLE_PACKAGE_CONFIG_AND_INSTALL OFF CACHE BOOL "" FORCE)

# --- libdatachannel
set(USE_MBEDTLS ON CACHE BOOL "" FORCE)
set(NO_EXAMPLES ON CACHE BOOL "" FORCE)
set(NO_TESTS ON CACHE BOOL "" FORCE)
set(NO_WEBSOCKET OFF CACHE BOOL "" FORCE)
set(NO_MEDIA OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(juce opus mbedtls)

# WebRTC media needs DTLS-SRTP, which Mbed TLS leaves off by default. PUBLIC so
# every target that includes Mbed TLS headers sees the same configuration.
foreach(target IN ITEMS mbedtls mbedx509 mbedcrypto)
    target_compile_definitions(${target} PUBLIC
        "MBEDTLS_USER_CONFIG_FILE=\"${CMAKE_CURRENT_LIST_DIR}/mbedtls_user_config.h\"")
endforeach()

# libdatachannel and its bundled libSRTP look for Mbed TLS via find_package;
# our cmake/FindMbedTLS.cmake (searched first) points them at the targets we
# just built instead of a system install.
list(PREPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}")
set(CMAKE_DISABLE_FIND_PACKAGE_OpenSSL TRUE)

# libSRTP treats warnings as errors by default.
set(BUILD_WITH_WARNINGS OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(libdatachannel qrcodegen)

add_library(qrcodegen STATIC "${qrcodegen_SOURCE_DIR}/cpp/qrcodegen.cpp")
target_include_directories(qrcodegen PUBLIC "${qrcodegen_SOURCE_DIR}/cpp")

# Treat third-party headers as system headers (no warnings from them).
set_target_properties(datachannel-static PROPERTIES SYSTEM TRUE)

# cpp-httplib: the small web server for Local mode (single header, MIT).
# SOURCE_SUBDIR points at a folder without a CMakeLists.txt, so only the
# sources are downloaded and none of its optional TLS/zlib setup runs.
FetchContent_Declare(httplib
    URL https://github.com/yhirose/cpp-httplib/archive/refs/tags/v0.64.0.tar.gz
    URL_HASH SHA256=1ada413782af5e67e80452c39b7c90beb6fa4fc8341e18c0896bf95684b9a620
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR header-only)
FetchContent_MakeAvailable(httplib)

add_library(httplib INTERFACE)
target_include_directories(httplib SYSTEM INTERFACE "${httplib_SOURCE_DIR}")
