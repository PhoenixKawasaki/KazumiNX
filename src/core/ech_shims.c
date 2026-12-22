// ECH 熵源 shim（Switch 专用，主应用构建编译）。
// 与探针 tests/ech_probe/shims.c 相同实现，见 docs/boringssl-switch-research.md 阶段 1 报告 §3.4：
// - 必须提供 _getentropy_r（libc 的 getentropy 转调它且无实现；不能覆盖 getentropy，
//   否则 newlib arc4random 也引用它 → 重复符号）。
// - 随机源：splGetRandomBytes → csrngGetRandomBytes → envGetRandomSeed（弱熵兜底）。
// - 单线程使用（ImageLoader 单工作线程 + OPENSSL_NO_THREADS 宏），无需加锁。
#include <reent.h>
#include <stddef.h>
#include <stdint.h>

#include <switch.h>

static int g_rng_path = 0;  // 0=未初始化 1=spl 2=csrng 3=env 兜底

int nx_random_init(void) {
    if (g_rng_path != 0) return g_rng_path;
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
    nx_random_init();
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
