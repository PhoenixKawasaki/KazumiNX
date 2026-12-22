// ECH 阶段1 shim：newlib getentropy → Switch 硬件随机数。
//
// 背景（docs/boringssl-switch-research.md §2.2-A）：BoringSSL 的 CRYPTO_sysrand
// 在 __SWITCH__ 上落到 getentropy() 路线；devkitA64 newlib 的 libc.a
// sysgetentropy.o 定义 getentropy() 并转调 _getentropy_r，而后者无任何实现
// （getentropyr.o 为空成员，nm 实测确认）。
//
// 因此这里必须提供 _getentropy_r（struct _reent*, void*, size_t）。
// 不能覆盖 getentropy：newlib arc4random（chacha）也引用 getentropy，
// 若强行定义会拉入 sysgetentropy.o 造成重复符号。
//
// 随机源优先级：splGetRandomBytes → csrngGetRandomBytes → envGetRandomSeed
// （env 为每启动固定种子的弱熵扩展，仅探针兜底；正式集成应改为硬失败）。
#include <reent.h>
#include <stddef.h>
#include <stdint.h>

#include <switch.h>

static int g_rng_path = 0;  // 0=未初始化 1=spl 2=csrng 3=env 兜底

int nx_random_init(void) {
    if (R_SUCCEEDED(splInitialize())) {
        g_rng_path = 1;
    } else if (R_SUCCEEDED(csrngInitialize())) {
        g_rng_path = 2;
    } else {
        g_rng_path = 3;
    }
    return g_rng_path;
}

int nx_random_path(void) { return g_rng_path; }

static void fill_from_env_seed(uint8_t* p, size_t len) {
    u64 seed[2];
    envGetRandomSeed(seed);
    uint64_t s = seed[0] ^ (seed[1] << 1) ^ 0x9E3779B97F4A7C15ull;
    if (s == 0) s = 0xDEADBEEFCAFEF00Dull;
    while (len--) {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        *p++ = (uint8_t)(s & 0xFF);
    }
}

static int nx_fill_random(uint8_t* p, size_t len) {
    if (g_rng_path == 0) nx_random_init();
    if (g_rng_path == 1 && R_SUCCEEDED(splGetRandomBytes(p, len))) return 0;
    if (g_rng_path == 2 && R_SUCCEEDED(csrngGetRandomBytes(p, len))) return 0;
    if (g_rng_path == 1 || g_rng_path == 2) {
        // 初始化时可用但本次调用失败：切换到另一条硬件路径重试一次
        if (g_rng_path == 1 && R_SUCCEEDED(csrngInitialize()) &&
            R_SUCCEEDED(csrngGetRandomBytes(p, len))) {
            return 0;
        }
        if (g_rng_path == 2 && R_SUCCEEDED(splInitialize()) &&
            R_SUCCEEDED(splGetRandomBytes(p, len))) {
            return 0;
        }
    }
    fill_from_env_seed(p, len);
    return 0;
}

int _getentropy_r(struct _reent* reent, void* buf, size_t len) {
    (void)reent;
    if (!buf && len) return -1;
    nx_fill_random((uint8_t*)buf, len);
    return 0;
}
