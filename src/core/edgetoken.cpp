#include "edgetoken.h"

#include <cstdio>
#include <vector>

namespace EdgeToken {
namespace {

constexpr std::uint32_t U32 = 0xFFFFFFFFu;

// ---- 常量（由 edge-tts drm.py 模块导出生成，勿手改）----

constexpr std::uint32_t K_STATE[8] = {
    0xFD9FBEA2u, 0x91243CE7u, 0xBE499094u, 0xCD2E1E0Au,
    0x6C006F49u, 0x04BD35ABu, 0xFEB0A7E4u, 0x03EFFBD2u
};
constexpr std::uint32_t K_INIT[8] = {
    0x6A09E667u, 0xBB67AE85u, 0x3C6EF372u, 0xA54FF53Au,
    0x510E527Fu, 0x9B05688Cu, 0x1F83D9ABu, 0x5BE0CD19u
};
constexpr std::uint32_t K_K[64] = {
    0x428A2F98u, 0x71374491u, 0xB5C0FBCFu, 0xE9B5DBA5u, 0x3956C25Bu, 0x59F111F1u, 0x923F82A4u, 0xAB1C5ED5u,
    0xD807AA98u, 0x12835B01u, 0x243185BEu, 0x550C7DC3u, 0x72BE5D74u, 0x80DEB1FEu, 0x9BDC06A7u, 0xC19BF174u,
    0xE49B69C1u, 0xEFBE4786u, 0x0FC19DC6u, 0x240CA1CCu, 0x2DE92C6Fu, 0x4A7484AAu, 0x5CB0A9DCu, 0x76F988DAu,
    0x983E5152u, 0xA831C66Du, 0xB00327C8u, 0xBF597FC7u, 0xC6E00BF3u, 0xD5A79147u, 0x06CA6351u, 0x14292967u,
    0x27B70A85u, 0x2E1B2138u, 0x4D2C6DFCu, 0x53380D13u, 0x650A7354u, 0x766A0ABBu, 0x81C2C92Eu, 0x92722C85u,
    0xA2BFE8A1u, 0xA81A664Bu, 0xC24B8B70u, 0xC76C51A3u, 0xD192E819u, 0xD6990624u, 0xF40E3585u, 0x106AA070u,
    0x19A4C116u, 0x1E376C08u, 0x2748774Cu, 0x34B0BCB5u, 0x391C0CB3u, 0x4ED8AA4Au, 0x5B9CCA4Fu, 0x682E6FF3u,
    0x748F82EEu, 0x78A5636Fu, 0x84C87814u, 0x8CC70208u, 0x90BEFFFAu, 0xA4506CEBu, 0xBEF9A3F7u, 0xC67178F2u
};
constexpr std::uint32_t K_BLOCK[64] = {
    0x428A2F98u, 0x71374491u, 0xB5C0FBCFu, 0xE9B5DBA5u, 0x3956C25Bu, 0x59F111F1u, 0x923F82A4u, 0xAB1C5ED5u,
    0xD807AA98u, 0x12835B01u, 0x243185BEu, 0x550C7DC3u, 0x72BE5D74u, 0x80DEB1FEu, 0xC9DC06A7u, 0xC19BF174u,
    0xE49B69C1u, 0xEFBE4786u, 0x0FC19DC6u, 0x240CA1CCu, 0x2DE92C6Fu, 0x4A7484AAu, 0x5CB0A9DCu, 0x76F988DAu,
    0x983E5152u, 0xA831C66Du, 0xB00327C8u, 0xBF597FC7u, 0xC6E00BF3u, 0xD5A79147u, 0x06CA6351u, 0x14292967u,
    0x27B70A85u, 0x2E1B2138u, 0x4D2C6DFCu, 0x53380D13u, 0x650A7354u, 0x766A0ABBu, 0x81C2C92Eu, 0x92722C85u,
    0xA2BFE8A1u, 0xA81A664Bu, 0xC24B8B70u, 0xC76C51A3u, 0xD192E819u, 0xD6990624u, 0xF40E3585u, 0x106AA070u,
    0x19A4C116u, 0x1E376C08u, 0x2748774Cu, 0x34B0BCB5u, 0x391C0CB3u, 0x4ED8AA4Au, 0x5B9CCA4Fu, 0x682E6FF3u,
    0x748F82EEu, 0x78A5636Fu, 0x84C87814u, 0x8CC70208u, 0x90BEFFFAu, 0xA4506CEBu, 0xBEF9A3F7u, 0xC67178F2u
};
constexpr std::uint32_t K_SCHED[14] = {
    0xEB24BF9Eu, 0x1558691Fu, 0xA0C09EE2u, 0x0CFA32BAu, 0xA622EE8Cu, 0xD1DD9491u, 0xC0DD25A0u,
    0xF9E70AB6u, 0xF0C31573u, 0x7058CE4Eu, 0x7188E606u, 0x00E5AB33u, 0xD258B060u, 0x72766564u
};
constexpr std::uint32_t K_ADJ = 0xC9DC06A7u;
constexpr std::uint32_t K_SIG0A = 0x059C0B80u;
constexpr std::uint32_t K_SIG1A = 0x000B92C0u;
constexpr std::uint32_t CS64_FACTOR = 0x82893933u;
constexpr std::uint32_t CS64_ADJ0 = 0xF2F90B1Au;
constexpr std::uint32_t CS64_ADJ1 = 0x0B1A0000u;
constexpr struct { std::uint32_t c, o; } CS64_COEFFS[14] = {
    {0xE82E91B1u, 0xB32700D0u}, {0x44DE24C6u, 0x88DFF51Du}, {0x3BEB65BCu, 0x29514038u},
    {0xC89C5933u, 0xB328CBDFu}, {0x8D1EC211u, 0xD405B4D5u}, {0x314EF5D5u, 0x26E55F3Cu},
    {0xE92491B1u, 0x607801C6u}, {0xF0A5B9D5u, 0x82B2C1FBu}, {0x06064CF3u, 0xFA51A3DAu},
    {0xDA79FA60u, 0x207CC464u}, {0xBED20560u, 0x3C3C74F3u}, {0x89F9C9F8u, 0xD2D14B61u},
    {0x35FA38C6u, 0xBB04A2C1u}, {0xCB49E3C6u, 0xC5626167u}
};

inline std::uint32_t rol16(std::uint32_t v)
{
    return ((v << 16) | (v >> 16)) & U32;
}

inline std::uint32_t sigma0(std::uint32_t v)
{
    return ((v >> 7) ^ (v << 25) ^ (v >> 18) ^ (v << 14) ^ (v >> 3)) & U32;
}

inline std::uint32_t sigma1(std::uint32_t v)
{
    return ((v >> 17) ^ (v << 15) ^ (v >> 19) ^ (v << 13) ^ (v >> 10)) & U32;
}

// 词 * (2^32 + 1) 后右移等价于 32 位循环右移（高 32 位是副本）
inline std::uint32_t rotr64(std::uint64_t duplicated, int bits)
{
    return static_cast<std::uint32_t>((duplicated >> bits) & U32);
}

// data 前补 0x00 后按小端拆 32 位字，补齐到 4 的倍数；若字数为奇数再补一个 0
std::vector<std::uint32_t> wordsLe4Even(const std::vector<std::uint8_t> &data)
{
    std::vector<std::uint8_t> padded = data;
    while (padded.size() % 4 != 0)
        padded.push_back(0);
    std::vector<std::uint32_t> words;
    for (size_t i = 0; i < padded.size(); i += 4) {
        words.push_back(std::uint32_t(padded[i]) | (std::uint32_t(padded[i + 1]) << 8)
                        | (std::uint32_t(padded[i + 2]) << 16) | (std::uint32_t(padded[i + 3]) << 24));
    }
    if (words.size() % 2 != 0)
        words.push_back(0);
    return words;
}

void expandSchedule(std::vector<std::uint32_t> &w, size_t firstWord)
{
    for (size_t index = firstWord; index < 64; ++index) {
        const std::uint32_t x = w[index - 2];
        const std::uint32_t y = w[index - 15];
        const std::uint32_t s1 = ((x >> 17) ^ (x << 15) ^ (x >> 19) ^ (x << 13) ^ (x >> 10)) & U32;
        const std::uint32_t s0 = ((y >> 7) ^ (y << 25) ^ (y >> 18) ^ (y << 14) ^ (y >> 3)) & U32;
        w.push_back((s1 + w[index - 7] + s0 + w[index - 16]) & U32);
    }
}

void rounds(const std::uint32_t stateIn[8], const std::vector<std::uint32_t> &w,
            int firstRound, const std::uint32_t kc[64], std::uint32_t out[8])
{
    std::uint32_t a = stateIn[0], b = stateIn[1], c = stateIn[2], d = stateIn[3];
    std::uint32_t e = stateIn[4], f = stateIn[5], g = stateIn[6], h = stateIn[7];
    for (int i = firstRound; i < 64; ++i) {
        const std::uint64_t re = std::uint64_t(e) * 0x100000001ull;
        const std::uint64_t ra = std::uint64_t(a) * 0x100000001ull;
        const std::uint32_t t1 = h + (rotr64(re, 6) ^ rotr64(re, 11) ^ rotr64(re, 25))
                                 + (g ^ (e & (f ^ g))) + kc[i] + w[i];
        const std::uint32_t t2 = (rotr64(ra, 2) ^ rotr64(ra, 13) ^ rotr64(ra, 22))
                                 + ((a & b) | (c & (a | b)));
        h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    out[0] = a; out[1] = b; out[2] = c; out[3] = d;
    out[4] = e; out[5] = f; out[6] = g; out[7] = h;
}

// 预计算前 7 字节盐对应的初始状态（对应 drm.py 的 _sha256_init）
void sha256Init(const std::uint8_t *salt, std::uint32_t out[8])
{
    std::vector<std::uint32_t> w(14, 0);
    w.push_back((std::uint32_t(salt[0]) << 16) | (std::uint32_t(salt[1]) << 8) | std::uint32_t(salt[2]));
    w.push_back((std::uint32_t(salt[3]) << 24) | (std::uint32_t(salt[4]) << 16)
                | (std::uint32_t(salt[5]) << 8) | std::uint32_t(salt[6]));
    for (int index = 16; index <= 29; ++index) {
        std::uint32_t value = K_SCHED[index - 16];
        if (index - 2 >= 14)
            value += (index == 16) ? (sigma1(w[index - 2]) ^ K_SIG1A) : sigma1(w[index - 2]);
        if (index - 7 >= 14)
            value += w[index - 7];
        if (index - 15 >= 14)
            value += (index == 29) ? (sigma0(w[index - 15]) ^ K_SIG0A) : sigma0(w[index - 15]);
        w.push_back(value & U32);
    }
    w.push_back((sigma1(w[28]) + w[23] + sigma0(w[15]) + w[14] + K_ADJ - K_K[14]) & U32);
    expandSchedule(w, 31);
    std::uint32_t working[8];
    rounds(K_STATE, w, 14, K_BLOCK, working);
    for (int i = 0; i < 8; ++i)
        out[i] = (K_INIT[i] + working[i]) & U32;
}

void sha256Digest(const std::uint8_t *data, size_t n, std::uint8_t out[32])
{
    const size_t length = 57 + n;
    std::vector<std::uint8_t> padded(data + 7, data + n);
    padded.push_back(0x80);
    const size_t zeros = (64 - ((length - 55) % 64)) % 64;
    padded.insert(padded.end(), zeros, 0x00);
    const std::uint64_t bits = std::uint64_t(length) * 8;
    for (int i = 7; i >= 0; --i)
        padded.push_back(std::uint8_t((bits >> (i * 8)) & 0xFF));

    std::uint32_t state[8];
    sha256Init(data, state);
    for (size_t off = 0; off < padded.size(); off += 64) {
        std::vector<std::uint32_t> w;
        for (int i = 0; i < 16; ++i) {
            w.push_back((std::uint32_t(padded[off + i * 4]) << 24) | (std::uint32_t(padded[off + i * 4 + 1]) << 16)
                        | (std::uint32_t(padded[off + i * 4 + 2]) << 8) | std::uint32_t(padded[off + i * 4 + 3]));
        }
        expandSchedule(w, 16);
        std::uint32_t working[8];
        rounds(state, w, 0, K_K, working);
        for (int i = 0; i < 8; ++i)
            state[i] = (state[i] + working[i]) & U32;
    }
    for (int i = 0; i < 8; ++i) {
        out[i * 4] = std::uint8_t((state[i] >> 24) & 0xFF);
        out[i * 4 + 1] = std::uint8_t((state[i] >> 16) & 0xFF);
        out[i * 4 + 2] = std::uint8_t((state[i] >> 8) & 0xFF);
        out[i * 4 + 3] = std::uint8_t(state[i] & 0xFF);
    }
}

void cs64Digest(const std::uint8_t *data, size_t n, const std::uint8_t digest[32], std::uint32_t out[2])
{
    std::uint32_t keyA = std::uint32_t(digest[0]) | (std::uint32_t(digest[1]) << 8)
                         | (std::uint32_t(digest[2]) << 16) | (std::uint32_t(digest[3]) << 24);
    std::uint32_t keyB = std::uint32_t(digest[4]) | (std::uint32_t(digest[5]) << 8)
                         | (std::uint32_t(digest[6]) << 16) | (std::uint32_t(digest[7]) << 24);
    keyA |= 1;
    keyB |= 1;
    const std::uint32_t factors[2] = { keyA * CS64_FACTOR, keyB * CS64_FACTOR };

    std::vector<std::uint32_t> terms;
    std::vector<std::uint32_t> offsets;
    for (int i = 0; i < 14; ++i) {
        terms.push_back(CS64_COEFFS[i].c * factors[i % 2]);
        offsets.push_back(CS64_COEFFS[i].o);
    }

    std::vector<std::uint8_t> prefixed;
    prefixed.push_back(0x00);
    prefixed.insert(prefixed.end(), data, data + n);
    const std::vector<std::uint32_t> words = wordsLe4Even(prefixed);
    for (size_t i = 0; i < words.size(); ++i) {
        std::uint32_t term = words[i] * ((i % 2 == 0) ? keyA : keyB);
        std::uint32_t offset = rol16(words[i]) * ((i % 2 == 0) ? 0xEF0569FBu : 0xC31713DBu);
        if (i == 0) {
            term += CS64_ADJ0 * factors[0];
            offset += CS64_ADJ1;
        }
        terms.push_back(term);
        offsets.push_back(offset);
    }

    std::uint32_t swapAcc = 0, swapLast = 0, state = 0, acc = 0;
    for (size_t i = 0; i + 1 < terms.size(); i += 2) {
        const std::uint32_t x = terms[i];
        const std::uint32_t y = terms[i + 1];
        std::uint32_t t = rol16(offsets[i] + x);
        std::uint32_t q = t * 0x76F50F34u;
        swapAcc += rol16(q) * 0xC3EFEA97u + q;
        t = rol16(offsets[i + 1] + y);
        q = t * 0x1881CE3Cu;
        swapLast = rol16(q) * 0x35BD1EC9u + q;
        swapAcc += swapLast;

        state = state * keyA + x;
        state = rol16(state) * 0xCF98B111u;
        state = rol16(state) * 0x87085B9Fu;
        state = rol16(state) * 0x12CEB96Du;
        state = rol16(state) * 0x257E1D83u;
        acc += state;
        t = state * keyB + y;
        t = rol16(t) * 0xA27416F5u;
        t = rol16(t) * 0xD38396FFu;
        state = rol16(rol16(t) * 0x7C932B89u) * 0xBFA49F69u;
        acc += state;
    }
    out[0] = swapLast ^ state;
    out[1] = swapAcc ^ acc;
}

} // namespace

std::string generateSecMsGecV2(std::uint64_t unixSeconds)
{
    std::uint64_t ticks = unixSeconds + 11644473600ull;
    ticks -= ticks % 300;
    ticks *= 10000000ull; // 100ns ticks（100ns 单位；哈希串自洽即可）
    std::string str = std::to_string(ticks);
    str += kTrustedClientToken;

    std::uint8_t digest[32];
    sha256Digest(reinterpret_cast<const std::uint8_t *>(str.data()), str.size(), digest);

    std::uint32_t cs[2];
    cs64Digest(reinterpret_cast<const std::uint8_t *>(str.data()), str.size(), digest, cs);

    char buf[96];
    // cs64 与 drm.py 的 struct.pack("<II", ...).hex() 一致：两个 u32 按小端字节序
    const std::uint8_t csBytes[8] = {
        std::uint8_t(cs[0] & 0xFF), std::uint8_t((cs[0] >> 8) & 0xFF),
        std::uint8_t((cs[0] >> 16) & 0xFF), std::uint8_t((cs[0] >> 24) & 0xFF),
        std::uint8_t(cs[1] & 0xFF), std::uint8_t((cs[1] >> 8) & 0xFF),
        std::uint8_t((cs[1] >> 16) & 0xFF), std::uint8_t((cs[1] >> 24) & 0xFF),
    };
    std::snprintf(buf, sizeof(buf),
                  "%02X%02X%02X%02X%02X%02X%02X%02X-"
                  "%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X"
                  "%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X",
                  csBytes[0], csBytes[1], csBytes[2], csBytes[3],
                  csBytes[4], csBytes[5], csBytes[6], csBytes[7],
                  digest[0], digest[1], digest[2], digest[3],
                  digest[4], digest[5], digest[6], digest[7],
                  digest[8], digest[9], digest[10], digest[11],
                  digest[12], digest[13], digest[14], digest[15],
                  digest[16], digest[17], digest[18], digest[19],
                  digest[20], digest[21], digest[22], digest[23],
                  digest[24], digest[25], digest[26], digest[27],
                  digest[28], digest[29], digest[30], digest[31]);
    return std::string(buf);
}

} // namespace EdgeToken
