#pragma once

#include <cstdio>

namespace kazumi {

// 图片加速档位，参考上游 Kazumi 的 ImageAcceleration（direct / mirror / ech）。
// 0 = direct 直连：只请求原始 URL。
// 1 = mirror 镜像：i0.wp.com → wsrv.nl → images.weserv.nl，全部失败再回退直连。
// 2 = ech：原始 URL 走 BoringSSL ECH 传输（钉死 CF IP），失败回退镜像与直连。
//     ECH 链路实测见 docs/boringssl-switch-research.md 阶段 1 报告（2026-12-14）。
enum class ImageAcceleration : int { Direct = 0, Mirror = 1, Ech = 2 };

inline ImageAcceleration& imageAcceleration() {
    // 真机日志确认：该网络直连/镜像 TCP 超时，ECH 图片链路可用（ech_accepted=1）。
    static auto value = ImageAcceleration::Ech;
    return value;
}

inline const char* imageAccelerationName() {
    switch (imageAcceleration()) {
        case ImageAcceleration::Direct:
            return "direct";
        case ImageAcceleration::Mirror:
            return "mirror";
        case ImageAcceleration::Ech:
            return "ech";
    }
    return "mirror";
}

inline void loadImageAccelerationPreference() {
#ifdef __SWITCH__
    FILE* file = std::fopen("sdmc:/switch/KazumiNX/image_accel.txt", "rb");
    if (!file) return;
    int value = std::fgetc(file);
    std::fclose(file);
    if (value == '0') {
        imageAcceleration() = ImageAcceleration::Direct;
    } else if (value == '1') {
        imageAcceleration() = ImageAcceleration::Mirror;
    } else if (value == '2') {
        imageAcceleration() = ImageAcceleration::Ech;
    }
#endif
}

inline void saveImageAccelerationPreference() {
#ifdef __SWITCH__
    FILE* file = std::fopen("sdmc:/switch/KazumiNX/image_accel.txt", "wb");
    if (!file) return;
    std::fputc(static_cast<int>(imageAcceleration()) + '0', file);
    std::fclose(file);
#endif
}

}  // namespace kazumi
