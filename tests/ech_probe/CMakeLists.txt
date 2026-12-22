cmake_minimum_required(VERSION 3.16)
project(ech_probe C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT DEFINED ENV{DEVKITPRO})
    message(FATAL_ERROR "DEVKITPRO not set — run via scripts/build_ech_probe.sh in WSL")
endif()

# BoringSSL Switch 静态库（单线程宏构建，见 docs/boringssl-scripts/bs_cross_build_st.sh）
set(BSSL_DIR "$ENV{HOME}/bs-build/boringssl-main" CACHE PATH "BoringSSL source tree (for include/)")
set(BSSL_LIBDIR "${BSSL_DIR}/build-nx-st" CACHE PATH "BoringSSL switch static libs")

if(NOT EXISTS "${BSSL_LIBDIR}/libssl.a")
    message(FATAL_ERROR "Missing ${BSSL_LIBDIR}/libssl.a — run docs/boringssl-scripts/bs_cross_build_st.sh in WSL first")
endif()

add_executable(ech_probe
    main.cpp
    shims.c
)

# 与 BoringSSL 库构建保持一致的线程配置（单线程宏，库与头文件必须同口径）
target_compile_definitions(ech_probe PRIVATE
    OPENSSL_NO_THREADS_CORRUPT_MEMORY_AND_LEAK_SECRETS_IF_THREADED
)
target_include_directories(ech_probe PRIVATE "${BSSL_DIR}/include")
target_link_directories(ech_probe PRIVATE "${BSSL_LIBDIR}")
target_link_libraries(ech_probe PRIVATE ssl crypto nx m)

# ---- .nro 打包 ----
find_program(NX_ELF2NRO_EXE NAMES elf2nro HINTS "$ENV{DEVKITPRO}/tools/bin")
find_program(NX_NACPTOOL_EXE NAMES nacptool HINTS "$ENV{DEVKITPRO}/tools/bin")

set(KAZUMI_ICON "${CMAKE_CURRENT_SOURCE_DIR}/../../src/resources/icon.jpg")
set(PROBE_NRO "KazumiNX-ech-probe.nro")

add_custom_target(${PROBE_NRO} ALL
    DEPENDS ech_probe
    COMMAND ${NX_NACPTOOL_EXE} --create "KazumiNX ECH Probe" "KazumiNX" "0.1.0"
            "${CMAKE_CURRENT_BINARY_DIR}/probe.nacp"
    COMMAND ${NX_ELF2NRO_EXE} $<TARGET_FILE:ech_probe>
            "${CMAKE_CURRENT_BINARY_DIR}/${PROBE_NRO}"
            --icon=${KAZUMI_ICON}
            --nacp="${CMAKE_CURRENT_BINARY_DIR}/probe.nacp"
    COMMENT "Packing ${PROBE_NRO}"
)
