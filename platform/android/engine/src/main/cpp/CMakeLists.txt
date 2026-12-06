cmake_minimum_required(VERSION 3.24)

project(nuvio_engine_android LANGUAGES C CXX)

get_filename_component(NUVIO_ENGINE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../../../.." ABSOLUTE)

# Apply to the core and all static dependencies, not just the JNI target.
add_compile_options(
    "-ffile-prefix-map=${NUVIO_ENGINE_ROOT}=/usr/src/nuvio-engine"
    "-fdebug-prefix-map=${NUVIO_ENGINE_ROOT}=/usr/src/nuvio-engine"
    "-fdebug-compilation-dir=/usr/src/nuvio-engine/build"
)
# The NDK sysroot headers appear in debug info (and so in the unstripped link
# output the GNU build-id is computed from). Its location differs per machine.
foreach(nuvio_ndk_path IN ITEMS "${ANDROID_NDK}" "${CMAKE_ANDROID_NDK}")
    if(nuvio_ndk_path)
        get_filename_component(nuvio_ndk_real "${nuvio_ndk_path}" REALPATH)
        foreach(nuvio_ndk_root IN ITEMS "${nuvio_ndk_path}" "${nuvio_ndk_real}")
            add_compile_options(
                "-ffile-prefix-map=${nuvio_ndk_root}=/opt/android-ndk"
                "-fdebug-prefix-map=${nuvio_ndk_root}=/opt/android-ndk"
            )
        endforeach()
    endif()
endforeach()

set(NUVIO_ENGINE_BUILD_SHARED ON CACHE BOOL "" FORCE)
set(NUVIO_ENGINE_ENABLE_LIBTORRENT ON CACHE BOOL "" FORCE)
set(NUVIO_ENGINE_BUILD_TESTS OFF CACHE BOOL "" FORCE)

set(NUVIO_OPENSSL_ROOT
    "${NUVIO_ENGINE_ROOT}/platform/android/.deps/openssl-3.5.10/install/${ANDROID_ABI}"
)
set(OPENSSL_ROOT_DIR "${NUVIO_OPENSSL_ROOT}" CACHE PATH "" FORCE)
set(OPENSSL_INCLUDE_DIR "${NUVIO_OPENSSL_ROOT}/include" CACHE PATH "" FORCE)
set(OPENSSL_SSL_LIBRARY "${NUVIO_OPENSSL_ROOT}/lib/libssl.a" CACHE FILEPATH "" FORCE)
set(OPENSSL_CRYPTO_LIBRARY "${NUVIO_OPENSSL_ROOT}/lib/libcrypto.a" CACHE FILEPATH "" FORCE)
set(OPENSSL_USE_STATIC_LIBS TRUE CACHE BOOL "" FORCE)
# FindOpenSSL must not append the host's pkg-config static dependencies
# (e.g. brotli/zstd) when resolving our private Android OpenSSL archives.
set(CMAKE_DISABLE_FIND_PACKAGE_PkgConfig TRUE)

add_subdirectory("${NUVIO_ENGINE_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/nuvio-engine-core")

target_sources(nuvio_engine PRIVATE jni_bridge.cpp)
target_include_directories(nuvio_engine PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_link_options(
    nuvio_engine
    PRIVATE
        "-Wl,-z,max-page-size=16384"
        "-Wl,--version-script=${CMAKE_CURRENT_LIST_DIR}/exports.map"
        "-Wl,--exclude-libs,ALL"
)
