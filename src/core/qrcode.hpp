#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace piko {

struct QrMatrix {
    int size = 0;
    std::vector<uint8_t> modules; // 1 = dark, 0 = light

    bool get(int x, int y) const {
        if (x < 0 || y < 0 || x >= size || y >= size) return false;
        return modules[static_cast<size_t>(y * size + x)] != 0;
    }

    bool valid() const {
        return size >= 21 && modules.size() == static_cast<size_t>(size * size);
    }
};

namespace qr_detail {

inline uint8_t gf_mul(uint8_t x, uint8_t y) {
    uint8_t r = 0;
    for (int i = 0; i < 8; ++i) {
        if (y & 1) r ^= x;
        bool hi = (x & 0x80) != 0;
        x = static_cast<uint8_t>(x << 1);
        if (hi) x ^= 0x1D;
        y = static_cast<uint8_t>(y >> 1);
    }
    return r;
}

inline std::vector<uint8_t> rs_divisor(int degree) {
    std::vector<uint8_t> res(static_cast<size_t>(degree), 0);
    res.back() = 1;
    uint8_t root = 1;
    for (int i = 0; i < degree; ++i) {
        for (int j = 0; j < degree; ++j) {
            res[j] = gf_mul(res[j], root);
            if (j + 1 < degree) res[j] ^= res[j + 1];
        }
        root = gf_mul(root, 0x02);
    }
    return res;
}

inline std::vector<uint8_t> rs_remainder(const std::vector<uint8_t>& data, const std::vector<uint8_t>& gen) {
    size_t deg = gen.size();
    std::vector<uint8_t> rem(deg, 0);
    for (uint8_t b : data) {
        uint8_t factor = b ^ rem[0];
        for (size_t i = 0; i + 1 < deg; ++i) rem[i] = rem[i + 1];
        rem[deg - 1] = 0;
        for (size_t i = 0; i < deg; ++i) rem[i] ^= gf_mul(gen[i], factor);
    }
    return rem;
}

struct VersionSpec {
    int version;
    int total_codewords;
    int ecc_per_block;
    int blocks_g1;
    int data_per_g1;
    int blocks_g2;
    int data_per_g2;

    int data_codewords() const {
        return blocks_g1 * data_per_g1 + blocks_g2 * data_per_g2;
    }
};

// ISO/IEC 18004 ECC Level M (1..10) and Level L (1..10)
inline const VersionSpec* select_version_m(size_t byte_len) {
    // Byte mode header: 4 bits mode + 8 bits count (v1..v9) or 16 bits (v10).
    // Capacity in bytes at ECC-M for versions 1..10:
    // V1: 14, V2: 26, V3: 42, V4: 62, V5: 84, V6: 106, V7: 122, V8: 152, V9: 180, V10: 213
    static constexpr VersionSpec kSpecsM[10] = {
        { 1,  26, 10, 1, 16, 0,  0},
        { 2,  44, 16, 1, 28, 0,  0},
        { 3,  70, 26, 1, 44, 0,  0},
        { 4, 100, 18, 2, 32, 0,  0},
        { 5, 134, 24, 2, 43, 0,  0},
        { 6, 172, 16, 4, 27, 0,  0},
        { 7, 196, 18, 4, 31, 0,  0},
        { 8, 242, 22, 2, 38, 2, 39},
        { 9, 292, 22, 3, 36, 2, 37},
        {10, 346, 26, 4, 43, 1, 44},
    };
    for (const auto& sp : kSpecsM) {
        int hdr_bits = (sp.version <= 9) ? 12 : 20;
        int cap_bytes = (sp.data_codewords() * 8 - hdr_bits) / 8;
        if (static_cast<int>(byte_len) <= cap_bytes) return &sp;
    }
    return nullptr;
}

inline const VersionSpec* select_version_l(size_t byte_len) {
    static constexpr VersionSpec kSpecsL[10] = {
        { 1,  26,  7, 1, 19, 0,  0},
        { 2,  44, 10, 1, 34, 0,  0},
        { 3,  70, 15, 1, 55, 0,  0},
        { 4, 100, 20, 1, 80, 0,  0},
        { 5, 134, 26, 1,108, 0,  0},
        { 6, 172, 18, 2, 68, 0,  0},
        { 7, 196, 20, 2, 78, 0,  0},
        { 8, 242, 24, 2, 97, 0,  0},
        { 9, 292, 30, 2,116, 0,  0},
        {10, 346, 18, 2, 68, 2, 69},
    };
    for (const auto& sp : kSpecsL) {
        int hdr_bits = (sp.version <= 9) ? 12 : 20;
        int cap_bytes = (sp.data_codewords() * 8 - hdr_bits) / 8;
        if (static_cast<int>(byte_len) <= cap_bytes) return &sp;
    }
    return nullptr;
}

inline std::vector<int> alignment_positions(int version) {
    if (version <= 1) return {};
    int num = version / 7 + 2;
    int sz = version * 4 + 17;
    int step = (version == 32) ? 26 : ((sz - 13) / (num - 1) + 1) / 2 * 2;
    // Standard ISO table for versions 2..10
    static constexpr int kPos[9][2] = {
        {6, 18}, // v2
        {6, 22}, // v3
        {6, 26}, // v4
        {6, 30}, // v5
        {6, 34}, // v6
        {6, 22}, // v7 -> 6,22,38
        {6, 24}, // v8 -> 6,24,42
        {6, 26}, // v9 -> 6,26,46
        {6, 28}, // v10 -> 6,28,50
    };
    (void)step;
    if (version <= 6) {
        return {kPos[version - 2][0], kPos[version - 2][1]};
    }
    return {6, kPos[version - 2][1], sz - 7};
}

class BitBuf {
public:
    std::vector<uint8_t> bytes;
    int bit_len = 0;

    void push_bits(uint32_t val, int count) {
        for (int i = count - 1; i >= 0; --i) {
            if ((bit_len & 7) == 0) bytes.push_back(0);
            if ((val >> i) & 1u) {
                bytes[static_cast<size_t>(bit_len >> 3)] |= static_cast<uint8_t>(1u << (7 - (bit_len & 7)));
            }
            ++bit_len;
        }
    }
};

inline bool mask_bit(int mask, int x, int y) {
    switch (mask) {
        case 0: return ((x + y) % 2) == 0;
        case 1: return (y % 2) == 0;
        case 2: return (x % 3) == 0;
        case 3: return ((x + y) % 3) == 0;
        case 4: return (((y / 2) + (x / 3)) % 2) == 0;
        case 5: return (((x * y) % 2) + ((x * y) % 3)) == 0;
        case 6: return ((((x * y) % 2) + ((x * y) % 3)) % 2) == 0;
        case 7: return ((((x + y) % 2) + ((x * y) % 3)) % 2) == 0;
        default: return false;
    }
}

inline int penalty_score(const std::vector<uint8_t>& m, int sz) {
    int score = 0;
    auto at = [&](int x, int y) -> int { return m[static_cast<size_t>(y * sz + x)]; };

    // Rule 1: adjacent runs >= 5
    for (int y = 0; y < sz; ++y) {
        int run = 1;
        for (int x = 1; x < sz; ++x) {
            if (at(x, y) == at(x - 1, y)) {
                ++run;
            } else {
                if (run >= 5) score += 3 + (run - 5);
                run = 1;
            }
        }
        if (run >= 5) score += 3 + (run - 5);
    }
    for (int x = 0; x < sz; ++x) {
        int run = 1;
        for (int y = 1; y < sz; ++y) {
            if (at(x, y) == at(x, y - 1)) {
                ++run;
            } else {
                if (run >= 5) score += 3 + (run - 5);
                run = 1;
            }
        }
        if (run >= 5) score += 3 + (run - 5);
    }

    // Rule 2: 2x2 blocks
    for (int y = 0; y + 1 < sz; ++y) {
        for (int x = 0; x + 1 < sz; ++x) {
            int c = at(x, y);
            if (c == at(x + 1, y) && c == at(x, y + 1) && c == at(x + 1, y + 1)) {
                score += 3;
            }
        }
    }

    // Rule 3: finder-like 1:1:3:1:1 patterns
    auto check_pat = [&](int line_val[11]) -> bool {
        // 1 0 1 1 1 0 1 0 0 0 0 or 0 0 0 0 1 0 1 1 1 0 1
        static constexpr int p1[11] = {1, 0, 1, 1, 1, 0, 1, 0, 0, 0, 0};
        static constexpr int p2[11] = {0, 0, 0, 0, 1, 0, 1, 1, 1, 0, 1};
        bool m1 = true, m2 = true;
        for (int i = 0; i < 11; ++i) {
            if (line_val[i] != p1[i]) m1 = false;
            if (line_val[i] != p2[i]) m2 = false;
        }
        return m1 || m2;
    };
    int buf[11];
    for (int y = 0; y < sz; ++y) {
        for (int x = 0; x + 11 <= sz; ++x) {
            for (int k = 0; k < 11; ++k) buf[k] = at(x + k, y);
            if (check_pat(buf)) score += 40;
        }
    }
    for (int x = 0; x < sz; ++x) {
        for (int y = 0; y + 11 <= sz; ++y) {
            for (int k = 0; k < 11; ++k) buf[k] = at(x, y + k);
            if (check_pat(buf)) score += 40;
        }
    }

    // Rule 4: dark ratio
    int dark = 0;
    for (uint8_t v : m) dark += (v ? 1 : 0);
    int total = sz * sz;
    int pct = (dark * 100) / total;
    int prev5 = (pct / 5) * 5;
    int next5 = prev5 + 5;
    int d1 = std::abs(prev5 - 50) / 5;
    int d2 = std::abs(next5 - 50) / 5;
    score += std::min(d1, d2) * 10;
    return score;
}

} // namespace qr_detail

inline QrMatrix encode_qr_text(const std::string& text) {
    QrMatrix out;
    if (text.empty()) return out;

    bool use_l = false;
    const qr_detail::VersionSpec* spec = qr_detail::select_version_m(text.size());
    if (!spec) {
        spec = qr_detail::select_version_l(text.size());
        use_l = true;
    }
    if (!spec) return out;

    const int ver = spec->version;
    const int sz = ver * 4 + 17;
    const int data_cap = spec->data_codewords();

    qr_detail::BitBuf bb;
    bb.push_bits(0x4u, 4); // Byte mode
    bb.push_bits(static_cast<uint32_t>(text.size()), ver <= 9 ? 8 : 16);
    for (unsigned char c : text) {
        bb.push_bits(c, 8);
    }
    const int cap_bits = data_cap * 8;
    int term = std::min(4, cap_bits - bb.bit_len);
    if (term > 0) bb.push_bits(0, term);
    while ((bb.bit_len & 7) != 0) bb.push_bits(0, 1);

    int pad_idx = 0;
    while (static_cast<int>(bb.bytes.size()) < data_cap) {
        bb.bytes.push_back((pad_idx & 1) ? 0x11 : 0xEC);
        ++pad_idx;
    }

    // Split into blocks & compute Reed-Solomon ECC
    std::vector<uint8_t> gen = qr_detail::rs_divisor(spec->ecc_per_block);
    int total_blocks = spec->blocks_g1 + spec->blocks_g2;
    std::vector<std::vector<uint8_t>> data_blocks(static_cast<size_t>(total_blocks));
    std::vector<std::vector<uint8_t>> ecc_blocks(static_cast<size_t>(total_blocks));
    size_t pos = 0;
    int max_data_len = 0;
    for (int b = 0; b < total_blocks; ++b) {
        int blen = (b < spec->blocks_g1) ? spec->data_per_g1 : spec->data_per_g2;
        max_data_len = std::max(max_data_len, blen);
        data_blocks[static_cast<size_t>(b)].assign(
            bb.bytes.begin() + static_cast<std::ptrdiff_t>(pos),
            bb.bytes.begin() + static_cast<std::ptrdiff_t>(pos + blen));
        pos += static_cast<size_t>(blen);
        ecc_blocks[static_cast<size_t>(b)] = qr_detail::rs_remainder(data_blocks[static_cast<size_t>(b)], gen);
    }

    std::vector<uint8_t> codewords;
    codewords.reserve(static_cast<size_t>(spec->total_codewords));
    for (int i = 0; i < max_data_len; ++i) {
        for (int b = 0; b < total_blocks; ++b) {
            if (i < static_cast<int>(data_blocks[static_cast<size_t>(b)].size())) {
                codewords.push_back(data_blocks[static_cast<size_t>(b)][static_cast<size_t>(i)]);
            }
        }
    }
    for (int i = 0; i < spec->ecc_per_block; ++i) {
        for (int b = 0; b < total_blocks; ++b) {
            codewords.push_back(ecc_blocks[static_cast<size_t>(b)][static_cast<size_t>(i)]);
        }
    }

    std::vector<uint8_t> base(static_cast<size_t>(sz * sz), 0);
    std::vector<uint8_t> is_func(static_cast<size_t>(sz * sz), 0);

    auto set_func = [&](int x, int y, bool dark) {
        if (x < 0 || y < 0 || x >= sz || y >= sz) return;
        size_t idx = static_cast<size_t>(y * sz + x);
        base[idx] = dark ? 1 : 0;
        is_func[idx] = 1;
    };

    auto draw_finder = [&](int cx, int cy) {
        for (int dy = -4; dy <= 4; ++dy) {
            for (int dx = -4; dx <= 4; ++dx) {
                int x = cx + dx;
                int y = cy + dy;
                if (x < 0 || y < 0 || x >= sz || y >= sz) continue;
                int dist = std::max(std::abs(dx), std::abs(dy));
                bool dark = (dist != 2 && dist != 4);
                set_func(x, y, dark);
            }
        }
    };
    draw_finder(3, 3);
    draw_finder(sz - 4, 3);
    draw_finder(3, sz - 4);

    // Alignment patterns
    auto apos = qr_detail::alignment_positions(ver);
    for (size_t i = 0; i < apos.size(); ++i) {
        for (size_t j = 0; j < apos.size(); ++j) {
            if ((i == 0 && j == 0) || (i == 0 && j + 1 == apos.size()) || (i + 1 == apos.size() && j == 0)) {
                continue;
            }
            int cx = apos[i];
            int cy = apos[j];
            for (int dy = -2; dy <= 2; ++dy) {
                for (int dx = -2; dx <= 2; ++dx) {
                    int dist = std::max(std::abs(dx), std::abs(dy));
                    set_func(cx + dx, cy + dy, dist != 1);
                }
            }
        }
    }

    // Timing patterns
    for (int i = 8; i < sz - 8; ++i) {
        set_func(i, 6, (i % 2) == 0);
        set_func(6, i, (i % 2) == 0);
    }

    // Dark module + reserve format info
    set_func(8, sz - 8, true);
    for (int i = 0; i <= 8; ++i) {
        if (i != 6) {
            set_func(8, i, false);
            set_func(i, 8, false);
        }
    }
    for (int i = sz - 8; i < sz; ++i) {
        set_func(8, i, false);
        set_func(i, 8, false);
    }

    // Version info for v >= 7
    if (ver >= 7) {
        uint32_t rem = static_cast<uint32_t>(ver);
        for (int i = 0; i < 12; ++i) rem = (rem << 1) ^ (((rem >> 11) & 1u) * 0x1F25u);
        uint32_t bits = (static_cast<uint32_t>(ver) << 12) | rem;
        for (int i = 0; i < 18; ++i) {
            bool bit = ((bits >> i) & 1u) != 0;
            int a = sz - 11 + (i % 3);
            int b = i / 3;
            set_func(a, b, bit);
            set_func(b, a, bit);
        }
    }

    // Place data codewords in zig-zag
    size_t bit_idx = 0;
    const size_t total_bits = codewords.size() * 8;
    for (int right = sz - 1; right >= 1; right -= 2) {
        if (right == 6) right = 5;
        for (int vert = 0; vert < sz; ++vert) {
            for (int j = 0; j < 2; ++j) {
                int x = right - j;
                bool upward = (((right + 1) & 2) == 0);
                int y = upward ? (sz - 1 - vert) : vert;
                size_t idx = static_cast<size_t>(y * sz + x);
                if (!is_func[idx] && bit_idx < total_bits) {
                    bool b = ((codewords[bit_idx >> 3] >> (7 - (bit_idx & 7))) & 1u) != 0;
                    base[idx] = b ? 1 : 0;
                    ++bit_idx;
                }
            }
        }
    }

    // Evaluate all 8 masks and pick lowest penalty
    int best_mask = 0;
    int best_score = 1 << 30;
    std::vector<uint8_t> best_grid;

    const uint32_t ecl_bits = use_l ? 1u : 0u; // L=01, M=00
    for (int mask = 0; mask < 8; ++mask) {
        std::vector<uint8_t> cand = base;
        for (int y = 0; y < sz; ++y) {
            for (int x = 0; x < sz; ++x) {
                size_t idx = static_cast<size_t>(y * sz + x);
                if (!is_func[idx] && qr_detail::mask_bit(mask, x, y)) {
                    cand[idx] ^= 1u;
                }
            }
        }

        // Write format info
        uint32_t data5 = (ecl_bits << 3) | static_cast<uint32_t>(mask);
        uint32_t rem = data5;
        for (int i = 0; i < 10; ++i) rem = (rem << 1) ^ (((rem >> 9) & 1u) * 0x537u);
        uint32_t fmt = ((data5 << 10) | rem) ^ 0x5412u;

        auto put_f = [&](int x, int y, int bit_pos) {
            cand[static_cast<size_t>(y * sz + x)] = ((fmt >> bit_pos) & 1u) ? 1 : 0;
        };
        for (int i = 0; i <= 5; ++i) put_f(8, i, i);
        put_f(8, 7, 6);
        put_f(8, 8, 7);
        put_f(7, 8, 8);
        for (int i = 9; i < 15; ++i) put_f(14 - i, 8, i);

        for (int i = 0; i < 8; ++i) put_f(sz - 1 - i, 8, i);
        for (int i = 8; i < 15; ++i) put_f(8, sz - 15 + i, i);
        cand[static_cast<size_t>((sz - 8) * sz + 8)] = 1;

        int sc = qr_detail::penalty_score(cand, sz);
        if (sc < best_score) {
            best_score = sc;
            best_mask = mask;
            best_grid = std::move(cand);
        }
    }
    (void)best_mask;

    out.size = sz;
    out.modules = std::move(best_grid);
    return out;
}

} // namespace piko
