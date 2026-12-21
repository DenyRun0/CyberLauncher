#pragma once
#include "downloads.hpp"

namespace core {
// ---------- Java ----------

#ifdef __APPLE__
inline std::string runCapture(const std::string& cmd) {
    std::string out;
    FILE* p = popen(cmd.c_str(), "r");
    if (!p) return out;
    char buf[256];
    while (fgets(buf, sizeof buf, p)) out += buf;
    pclose(p);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
    return out;
}
#endif

inline fs::path javaExeIn(const fs::path& home) {
    return home / "bin" / (kIsWindows ? "java.exe" : "java");
}

// Мажорна версія JDK за файлом "release" (JAVA_VERSION="17.0.9" або "1.8.0_392"). 0 - невідомо.
inline int javaMajorOfHome(const fs::path& home) {
    std::ifstream f(home / "release");
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("JAVA_VERSION=", 0) != 0) continue;
        std::string v = line.substr(13);
        v.erase(std::remove(v.begin(), v.end(), '"'), v.end());
        v.erase(std::remove(v.begin(), v.end(), '\r'), v.end());
        int a = std::atoi(v.c_str());
        if (a == 1) {  // 1.8.0 -> 8
            size_t dot = v.find('.');
            if (dot != std::string::npos) return std::atoi(v.c_str() + dot + 1);
        }
        return a;
    }
    return 0;
}

// Рекурсивно шукає у root папки, що виглядають як JDK/JRE (є bin/java і файл release)
inline void scanJavaHomes(const fs::path& root, int depth, std::vector<fs::path>& out) {
    std::error_code ec;
    if (depth < 0 || !fs::is_directory(root, ec)) return;
    if (fs::exists(javaExeIn(root), ec) && fs::exists(root / "release", ec)) {
        out.push_back(root);
        return;
    }
    if (fs::exists(javaExeIn(root / "Contents" / "Home"), ec)) {  // macOS .jdk
        out.push_back(root / "Contents" / "Home");
        return;
    }
    for (const auto& e : fs::directory_iterator(root, ec))
        if (e.is_directory(ec)) scanJavaHomes(e.path(), depth - 1, out);
}

// Шукає встановлену Java потрібної версії
inline std::string findJava(int major) {
#ifdef __APPLE__
    for (std::string v : {std::to_string(major), std::to_string(major) + "+"}) {
        std::string home = runCapture("/usr/libexec/java_home -v " + v + " 2>/dev/null");
        if (!home.empty() && javaMajorOfHome(home) == major && fs::exists(home + "/bin/java")) return home + "/bin/java";
    }
    return "";
#else
    std::vector<fs::path> homes;
    auto env = [](const char* name) -> fs::path {
        const char* v = std::getenv(name);
        return v ? fs::path(v) : fs::path();
    };
    std::error_code ec;
    if (fs::path jh = env("JAVA_HOME"); !jh.empty() && fs::exists(javaExeIn(jh), ec)) homes.push_back(jh);

    std::vector<fs::path> roots;
    if (kIsWindows) {
        for (const char* var : {"ProgramFiles", "ProgramW6432", "ProgramFiles(x86)"}) {
            fs::path pf = env(var);
            if (pf.empty()) continue;
            for (const char* d : {"Eclipse Adoptium", "Java", "Microsoft", "Zulu", "Amazon Corretto",
                                  "BellSoft", "Semeru", "AdoptOpenJDK", "OpenJDK"})
                roots.push_back(pf / d);
        }
        if (fs::path ad = env("APPDATA"); !ad.empty())  // Java з офіційного лаунчера Minecraft
            roots.push_back(ad / ".minecraft" / "runtime");
        if (fs::path up = env("USERPROFILE"); !up.empty()) roots.push_back(up / ".jdks");
    } else {
        roots = {"/usr/lib/jvm", "/usr/lib64/jvm", "/opt/java", "/opt/jdk"};
        if (fs::path h = env("HOME"); !h.empty()) {
            roots.push_back(h / ".jdks");
            roots.push_back(h / ".sdkman" / "candidates" / "java");
        }
    }
    for (const auto& r : roots) scanJavaHomes(r, 4, homes);

    for (const auto& h : homes)
        if (javaMajorOfHome(h) == major) return u8(javaExeIn(h));
    return "";
#endif
}
// ---------- Автоматичне завантаження Java ----------

// Java, яку лаунчер сам завантажив: <game>/runtime/java-<версія>
inline std::string findBundledJava(int major) {
    std::vector<fs::path> homes;
    scanJavaHomes(rootDir() / "runtime" / ("java-" + std::to_string(major)), 4, homes);
    for (const auto& h : homes) {
        std::error_code ec;
        if (javaMajorOfHome(h) == major && fs::exists(javaExeIn(h), ec)) return u8(javaExeIn(h));
    }
    return "";
}

// Повертає шлях до java потрібної мажорної версії. Якщо її немає ні у лаунчері, ні в системі,
// завантажує Temurin JDK з Adoptium у <game>/runtime.
inline std::string ensureJava(int major, Status& st) {
    std::string j = findBundledJava(major);
    if (!j.empty()) return j;
    j = findJava(major);
    if (!j.empty()) return j;

#if defined(_WIN32)
    const char* aos = "windows";
    const char* ext = "zip";
#elif defined(__APPLE__)
    const char* aos = "mac";
    const char* ext = "tar.gz";
#else
    const char* aos = "linux";
    const char* ext = "tar.gz";
#endif
    const std::string karch = kArch;
    const char* aarch = karch == "arm64" ? "aarch64" : (karch == "x86_64" ? "x64" : "x32");

    const std::string url = "https://api.adoptium.net/v3/binary/latest/" + std::to_string(major) +
                            "/ga/" + aos + "/" + aarch + "/jdk/hotspot/normal/eclipse";
    const fs::path archive = rootDir() / "cache" / ("java-" + std::to_string(major) + "." + ext);
    const fs::path dest = rootDir() / "runtime" / ("java-" + std::to_string(major));

    st.log("Java " + std::to_string(major) + " не знайдено, завантажую (~200 МБ) ...");
    std::error_code ec;
    fs::remove(archive, ec);  // не використовуємо недокачаний файл з минулого разу
    if (!downloadFile(url, archive))
        throw std::runtime_error("Не вдалося завантажити Java " + std::to_string(major) +
                                 ". Встанови JDK вручну з adoptium.net");
    checkCancel();

    st.log("Розпаковую Java ...");
    fs::remove_all(dest, ec);
    fs::create_directories(dest);
    int code;
    if (kIsWindows) {
        const char* sr = std::getenv("SystemRoot");
        std::string tar = std::string(sr ? sr : "C:\\Windows") + "\\System32\\tar.exe";
        code = runCommand({tar, "-xf", u8(archive), "-C", u8(dest)});
    } else {
        code = runCommand({"/usr/bin/tar", "-xzf", u8(archive), "-C", u8(dest)});
    }
    fs::remove(archive, ec);
    if (code != 0) {
        fs::remove_all(dest, ec);
        throw std::runtime_error("Не вдалося розпакувати Java (код " + std::to_string(code) + ")");
    }

    j = findBundledJava(major);
    if (j.empty()) {
        fs::remove_all(dest, ec);
        throw std::runtime_error("Після розпакування Java " + std::to_string(major) + " не знайдено");
    }
    return j;
}

} // namespace core
