#pragma once

#include <cstdint>
#include <string>

// Edge 在线语音（speech.platform.bing.com readaloud）的 DRM 鉴权 token。
// 2024 年后该服务要求 Sec-MS-GEC v2 令牌：由「对齐到 5 分钟的 Windows 纪元
// 时间戳 + TrustedClientToken」经一组改动版 SHA-256 / CS64 杂凑得出
// "<16hex>-<64hex>" 格式。算法与 edge-tts 项目（rany2）的 drm.py 逐一对照移植，
// 常量由其模块直接导出生成。
namespace EdgeToken {

// 生成 v2 token。unixSeconds 为 Unix 时间戳（秒）。结果形如 "0123ABC...-456DEF..."。
std::string generateSecMsGecV2(std::uint64_t unixSeconds);

// TrustedClientToken（Edge 浏览器公开常量）
inline constexpr const char *kTrustedClientToken = "6A5AA1D4EAFF4E9FB37E23D68491D6F4";
// 与 token 算法匹配的浏览器版本号（Sec-MS-GEC-Version / User-Agent）
inline constexpr const char *kChromiumFullVersion = "143.0.3650.75";

} // namespace EdgeToken
