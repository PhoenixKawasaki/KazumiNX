#pragma once

#include <string>

namespace kazumi {

// 自带 SHA-256（FIPS 180-4，无外部依赖）。
// 用途：弹弹play 开放 API 签名（base64(sha256(appId + timestamp + path + key))）。
std::string sha256Hex(const std::string& data);     // 小写 hex
std::string sha256Base64(const std::string& data);  // 标准 base64（带填充）

}  // namespace kazumi
