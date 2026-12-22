#pragma once
#include "platform.hpp"

namespace core {
// SHA-1 файлу (для перевірки завантажених модів)
inline std::string sha1File(const fs::path& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return "";
    uint32_t h[5] = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u};
    unsigned char block[64];
    size_t blen = 0;
    uint64_t total = 0;
    auto rol = [](uint32_t x, int n) { return (x << n) | (x >> (32 - n)); };
    auto process = [&](const unsigned char* b) {
        uint32_t w[80];
        for (int i = 0; i < 16; ++i)
            w[i] = (uint32_t(b[4 * i]) << 24) | (uint32_t(b[4 * i + 1]) << 16) |
                   (uint32_t(b[4 * i + 2]) << 8) | uint32_t(b[4 * i + 3]);
        for (int i = 16; i < 80; ++i) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b2 = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i) {
            uint32_t fn, k;
            if (i < 20) { fn = (b2 & c) | (~b2 & d); k = 0x5A827999u; }
            else if (i < 40) { fn = b2 ^ c ^ d; k = 0x6ED9EBA1u; }
            else if (i < 60) { fn = (b2 & c) | (b2 & d) | (c & d); k = 0x8F1BBCDCu; }
            else { fn = b2 ^ c ^ d; k = 0xCA62C1D6u; }
            uint32_t temp = rol(a, 5) + fn + e + k + w[i];
            e = d; d = c; c = rol(b2, 30); b2 = a; a = temp;
        }
        h[0] += a; h[1] += b2; h[2] += c; h[3] += d; h[4] += e;
    };
    std::vector<char> buf(65536);
    while (true) {
        f.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        std::streamsize n = f.gcount();
        if (n <= 0) break;
        total += static_cast<uint64_t>(n);
        for (std::streamsize i = 0; i < n; ++i) {
            block[blen++] = static_cast<unsigned char>(buf[static_cast<size_t>(i)]);
            if (blen == 64) { process(block); blen = 0; }
        }
    }
    block[blen++] = 0x80;
    if (blen > 56) {
        while (blen < 64) block[blen++] = 0;
        process(block);
        blen = 0;
    }
    while (blen < 56) block[blen++] = 0;
    uint64_t bits = total * 8;
    for (int i = 7; i >= 0; --i) block[blen++] = static_cast<unsigned char>((bits >> (8 * i)) & 0xFF);
    process(block);
    static const char* hex = "0123456789abcdef";
    std::string out;
    for (uint32_t v : h)
        for (int i = 7; i >= 0; --i) out += hex[(v >> (4 * i)) & 0xF];
    return out;
}
// ---------- HTTP ----------

struct CurlHandle {
    CURL* h;
    CurlHandle() : h(curl_easy_init()) {}
    ~CurlHandle() { if (h) curl_easy_cleanup(h); }
};
inline CURL* curlHandle() {
    thread_local CurlHandle c;  // свій handle для кожного потоку
    return c.h;
}

inline size_t writeStr(char* p, size_t s, size_t n, void* ud) {
    auto& str = *static_cast<std::string*>(ud);
    if (str.size()+s*n > 32*1024*1024) return 0;
    try { str.append(p, s*n); } catch (...) { return 0; }
    return s * n;
}

// Per-worker transfer accounting. Catalog thumbnails have no meter.
struct TransferMeter {
    std::atomic<bool> paused{false}, cancelled{false};
    std::atomic<std::uint64_t> bytes{0}, expected{0}, received{0};
};
inline thread_local TransferMeter* activeMeter=nullptr;
inline std::atomic<std::uint64_t> launchBytes{0};
struct MeterScope {
    TransferMeter* prior=activeMeter;
    explicit MeterScope(TransferMeter& m) {activeMeter=&m;}
    ~MeterScope(){activeMeter=prior;}
};
inline bool stopping() {
    return g_cancel || (launchTask && cancelLaunch) || (activeMeter && activeMeter->cancelled);
}

inline int transferControl(void*, curl_off_t total, curl_off_t now, curl_off_t, curl_off_t) {
    if (activeMeter && total>0) {
        activeMeter->expected=total;
        activeMeter->received=now;
    }
    while (((launchTask && pauseLaunch) || (activeMeter && activeMeter->paused)) && !stopping())
        std::this_thread::sleep_for(std::chrono::milliseconds(75));
    return stopping() ? 1 : 0;
}

inline void checkCancel() {
    if (transferControl(nullptr,0,0,0,0)) throw std::runtime_error("Скасовано");
}

inline void setCommon(CURL* c, const std::string& url) {
    checkCancel();
    if (!c || url.rfind("https://", 0) != 0) throw std::runtime_error("Потрібен HTTPS");
    curl_easy_reset(c);
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 6L);
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "https");
#else
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS, static_cast<long>(CURLPROTO_HTTPS));
#endif
    curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
    static const std::string agent = std::string("DenyRun0/CyberLauncher/") + launcherVersion +
                                     " (github.com/DenyRun0/CyberLauncher)";
    curl_easy_setopt(c, CURLOPT_USERAGENT, agent.c_str());
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 30L);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, transferControl);
}

inline std::string httpGet(const std::string& url) {
    CURL* c = curlHandle();
    std::string body;
    setCommon(c, url);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, writeStr);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 45L);
    auto result = curl_easy_perform(c);
    checkCancel();
    if (result != CURLE_OK)
        throw std::runtime_error(std::string(curl_easy_strerror(result)) + " · " + url.substr(0,url.find('?')));
    return body;
}

// Запис у сусідній файл. До успішної перевірки попередня версія доступна.
struct PendingFile {
    fs::path path;
    explicit PendingFile(const fs::path& dest) : path(dest) {
        static std::atomic<unsigned long> id{0};
        fs::create_directories(dest.parent_path());
        path += ".part-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())
              + "-" + std::to_string(++id);
    }
    ~PendingFile() { std::error_code ec; fs::remove(path, ec); }
};

inline void saveJson(const fs::path& dest, const json& j) {
    PendingFile tmp(dest);
    std::ofstream out;
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out.open(tmp.path, std::ios::binary);
    out << j.dump(2);
    out.close();
    fs::rename(tmp.path, dest);
}

inline bool validFile(const fs::path& path, std::uintmax_t size, const std::string& hash) {
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(path, ec))) return false;
    auto actual = fs::file_size(path, ec);
    return !ec && actual && (!size || actual == size) && (hash.empty() || sha1File(path) == hash);
}

inline size_t writeFile(char* p, size_t s, size_t n, void* ud) {
    auto& out = *static_cast<std::ofstream*>(ud);
    if (!out.write(p,s*n)) return 0;
    if (activeMeter) activeMeter->bytes+=s*n;
    if (launchTask) launchBytes+=s*n;
    return s*n;
}

inline bool downloadFile(const std::string& url, const fs::path& dest,
                         std::uintmax_t expected = 0, const std::string& hash = "") {
    checkCancel();
    if (validFile(dest, expected, hash)) return true;
    for (int attempt = 0; attempt < 3; ++attempt) {
        PendingFile tmp(dest);
        std::ofstream out(tmp.path, std::ios::binary);
        if (!out) throw std::runtime_error("Немає доступу до " + u8(dest));
        CURL* c = curlHandle();
        setCommon(c, url);
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, writeFile);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, &out);
        if (expected) curl_easy_setopt(c, CURLOPT_MAXFILESIZE_LARGE, static_cast<curl_off_t>(expected));
        auto result = curl_easy_perform(c);
        out.close();
        checkCancel();
        if (result == CURLE_OK && out && validFile(tmp.path, expected, hash)) {
            fs::rename(tmp.path, dest);
            return true;
        }
    }
    return false;
}

struct Resource {
    std::string url;
    fs::path dest;
    std::uintmax_t size;
    std::string hash;
};

// Окремий CURL handle на потік. Завдання з однаковими шляхами об'єднуються.
template<class Fetch>
inline void parallelFiles(const std::vector<Resource>& files, Status& st, Fetch fetch, unsigned count=6) {
    using Clock = std::chrono::steady_clock;
    auto start = Clock::now();
    std::uintmax_t bytes = 0, total = 0;
    std::vector<const Resource*> pending;
    std::set<fs::path> unique;
    for (const auto& item : files) {
        checkCancel();
        if (!unique.insert(item.dest).second || validFile(item.dest,item.size,item.hash)) continue;
        pending.push_back(&item);
        total += item.size;
    }
    std::mutex lock;
    size_t cursor = 0, done = 0;
    std::exception_ptr failure;
    const bool launching = launchTask;
    auto run = [&] {
        launchTask = launching;
        try {
            for (;;) {
                const Resource* item;
                {
                    std::lock_guard<std::mutex> guard(lock);
                    if (failure || cursor == pending.size()) return;
                    item = pending[cursor++];
                }
                checkCancel();
                if (!fetch(*item)) throw std::runtime_error("Не вдалося завантажити " + u8(item->dest.filename()));
                std::lock_guard<std::mutex> guard(lock);
                bytes += item->size;
                ++done;
                st.progress = .30f + .60f * float(done) / float(pending.size());
                if (done % 10 && done != pending.size() && done>1) continue;
                double rate = bytes / std::max(.01, std::chrono::duration<double>(Clock::now()-start).count());
                std::ostringstream label;
                label << "Ресурси " << done << "/" << pending.size();
                if (rate > 0) {
                    label.precision(1);
                    label << " · " << std::fixed << rate/1048576 << " МБ/с · ~"
                          << static_cast<long long>((total-bytes)/rate) << " с";
                }
                st.setText(label.str());
            }
        } catch (...) {
            std::lock_guard<std::mutex> guard(lock);
            if (!failure) failure = std::current_exception();
        }
    };
    std::vector<std::thread> pool;
    pool.reserve(8);
    try {
        for (size_t i=0; i<std::clamp(count,1u,8u) && i<pending.size(); ++i) pool.emplace_back(run);
    } catch (...) {
        for (auto& t:pool) t.join();
        throw;
    }
    for (auto& t:pool) t.join();
    if (failure) std::rethrow_exception(failure);
    st.progress = .90f;
}

// ---------- Версії ----------

inline const char* kManifestUrl =
    "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json";

// Лише версії 1.19 і новіші: у них простий формат бібліотек
inline std::vector<VersionInfo> fetchVersions() {
    fs::path cache = rootDir() / "version_manifest.json";
    json manifest;
    try {
        std::string body = httpGet(kManifestUrl);
        manifest = json::parse(body);
        fs::create_directories(cache.parent_path());
        if (!manifest.at("versions").is_array()) throw std::runtime_error("Некоректний список версій");
        saveJson(cache, manifest);
    } catch (const std::exception&) {
        if (!fs::exists(cache)) throw;  // ні інтернету, ні кешу
        std::ifstream f(cache);
        manifest = json::parse(f);
    }
    std::vector<VersionInfo> out;
    for (auto& v : manifest["versions"]) {
        if (v["releaseTime"].get<std::string>() < "2022-06-07") continue;
        out.push_back({v["id"].get<std::string>(), v["type"].get<std::string>(),
                       v["url"].get<std::string>()});
    }
    return out;
}

}
