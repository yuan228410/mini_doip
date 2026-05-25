cmake_minimum_required(VERSION 3.20)
project(diag CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(DIAG_WITH_TLS     "Enable DoIP over TLS (requires OpenSSL)" OFF)
option(DIAG_BUILD_TOOLS  "Build doipctl & ecu_sim"                 ON)
option(DIAG_BUILD_TESTS  "Build unit & integration tests"          ON)
option(DIAG_BUILD_EXAMPLES "Build examples"                        ON)
option(DIAG_ENABLE_ASAN  "Enable AddressSanitizer"                 OFF)

include(${CMAKE_SOURCE_DIR}/cmake/warnings.cmake)
include(${CMAKE_SOURCE_DIR}/cmake/sanitizers.cmake)

# Platform detection
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(DIAG_PLATFORM_LINUX 1)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(DIAG_PLATFORM_MACOS 1)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    set(DIAG_PLATFORM_WINDOWS 1)
endif()

# ---------------- core ----------------
add_library(diag_core STATIC
    src/core/logger.cpp
    src/core/buffer.cpp
)
target_include_directories(diag_core PUBLIC include)
diag_apply_warnings(diag_core)
diag_apply_sanitizers(diag_core)

# ---------------- net -----------------
set(DIAG_NET_SRC
    src/net/socket.cpp
    src/net/timer.cpp
    src/net/async_io.cpp
)
if(DIAG_PLATFORM_LINUX)
    list(APPEND DIAG_NET_SRC src/net/reactor_epoll.cpp)
elseif(DIAG_PLATFORM_MACOS)
    list(APPEND DIAG_NET_SRC src/net/reactor_kqueue.cpp)
elseif(DIAG_PLATFORM_WINDOWS)
    list(APPEND DIAG_NET_SRC src/net/reactor_iocp.cpp)
endif()
if(DIAG_WITH_TLS)
    list(APPEND DIAG_NET_SRC src/net/tls_openssl.cpp)
else()
    list(APPEND DIAG_NET_SRC src/net/tls_stub.cpp)
endif()

add_library(diag_net STATIC ${DIAG_NET_SRC})
target_link_libraries(diag_net PUBLIC diag_core)
target_include_directories(diag_net PUBLIC include)
if(DIAG_PLATFORM_WINDOWS)
    target_link_libraries(diag_net PUBLIC ws2_32 mswsock)
endif()
if(DIAG_WITH_TLS)
    find_package(OpenSSL REQUIRED)
    target_link_libraries(diag_net PUBLIC OpenSSL::SSL OpenSSL::Crypto)
    target_compile_definitions(diag_net PUBLIC DIAG_WITH_TLS=1)
endif()
diag_apply_warnings(diag_net)
diag_apply_sanitizers(diag_net)

# ---------------- doip ----------------
add_library(diag_doip STATIC
    src/doip/codec.cpp
    src/doip/client.cpp
    src/doip/server.cpp
    src/doip/discovery.cpp
)
target_link_libraries(diag_doip PUBLIC diag_net)
diag_apply_warnings(diag_doip)
diag_apply_sanitizers(diag_doip)

# ---------------- uds -----------------
add_library(diag_uds STATIC
    src/uds/client.cpp
    src/uds/server.cpp
    src/uds/session.cpp
    src/uds/security.cpp
    src/uds/pdu.cpp
)
target_link_libraries(diag_uds PUBLIC diag_doip)
diag_apply_warnings(diag_uds)
diag_apply_sanitizers(diag_uds)

# ---------------- pcap ----------------
add_library(diag_pcap STATIC
    src/pcap/pcap.cpp
)
target_link_libraries(diag_pcap PUBLIC diag_core diag_doip)
diag_apply_warnings(diag_pcap)
diag_apply_sanitizers(diag_pcap)

# ---------------- tools ---------------
if(DIAG_BUILD_TOOLS)
    add_subdirectory(tools/doipctl)
    add_subdirectory(tools/ecu_sim)
endif()

# ---------------- examples ------------
if(DIAG_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

# ---------------- tests ---------------
if(DIAG_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
