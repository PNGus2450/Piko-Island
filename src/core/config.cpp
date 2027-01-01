#include "config.hpp"
#include "base64.hpp"
#include "i18n.hpp"
#include "json.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>
#include <dpapi.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#endif
#endif

namespace piko {

namespace {

void fill_random_bytes(uint8_t* dst, size_t len) {
    if (!dst || len == 0) return;
#ifdef _WIN32
    BCryptGenRandom(nullptr, dst, static_cast<ULONG>(len), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
#elif defined(__APPLE__)
    arc4random_buf(dst, len);
#else
    std::ifstream urand("/dev/urandom", std::ios::binary);
    if (urand.is_open()) {
        urand.read(reinterpret_cast<char*>(dst), static_cast<std::streamsize>(len));
    }
#endif
}

#ifndef _WIN32
// Self-contained SHA-256 + HMAC-SHA256 + SHA-256-CTR authenticated encryption for non-Windows local secret sealing.
struct Sha256 {
    uint32_t state[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
    };
    uint8_t buf[64] = {};
    size_t buf_len = 0;
    uint64_t total_bits = 0;

    static inline uint32_t rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32u - n)); }

    void compress(const uint8_t block[64]) {
        static constexpr uint32_t K[64] = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
            0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
            0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
            0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
            0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
            0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
            0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
            0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
        };
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = (static_cast<uint32_t>(block[i * 4]) << 24) |
                   (static_cast<uint32_t>(block[i * 4 + 1]) << 16) |
                   (static_cast<uint32_t>(block[i * 4 + 2]) << 8) |
                   static_cast<uint32_t>(block[i * 4 + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
        uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t t1 = h + S1 + ch + K[i] + w[i];
            uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + maj;
            h = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        state[0] += a; state[1] += b; state[2] += c; state[3] += d;
        state[4] += e; state[5] += f; state[6] += g; state[7] += h;
    }

    void update(const uint8_t* data, size_t len) {
        total_bits += static_cast<uint64_t>(len) * 8ULL;
        size_t i = 0;
        if (buf_len > 0) {
            size_t take = std::min(64 - buf_len, len);
            std::memcpy(buf + buf_len, data, take);
            buf_len += take;
            i += take;
            if (buf_len == 64) {
                compress(buf);
                buf_len = 0;
            }
        }
        while (i + 64 <= len) {
            compress(data + i);
            i += 64;
        }
        if (i < len) {
            buf_len = len - i;
            std::memcpy(buf, data + i, buf_len);
        }
    }

    std::array<uint8_t, 32> finish() {
        buf[buf_len++] = 0x80;
        if (buf_len > 56) {
            while (buf_len < 64) buf[buf_len++] = 0;
            compress(buf);
            buf_len = 0;
        }
        while (buf_len < 56) buf[buf_len++] = 0;
        for (int i = 7; i >= 0; --i) {
            buf[buf_len++] = static_cast<uint8_t>((total_bits >> (i * 8)) & 0xFFu);
        }
        compress(buf);
        std::array<uint8_t, 32> out{};
        for (int i = 0; i < 8; ++i) {
            out[static_cast<size_t>(i * 4)] = static_cast<uint8_t>((state[i] >> 24) & 0xFFu);
            out[static_cast<size_t>(i * 4 + 1)] = static_cast<uint8_t>((state[i] >> 16) & 0xFFu);
            out[static_cast<size_t>(i * 4 + 2)] = static_cast<uint8_t>((state[i] >> 8) & 0xFFu);
            out[static_cast<size_t>(i * 4 + 3)] = static_cast<uint8_t>(state[i] & 0xFFu);
        }
        return out;
    }
};

std::array<uint8_t, 32> hmac_sha256(
    const uint8_t* key, size_t key_len,
    const uint8_t* msg, size_t msg_len) {
    uint8_t kblock[64] = {};
    if (key_len > 64) {
        Sha256 hk;
        hk.update(key, key_len);
        auto d = hk.finish();
        std::memcpy(kblock, d.data(), 32);
    } else {
        std::memcpy(kblock, key, key_len);
    }
    uint8_t ipad[64], opad[64];
    for (int i = 0; i < 64; ++i) {
        ipad[i] = kblock[i] ^ 0x36u;
        opad[i] = kblock[i] ^ 0x5cu;
    }
    Sha256 inner;
    inner.update(ipad, 64);
    if (msg_len > 0) inner.update(msg, msg_len);
    auto ih = inner.finish();

    Sha256 outer;
    outer.update(opad, 64);
    outer.update(ih.data(), ih.size());
    return outer.finish();
}

bool load_or_create_local_seal_key(const std::string& config_dir, std::array<uint8_t, 32>& out_key, bool allow_create) {
    std::string kpath = path_join(config_dir, ".piko_secret.key");
    std::string raw;
    if (read_text_file(kpath, raw)) {
        std::vector<uint8_t> decoded;
        while (!raw.empty() && (raw.back() == '\n' || raw.back() == '\r' || raw.back() == ' ')) raw.pop_back();
        if (base64_decode(raw, decoded) && decoded.size() == 32) {
            std::memcpy(out_key.data(), decoded.data(), 32);
            return true;
        }
    }
    if (!allow_create) return false;
    fill_random_bytes(out_key.data(), out_key.size());
    std::string b64 = base64_encode(out_key.data(), out_key.size()) + "\n";
    return write_text_file(kpath, b64, true);
}

std::string seal_local_secret(const std::string& config_dir, const std::string& plain) {
    std::array<uint8_t, 32> master{};
    if (!load_or_create_local_seal_key(config_dir, master, true)) return "";

    uint8_t nonce[16] = {};
    fill_random_bytes(nonce, sizeof(nonce));

    uint8_t enc_in[19];
    enc_in[0] = 'e'; enc_in[1] = 'n'; enc_in[2] = 'c';
    std::memcpy(enc_in + 3, nonce, 16);
    auto enc_key = hmac_sha256(master.data(), master.size(), enc_in, sizeof(enc_in));

    uint8_t mac_in[19];
    mac_in[0] = 'm'; mac_in[1] = 'a'; mac_in[2] = 'c';
    std::memcpy(mac_in + 3, nonce, 16);
    auto mac_key = hmac_sha256(master.data(), master.size(), mac_in, sizeof(mac_in));

    std::vector<uint8_t> blob;
    blob.reserve(16 + plain.size() + 32);
    blob.insert(blob.end(), nonce, nonce + 16);

    uint32_t ctr = 0;
    size_t off = 0;
    while (off < plain.size()) {
        uint8_t ctr_b[4] = {
            static_cast<uint8_t>((ctr >> 24) & 0xFFu),
            static_cast<uint8_t>((ctr >> 16) & 0xFFu),
            static_cast<uint8_t>((ctr >> 8) & 0xFFu),
            static_cast<uint8_t>(ctr & 0xFFu)
        };
        Sha256 ks;
        ks.update(enc_key.data(), enc_key.size());
        ks.update(ctr_b, 4);
        auto block = ks.finish();
        size_t take = std::min<size_t>(32, plain.size() - off);
        for (size_t i = 0; i < take; ++i) {
            blob.push_back(static_cast<uint8_t>(plain[off + i]) ^ block[i]);
        }
        off += take;
        ++ctr;
    }

    auto tag = hmac_sha256(mac_key.data(), mac_key.size(), blob.data(), blob.size());
    blob.insert(blob.end(), tag.begin(), tag.end());
    return "sealed:" + base64_encode(blob.data(), blob.size());
}

std::string unseal_local_secret(const std::string& config_dir, const std::string& payload_b64) {
    std::vector<uint8_t> blob;
    if (!base64_decode(payload_b64, blob) || blob.size() < 48) return "";

    std::array<uint8_t, 32> master{};
    if (!load_or_create_local_seal_key(config_dir, master, false)) return "";

    const uint8_t* nonce = blob.data();
    size_t ct_len = blob.size() - 48;
    const uint8_t* ct = blob.data() + 16;
    const uint8_t* tag = blob.data() + 16 + ct_len;

    uint8_t mac_in[19];
    mac_in[0] = 'm'; mac_in[1] = 'a'; mac_in[2] = 'c';
    std::memcpy(mac_in + 3, nonce, 16);
    auto mac_key = hmac_sha256(master.data(), master.size(), mac_in, sizeof(mac_in));
    auto expected_tag = hmac_sha256(mac_key.data(), mac_key.size(), blob.data(), 16 + ct_len);

    unsigned char diff = 0;
    for (size_t i = 0; i < 32; ++i) diff |= (tag[i] ^ expected_tag[i]);
    if (diff != 0) return "";

    uint8_t enc_in[19];
    enc_in[0] = 'e'; enc_in[1] = 'n'; enc_in[2] = 'c';
    std::memcpy(enc_in + 3, nonce, 16);
    auto enc_key = hmac_sha256(master.data(), master.size(), enc_in, sizeof(enc_in));

    std::string plain;
    plain.resize(ct_len);
    uint32_t ctr = 0;
    size_t off = 0;
    while (off < ct_len) {
        uint8_t ctr_b[4] = {
            static_cast<uint8_t>((ctr >> 24) & 0xFFu),
            static_cast<uint8_t>((ctr >> 16) & 0xFFu),
            static_cast<uint8_t>((ctr >> 8) & 0xFFu),
            static_cast<uint8_t>(ctr & 0xFFu)
        };
        Sha256 ks;
        ks.update(enc_key.data(), enc_key.size());
        ks.update(ctr_b, 4);
        auto block = ks.finish();
        size_t take = std::min<size_t>(32, ct_len - off);
        for (size_t i = 0; i < take; ++i) {
            plain[off + i] = static_cast<char>(ct[off + i] ^ block[i]);
        }
        off += take;
        ++ctr;
    }
    return plain;
}
#endif

#ifdef __APPLE__
bool mac_keychain_delete(const std::string& account) {
    CFStringRef svc = CFStringCreateWithCString(kCFAllocatorDefault, "com.pikoisland.app", kCFStringEncodingUTF8);
    CFStringRef acct = CFStringCreateWithCString(kCFAllocatorDefault, account.c_str(), kCFStringEncodingUTF8);
    if (!svc || !acct) {
        if (svc) CFRelease(svc);
        if (acct) CFRelease(acct);
        return false;
    }
    CFMutableDictionaryRef q = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(q, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(q, kSecAttrService, svc);
    CFDictionarySetValue(q, kSecAttrAccount, acct);
    OSStatus st = SecItemDelete(q);
    CFRelease(q);
    CFRelease(acct);
    CFRelease(svc);
    return (st == errSecSuccess || st == errSecItemNotFound);
}

bool mac_keychain_store(const std::string& account, const std::string& secret) {
    mac_keychain_delete(account);
    CFStringRef svc = CFStringCreateWithCString(kCFAllocatorDefault, "com.pikoisland.app", kCFStringEncodingUTF8);
    CFStringRef acct = CFStringCreateWithCString(kCFAllocatorDefault, account.c_str(), kCFStringEncodingUTF8);
    CFDataRef data = CFDataCreate(
        kCFAllocatorDefault,
        reinterpret_cast<const UInt8*>(secret.data()),
        static_cast<CFIndex>(secret.size()));
    if (!svc || !acct || !data) {
        if (svc) CFRelease(svc);
        if (acct) CFRelease(acct);
        if (data) CFRelease(data);
        return false;
    }
    CFMutableDictionaryRef item = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(item, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(item, kSecAttrService, svc);
    CFDictionarySetValue(item, kSecAttrAccount, acct);
    CFDictionarySetValue(item, kSecAttrAccessible, kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly);
    CFDictionarySetValue(item, kSecValueData, data);
    OSStatus st = SecItemAdd(item, nullptr);
    CFRelease(item);
    CFRelease(data);
    CFRelease(acct);
    CFRelease(svc);
    return (st == errSecSuccess);
}

bool mac_keychain_load(const std::string& account, std::string& out_secret) {
    out_secret.clear();
    CFStringRef svc = CFStringCreateWithCString(kCFAllocatorDefault, "com.pikoisland.app", kCFStringEncodingUTF8);
    CFStringRef acct = CFStringCreateWithCString(kCFAllocatorDefault, account.c_str(), kCFStringEncodingUTF8);
    if (!svc || !acct) {
        if (svc) CFRelease(svc);
        if (acct) CFRelease(acct);
        return false;
    }
    CFMutableDictionaryRef q = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(q, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(q, kSecAttrService, svc);
    CFDictionarySetValue(q, kSecAttrAccount, acct);
    CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(q, kSecMatchLimit, kSecMatchLimitOne);

    CFTypeRef result = nullptr;
    OSStatus st = SecItemCopyMatching(q, &result);
    CFRelease(q);
    CFRelease(acct);
    CFRelease(svc);
    if (st == errSecSuccess && result && CFGetTypeID(result) == CFDataGetTypeID()) {
        CFDataRef d = static_cast<CFDataRef>(result);
        const UInt8* ptr = CFDataGetBytePtr(d);
        CFIndex len = CFDataGetLength(d);
        if (ptr && len > 0) {
            out_secret.assign(reinterpret_cast<const char*>(ptr), static_cast<size_t>(len));
        }
        CFRelease(result);
        return true;
    }
    if (result) CFRelease(result);
    return false;
}
#endif

std::string protect_secret(const std::string& config_dir, const std::string& slot, const std::string& plain) {
    if (plain.empty()) {
#ifdef __APPLE__
        if (config_dir == default_config_dir()) {
            mac_keychain_delete(slot);
        }
#endif
        return "";
    }
#ifdef _WIN32
    (void)config_dir;
    (void)slot;
    DATA_BLOB in_blob {};
    in_blob.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(plain.data()));
    in_blob.cbData = static_cast<DWORD>(plain.size());
    DATA_BLOB out_blob {};
    if (CryptProtectData(&in_blob, L"PikoIsland", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out_blob)) {
        std::string b64 = base64_encode(out_blob.pbData, out_blob.cbData);
        LocalFree(out_blob.pbData);
        return "dpapi:" + b64;
    }
    return plain;
#else
#ifdef __APPLE__
    if (config_dir == default_config_dir() && mac_keychain_store(slot, plain)) {
        return "keychain:" + slot;
    }
#else
    (void)slot;
#endif
    std::string sealed = seal_local_secret(config_dir, plain);
    return sealed.empty() ? "" : sealed;
#endif
}

std::string unprotect_secret(const std::string& config_dir, const std::string& slot, const std::string& stored) {
    if (stored.empty()) return "";
#ifdef _WIN32
    (void)config_dir;
    (void)slot;
    static constexpr const char kPrefix[] = "dpapi:";
    if (stored.rfind(kPrefix, 0) == 0) {
        std::vector<uint8_t> raw;
        if (!base64_decode(stored.substr(sizeof(kPrefix) - 1), raw) || raw.empty()) {
            return "";
        }
        DATA_BLOB in_blob {};
        in_blob.pbData = raw.data();
        in_blob.cbData = static_cast<DWORD>(raw.size());
        DATA_BLOB out_blob {};
        if (CryptUnprotectData(&in_blob, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out_blob)) {
            std::string plain(reinterpret_cast<const char*>(out_blob.pbData), out_blob.cbData);
            LocalFree(out_blob.pbData);
            return plain;
        }
        return "";
    }
#else
#ifdef __APPLE__
    static constexpr const char kKcPrefix[] = "keychain:";
    if (stored.rfind(kKcPrefix, 0) == 0) {
        std::string acct = stored.substr(sizeof(kKcPrefix) - 1);
        if (acct.empty()) acct = slot;
        std::string plain;
        if (mac_keychain_load(acct, plain)) return plain;
        return "";
    }
#else
    (void)slot;
#endif
    static constexpr const char kSealedPrefix[] = "sealed:";
    if (stored.rfind(kSealedPrefix, 0) == 0) {
        return unseal_local_secret(config_dir, stored.substr(sizeof(kSealedPrefix) - 1));
    }
#endif
    // Legacy plaintext fallback for seamless migration on first load
    return stored;
}

std::string default_model_name(AiProvider p) {
    switch (p) {
        case AiProvider::Gemini: return "gemini-3.5-flash-lite";
        case AiProvider::OpenAI: return "gpt-4o-mini";
        case AiProvider::Anthropic: return "claude-sonnet-4-20250514";
    }
    return "gemini-3.5-flash-lite";
}

} // namespace

std::string path_join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    char last = a.back();
#ifdef _WIN32
    if (last == '\\' || last == '/') return a + b;
    return a + "\\" + b;
#else
    if (last == '/') return a + b;
    return a + "/" + b;
#endif
}

std::string default_home_dir() {
#ifdef _WIN32
    const char* profile = std::getenv("USERPROFILE");
    if (profile && *profile) return profile;
    const char* drive = std::getenv("HOMEDRIVE");
    const char* path = std::getenv("HOMEPATH");
    if (drive && path) return std::string(drive) + path;
    return ".";
#else
    const char* home = std::getenv("HOME");
    return (home && *home) ? std::string(home) : ".";
#endif
}

std::string default_config_dir() {
#ifdef _WIN32
    const char* appdata = std::getenv("APPDATA");
    if (appdata && *appdata) return path_join(appdata, "PikoIsland");
    return path_join(default_home_dir(), ".piko-island");
#elif defined(__APPLE__)
    return path_join(path_join(path_join(default_home_dir(), "Library"), "Application Support"), "PikoIsland");
#else
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    if (xdg && *xdg) return path_join(xdg, "piko-island");
    return path_join(path_join(default_home_dir(), ".config"), "piko-island");
#endif
}

bool ensure_dir_exists(const std::string& path) {
    if (path.empty()) return false;
#ifdef _WIN32
    std::string cur;
    for (size_t i = 0; i < path.size(); ++i) {
        char c = path[i];
        cur.push_back(c);
        if (c == '\\' || c == '/' || i + 1 == path.size()) {
            if (cur.size() <= 3 && cur.find(':') != std::string::npos) continue;
            CreateDirectoryA(cur.c_str(), nullptr);
        }
    }
    DWORD attrs = GetFileAttributesA(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    std::string cur;
    if (path[0] == '/') cur.push_back('/');
    for (size_t i = (path[0] == '/' ? 1 : 0); i < path.size(); ++i) {
        char c = path[i];
        cur.push_back(c);
        if (c == '/' || i + 1 == path.size()) {
            if (cur == "/") continue;
            if (::mkdir(cur.c_str(), 0700) != 0 && errno != EEXIST) {
                return false;
            }
        }
    }
    struct stat st {};
    return ::stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

bool read_text_file(const std::string& path, std::string& out) {
    std::ifstream ifs(path, std::ios::in | std::ios::binary);
    if (!ifs.is_open()) return false;
    std::ostringstream oss;
    oss << ifs.rdbuf();
    out = oss.str();
    return true;
}

bool write_text_file(const std::string& path, const std::string& content, bool restrict_perms) {
    size_t sep = path.find_last_of("/\\");
    if (sep != std::string::npos) {
        ensure_dir_exists(path.substr(0, sep));
    }
#ifdef _WIN32
    (void)restrict_perms;
    std::string tmp = path + ".tmp." + generate_random_hex_token(4);
    {
        std::ofstream ofs(tmp, std::ios::out | std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) return false;
        ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
        if (!ofs.good()) {
            ofs.close();
            std::remove(tmp.c_str());
            return false;
        }
    }
    if (!MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::remove(tmp.c_str());
        return false;
    }
    return true;
#else
    // Create temp file atomically with O_CREAT|O_EXCL|O_NOFOLLOW and 0600 from birth (zero world-readable window).
    mode_t mode = restrict_perms ? static_cast<mode_t>(0600) : static_cast<mode_t>(0644);
    std::string tmp;
    int fd = -1;
    for (int attempt = 0; attempt < 8; ++attempt) {
        tmp = path + ".tmp." + generate_random_hex_token(6);
        fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, mode);
        if (fd >= 0) break;
        if (errno != EEXIST) return false;
    }
    if (fd < 0) return false;

    if (restrict_perms) {
        ::fchmod(fd, static_cast<mode_t>(0600));
    }

    size_t written = 0;
    bool write_ok = true;
    while (written < content.size()) {
        ssize_t n = ::write(fd, content.data() + written, content.size() - written);
        if (n < 0) {
            if (errno == EINTR) continue;
            write_ok = false;
            break;
        }
        written += static_cast<size_t>(n);
    }
    if (write_ok) {
        (void)::fsync(fd);
    }
    ::close(fd);
    if (!write_ok) {
        ::unlink(tmp.c_str());
        return false;
    }
    if (::rename(tmp.c_str(), path.c_str()) != 0) {
        ::unlink(tmp.c_str());
        return false;
    }
    return true;
#endif
}

bool remove_file_if_exists(const std::string& path) {
    return std::remove(path.c_str()) == 0;
}

std::string generate_random_hex_token(size_t bytes) {
    std::vector<uint8_t> buf(bytes, 0);
    fill_random_bytes(buf.data(), buf.size());
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes * 2);
    for (uint8_t b : buf) {
        out.push_back(kHex[(b >> 4) & 0x0F]);
        out.push_back(kHex[b & 0x0F]);
    }
    return out;
}

void sanitize_tab_order(int order[10]) {
    bool seen[12] = {};
    int valid[10] = {};
    int count = 0;
    for (int i = 0; i < 10; ++i) {
        int v = order[i];
        if (v >= 0 && v < 11 && v != static_cast<int>(ExpandedTab::Modes) && !seen[v]) {
            seen[v] = true;
            valid[count++] = v;
        }
    }
    for (int i = 0; i < 10 && count < 10; ++i) {
        int v = kDefaultTabOrder[i];
        if (!seen[v]) {
            seen[v] = true;
            valid[count++] = v;
        }
    }
    for (int i = 0; i < 10; ++i) {
        order[i] = valid[i];
    }
}

int sanitize_apps_max_count(int n) {
    if (n >= 15) return 16;
    if (n >= 10) return 12;
    return 8;
}

Settings load_settings(const std::string& config_dir) {
    Settings s;
    std::string raw;
    if (!read_text_file(path_join(config_dir, "config.json"), raw)) {
        return s;
    }
    Json j;
    if (!Json::parse(raw, j) || !j.is_object()) {
        return s;
    }
    // App sounds removed completely
    s.sound_enabled = false;
    s.quiet_mode = j.get("quiet_mode").as_bool(s.quiet_mode);
    s.hide_in_games = j.get("hide_in_games").as_bool(s.hide_in_games);
    s.hover_to_expand = j.get("hover_to_expand").as_bool(s.hover_to_expand);
    s.weather_enabled = j.get("weather_enabled").as_bool(s.weather_enabled);
    s.launch_at_login = j.get("launch_at_login").as_bool(s.launch_at_login);
    s.macos_accessibility_prompted = j.get("macos_accessibility_prompted").as_bool(false);

    std::string lang = j.get("language").as_string_or("en");
    s.language = language_from_code(lang);
    s.language_chosen = j.get("language_chosen").as_bool(true);

    int cfg_ver = j.get("config_version").as_int(1);
    if (cfg_ver < 5 && j.get("hover_to_expand").is_null()) s.hover_to_expand = false;
    if (!j.get("top_offset_px").is_null()) {
        s.top_offset_px = std::max(0, std::min(32, j.get("top_offset_px").as_int(2)));
        s.top_offset_mode = (s.top_offset_px == 0) ? 0 : (s.top_offset_px <= 3 ? 1 : (s.top_offset_px <= 8 ? 2 : (s.top_offset_px <= 18 ? 3 : 4)));
    } else {
        bool has_top = !j.get("top_offset_mode").is_null();
        int raw_top = j.get("top_offset_mode").as_int(s.top_offset_mode);
        if (has_top && cfg_ver < 3) {
            if (raw_top == 1) raw_top = 2;
            else if (raw_top == 2) raw_top = 3;
        }
        s.top_offset_mode = std::max(0, std::min(4, raw_top));
        static constexpr int kLegacyTopPx[5] = {0, 2, 6, 12, 32};
        s.top_offset_px = kLegacyTopPx[s.top_offset_mode];
    }

    if (cfg_ver < 5 && j.get("idle_scale_x_mode").is_null()) s.idle_scale_x_mode = 0;
    s.idle_scale_x_mode = std::max(0, std::min(2, j.get("idle_scale_x_mode").as_int(s.idle_scale_x_mode)));
    int raw_idle_y = std::max(0, std::min(2, j.get("idle_scale_y_mode").as_int(s.idle_scale_y_mode)));
    if (cfg_ver < 7) {
        // v7 replaced 1.5x with 1.15x (0:1x, 1:1.15x, 2:1.25x); preserve old 1.25x (1) & clamp old 1.5x (2) -> 2 (1.25x)
        raw_idle_y = (raw_idle_y == 0) ? 0 : 2;
    }
    s.idle_scale_y_mode = raw_idle_y;
    int raw_look = j.get("home_look").as_int(cfg_ver < 5 ? 0 : static_cast<int>(s.home_look));
    if (cfg_ver < 6) {
        switch (raw_look) {
            case 0: raw_look = static_cast<int>(HomeLook::SwissRail); break;
            case 1: raw_look = static_cast<int>(HomeLook::Monolith); break;
            case 3: raw_look = static_cast<int>(HomeLook::Studio); break;
            case 7: raw_look = static_cast<int>(HomeLook::Ribbon); break;
            case 11: raw_look = static_cast<int>(HomeLook::Cinema); break;
            case 14: raw_look = static_cast<int>(HomeLook::Orbit); break;
            default: raw_look = static_cast<int>(HomeLook::SwissRail); break;
        }
    }
    s.home_look = static_cast<HomeLook>(std::max(0, std::min(kHomeLookCount - 1, raw_look)));
    // Standard unified brushed-titanium glass look
    s.glass_theme = GlassTheme::Titanium;
    s.hw_show_island = j.get("hw_show_island").as_bool(s.hw_show_island);
    s.hw_show_cpu_usage = j.get("hw_show_cpu_usage").as_bool(s.hw_show_cpu_usage);
    s.hw_show_cpu_temp = false;
    s.hw_show_gpu_usage = j.get("hw_show_gpu_usage").as_bool(s.hw_show_gpu_usage);
    s.hw_show_gpu_temp = j.get("hw_show_gpu_temp").as_bool(s.hw_show_gpu_temp);
    s.hw_on_left = j.get("hw_on_left").as_bool(s.hw_on_left);
    s.show_spotlight_button = j.get("show_spotlight_button").as_bool(s.show_spotlight_button);
    s.apps_max_count = sanitize_apps_max_count(j.get("apps_max_count").as_int(cfg_ver < 5 ? 8 : s.apps_max_count));

    const Json& to_v = j.get("tab_order");
    if (to_v.is_array()) {
        const auto& arr = to_v.as_array();
        int out_i = 0;
        for (size_t i = 0; i < arr.size() && out_i < 10; ++i) {
            int v = arr[i].as_int(-1);
            if (v >= 0 && v < 11 && v != static_cast<int>(ExpandedTab::Modes)) {
                s.tab_order[out_i++] = v;
            }
        }
        while (out_i < 10) s.tab_order[out_i++] = -1;
    } else if (cfg_ver < 5) {
        for (int i = 0; i < 10; ++i) s.tab_order[i] = kDefaultTabOrder[i];
    }
    sanitize_tab_order(s.tab_order);

    const Json& hk_v = j.get("hotkeys");
    if (hk_v.is_array()) {
        const auto& arr = hk_v.as_array();
        for (int i = 0; i < kHotkeyCount && static_cast<size_t>(i) < arr.size(); ++i) {
            if (arr[i].is_object()) {
                s.hotkeys[i].mods = static_cast<uint32_t>(std::max(0, arr[i].get("mods").as_int(0)));
                s.hotkeys[i].vk = static_cast<uint32_t>(std::max(0, arr[i].get("vk").as_int(0)));
            }
        }
    }

    auto map_legacy_expanded = [](int old_m) -> int {
        if (old_m <= 0) return 1;
        if (old_m == 1) return 2;
        return 3;
    };
    auto map_legacy_piko_mail = [](int old_m) -> int {
        if (old_m <= 0) return 1;
        if (old_m == 1) return 2;
        return 3;
    };
    const Json& ts_v = j.get("tab_scale_mode");
    if (cfg_ver < 4 && !ts_v.is_array()) {
        if (!j.get("expanded_scale_mode").is_null()) {
            int mapped = map_legacy_expanded(j.get("expanded_scale_mode").as_int(1));
            for (int i = 0; i < 12; ++i) {
                s.tab_scale_mode[i] = mapped;
            }
        }
        if (!j.get("piko_size_mode").is_null()) {
            s.tab_scale_mode[static_cast<int>(ExpandedTab::Piko)] =
                map_legacy_piko_mail(j.get("piko_size_mode").as_int(1));
        }
        if (!j.get("mail_size_mode").is_null()) {
            s.tab_scale_mode[static_cast<int>(ExpandedTab::Mail)] =
                map_legacy_piko_mail(j.get("mail_size_mode").as_int(1));
        }
    } else if (ts_v.is_array()) {
        const auto& arr = ts_v.as_array();
        for (size_t i = 0; i < 12 && i < arr.size(); ++i) {
            s.tab_scale_mode[i] = std::max(0, std::min(4, arr[i].as_int(s.tab_scale_mode[i])));
        }
    }

    std::string prov = j.get("ai_provider").as_string_or("gemini");
    if (prov == "openai") s.ai_provider = AiProvider::OpenAI;
    else if (prov == "anthropic") s.ai_provider = AiProvider::Anthropic;
    else s.ai_provider = AiProvider::Gemini;

    s.api_key = unprotect_secret(config_dir, "api_key", j.get("api_key").as_string_or(""));
    s.ai_model = j.get("ai_model").as_string_or(default_model_name(s.ai_provider));
    if (s.ai_provider == AiProvider::OpenAI && s.api_key.empty() && s.ai_model == "gpt-4o-mini") {
        s.ai_provider = AiProvider::Gemini;
        s.ai_model = default_model_name(AiProvider::Gemini);
    }
    if (s.ai_provider == AiProvider::Gemini) {
        s.ai_model = default_model_name(AiProvider::Gemini);
    }

    s.gmail_email = j.get("gmail_email").as_string_or("");
    s.gmail_app_password = unprotect_secret(config_dir, "gmail_app_password", j.get("gmail_app_password").as_string_or(""));
    s.weather_city = j.get("weather_city").as_string_or(cfg_ver < 5 ? "Istanbul" : s.weather_city);
    return s;
}

bool save_settings(const std::string& config_dir, const Settings& s) {
    Json j = Json::object();
    j["config_version"] = 7;
    j["sound_enabled"] = false;
    j["quiet_mode"] = s.quiet_mode;
    j["hide_in_games"] = s.hide_in_games;
    j["hover_to_expand"] = s.hover_to_expand;
    j["weather_enabled"] = s.weather_enabled;
    j["launch_at_login"] = s.launch_at_login;
    j["macos_accessibility_prompted"] = s.macos_accessibility_prompted;
    j["language"] = language_code(s.language);
    j["language_chosen"] = s.language_chosen;
    j["top_offset_mode"] = s.top_offset_mode;
    j["top_offset_px"] = std::max(0, std::min(32, s.top_offset_px));
    j["idle_scale_x_mode"] = s.idle_scale_x_mode;
    j["idle_scale_y_mode"] = s.idle_scale_y_mode;
    j["home_look"] = static_cast<int>(s.home_look);
    j["glass_theme"] = static_cast<int>(GlassTheme::Titanium);
    j["hw_show_island"] = s.hw_show_island;
    j["hw_show_cpu_usage"] = s.hw_show_cpu_usage;
    j["hw_show_cpu_temp"] = false;
    j["hw_show_gpu_usage"] = s.hw_show_gpu_usage;
    j["hw_show_gpu_temp"] = s.hw_show_gpu_temp;
    j["hw_on_left"] = s.hw_on_left;
    j["show_spotlight_button"] = s.show_spotlight_button;
    j["apps_max_count"] = sanitize_apps_max_count(s.apps_max_count);
    {
        Json ord = Json::array();
        int copy_ord[10];
        for (int i = 0; i < 10; ++i) copy_ord[i] = s.tab_order[i];
        sanitize_tab_order(copy_ord);
        for (int i = 0; i < 10; ++i) ord.push_back(copy_ord[i]);
        j["tab_order"] = std::move(ord);
    }
    {
        Json hks = Json::array();
        for (int i = 0; i < kHotkeyCount; ++i) {
            Json o = Json::object();
            o["mods"] = static_cast<int>(s.hotkeys[i].mods);
            o["vk"] = static_cast<int>(s.hotkeys[i].vk);
            hks.push_back(std::move(o));
        }
        j["hotkeys"] = std::move(hks);
    }
    {
        Json ts = Json::array();
        for (int i = 0; i < 12; ++i) ts.push_back(std::max(0, std::min(4, s.tab_scale_mode[i])));
        j["tab_scale_mode"] = std::move(ts);
    }

    const char* prov_str = "gemini";
    if (s.ai_provider == AiProvider::OpenAI) prov_str = "openai";
    else if (s.ai_provider == AiProvider::Anthropic) prov_str = "anthropic";
    j["ai_provider"] = prov_str;
    j["api_key"] = protect_secret(config_dir, "api_key", s.api_key);
    j["ai_model"] = s.ai_model.empty() ? default_model_name(s.ai_provider) : s.ai_model;
    j["gmail_email"] = s.gmail_email;
    j["gmail_app_password"] = protect_secret(config_dir, "gmail_app_password", s.gmail_app_password);
    j["weather_city"] = s.weather_city;
    return write_text_file(path_join(config_dir, "config.json"), j.dump(2) + "\n", true);
}

std::vector<CalendarEvent> load_events(const std::string& config_dir) {
    std::vector<CalendarEvent> out;
    std::string raw;
    if (!read_text_file(path_join(config_dir, "events.json"), raw)) {
        return out;
    }
    Json j;
    if (!Json::parse(raw, j) || !j.is_array()) {
        return out;
    }
    for (const auto& item : j.as_array()) {
        if (!item.is_object()) continue;
        CalendarEvent ev;
        ev.id = item.get("id").as_string_or("ev");
        ev.title = item.get("title").as_string_or("Event");
        ev.start_min = item.get("start_min").as_int(9 * 60);
        ev.end_min = item.get("end_min").as_int(ev.start_min + 30);
        ev.location = item.get("location").as_string_or("");
        ev.join_url = item.get("join_url").as_string_or("");
        ev.day_of_month = item.get("day_of_month").as_int(17);
        ev.color_index = item.get("color_index").as_int(0);
        out.push_back(std::move(ev));
    }
    return out;
}

bool save_events(const std::string& config_dir, const std::vector<CalendarEvent>& events) {
    Json arr = Json::array();
    for (const auto& ev : events) {
        Json item = Json::object();
        item["id"] = ev.id;
        item["title"] = ev.title;
        item["start_min"] = ev.start_min;
        item["end_min"] = ev.end_min;
        item["location"] = ev.location;
        item["join_url"] = ev.join_url;
        item["day_of_month"] = ev.day_of_month;
        item["color_index"] = ev.color_index;
        arr.push_back(std::move(item));
    }
    return write_text_file(path_join(config_dir, "events.json"), arr.dump(2) + "\n", true);
}

std::vector<AppEntry> load_apps(const std::string& config_dir) {
    std::vector<AppEntry> out;
    std::string raw;
    if (!read_text_file(path_join(config_dir, "apps.json"), raw)) {
        return out;
    }
    Json j;
    if (!Json::parse(raw, j) || !j.is_array()) {
        return out;
    }
    for (const auto& item : j.as_array()) {
        if (!item.is_object()) continue;
        AppEntry a;
        a.path = item.get("path").as_string_or("");
        a.name = item.get("name").as_string_or("");
        if (a.path.empty() || a.name.empty()) continue;
        a.launch_count = item.get("launch_count").as_int(0);
        a.use_count = item.get("use_count").as_int(0);
        a.last_used_epoch = item.get("last_used_epoch").as_int64(0);
        a.pinned = item.get("pinned").as_bool(false);
        a.hidden = item.get("hidden").as_bool(false);
        a.custom = item.get("custom").as_bool(false);
        out.push_back(std::move(a));
    }
    return out;
}

bool save_apps(const std::string& config_dir, const std::vector<AppEntry>& apps) {
    Json arr = Json::array();
    for (const auto& a : apps) {
        if (a.path.empty() || a.name.empty()) continue;
        Json item = Json::object();
        item["path"] = a.path;
        item["name"] = a.name;
        item["launch_count"] = a.launch_count;
        item["use_count"] = a.use_count;
        item["last_used_epoch"] = a.last_used_epoch;
        item["pinned"] = a.pinned;
        item["hidden"] = a.hidden;
        item["custom"] = a.custom;
        arr.push_back(std::move(item));
    }
    return write_text_file(path_join(config_dir, "apps.json"), arr.dump(2) + "\n", true);
}

void load_chats(const std::string& config_dir, std::vector<ChatSession>& out_sessions, int& out_active_idx) {
    out_sessions.clear();
    out_active_idx = 0;
    std::string raw;
    if (!read_text_file(path_join(config_dir, "chats.json"), raw)) {
        return;
    }
    Json j;
    if (!Json::parse(raw, j) || !j.is_object()) {
        return;
    }
    const Json& arr = j.get("sessions");
    if (arr.is_array()) {
        uint64_t next_id = 1;
        for (const auto& item : arr.as_array()) {
            if (!item.is_object()) continue;
            if (out_sessions.size() >= 8) break;
            ChatSession cs;
            uint64_t raw_id = static_cast<uint64_t>(std::max<int64_t>(0, item.get("id").as_int64(0)));
            bool dup = (raw_id == 0);
            for (const auto& ex : out_sessions) {
                if (ex.id == raw_id) {
                    dup = true;
                    break;
                }
            }
            if (dup) {
                while (true) {
                    bool used = false;
                    for (const auto& ex : out_sessions) {
                        if (ex.id == next_id) { used = true; break; }
                    }
                    if (!used) break;
                    ++next_id;
                }
                cs.id = next_id++;
            } else {
                cs.id = raw_id;
                if (raw_id >= next_id) next_id = raw_id + 1;
            }
            cs.title = item.get("title").as_string_or("");
            cs.input = item.get("input").as_string_or("");
            const Json& msgs = item.get("messages");
            if (msgs.is_array()) {
                for (const auto& mv : msgs.as_array()) {
                    if (!mv.is_object()) continue;
                    ChatMessage cm;
                    cm.is_user = mv.get("is_user").as_bool(true);
                    cm.text = mv.get("text").as_string_or("");
                    cm.attachment_label = mv.get("attachment").as_string_or("");
                    if (cm.text.empty() && cm.attachment_label.empty()) continue;
                    cs.messages.push_back(std::move(cm));
                    if (cs.messages.size() > 20) {
                        cs.messages.erase(cs.messages.begin());
                    }
                }
            }
            out_sessions.push_back(std::move(cs));
        }
    }
    if (!out_sessions.empty()) {
        int act = j.get("active").as_int(0);
        out_active_idx = std::max(0, std::min(static_cast<int>(out_sessions.size()) - 1, act));
    }
}

bool save_chats(const std::string& config_dir, const std::vector<ChatSession>& sessions, int active_idx) {
    Json root = Json::object();
    root["active"] = std::max(0, active_idx);
    Json arr = Json::array();
    size_t count = std::min<size_t>(8, sessions.size());
    for (size_t i = 0; i < count; ++i) {
        const auto& cs = sessions[i];
        Json item = Json::object();
        item["id"] = static_cast<int64_t>(cs.id);
        item["title"] = cs.title;
        item["input"] = cs.input;
        Json msgs = Json::array();
        size_t start = (cs.messages.size() > 20) ? (cs.messages.size() - 20) : 0;
        for (size_t m = start; m < cs.messages.size(); ++m) {
            Json mv = Json::object();
            mv["is_user"] = cs.messages[m].is_user;
            mv["text"] = cs.messages[m].text;
            if (!cs.messages[m].attachment_label.empty()) {
                mv["attachment"] = cs.messages[m].attachment_label;
            }
            msgs.push_back(std::move(mv));
        }
        item["messages"] = std::move(msgs);
        arr.push_back(std::move(item));
    }
    root["sessions"] = std::move(arr);
    return write_text_file(path_join(config_dir, "chats.json"), root.dump(2) + "\n", true);
}

bool load_runtime_info(const std::string& config_dir, RuntimeInfo& out) {
    std::string raw;
    if (!read_text_file(path_join(config_dir, "runtime.json"), raw)) {
        return false;
    }
    Json j;
    if (!Json::parse(raw, j) || !j.is_object()) {
        return false;
    }
    out.port = j.get("port").as_int(0);
    out.token = j.get("token").as_string_or("");
    out.pid = j.get("pid").as_int64(0);
    return out.port > 0 && !out.token.empty();
}

bool save_runtime_info(const std::string& config_dir, const RuntimeInfo& info) {
    Json j = Json::object();
    j["port"] = info.port;
    j["token"] = info.token;
    j["pid"] = info.pid;
    return write_text_file(path_join(config_dir, "runtime.json"), j.dump(2) + "\n", true);
}

void remove_runtime_info(const std::string& config_dir) {
    remove_file_if_exists(path_join(config_dir, "runtime.json"));
}

} // namespace piko
