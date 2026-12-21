#pragma once
// Логіка лаунчера: список версій, завантаження файлів, запуск Java.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif
#include <atomic>
#include <chrono>
#include <sstream>
#include <memory>
#include <condition_variable>
#include <exception>
#include <utility>
#include <limits>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <filesystem>
#include <functional>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace core {

namespace fs = std::filesystem;
using json = nlohmann::json;

inline constexpr char launcherVersion[] = "3.2.0";
inline std::atomic<bool> g_cancel{false};
inline std::atomic<bool> pauseLaunch{false}, cancelLaunch{false};
inline thread_local bool launchTask = false;
struct LaunchScope {
    bool old = launchTask;
    LaunchScope() { launchTask = true; }
    ~LaunchScope() { launchTask = old; }
};

// ---------- Платформа ----------

#if defined(_WIN32)
inline constexpr bool kIsWindows = true;
inline constexpr const char* kOsName = "windows";  // назва ОС у правилах Mojang
inline constexpr char kPathSep = ';';              // роздільник classpath
#elif defined(__APPLE__)
inline constexpr bool kIsWindows = false;
inline constexpr const char* kOsName = "osx";
inline constexpr char kPathSep = ':';
#else
inline constexpr bool kIsWindows = false;
inline constexpr const char* kOsName = "linux";
inline constexpr char kPathSep = ':';
#endif

#if defined(__aarch64__) || defined(_M_ARM64)
inline constexpr const char* kArch = "arm64";
#elif defined(__x86_64__) || defined(_M_X64)
inline constexpr const char* kArch = "x86_64";
#else
inline constexpr const char* kArch = "x86";
#endif

// Шлях у UTF-8 (на Windows path::string() дає локальну кодову сторінку, а Java чекає UTF-8)
inline std::string u8(const std::filesystem::path& p) {
    auto s = p.u8string();  // std::string у C++17, std::u8string у C++20
    return std::string(s.begin(), s.end());
}

// Папка, де лежить тека game.
//  1) Збірка на машині розробника: LAUNCHER_ROOT з CMake (діє, лише якщо ця тека існує тут).
//  2) Windows (zip з релізу): тека з exe, тож усе портативне.
//  3) macOS (.app): ~/Library/Application Support/CyberLauncher (поруч з .app писати не можна).
inline fs::path testRoot;
inline std::filesystem::path projectDir() {
    if (!testRoot.empty()) return testRoot;
    namespace sfs = std::filesystem;
#ifdef LAUNCHER_ROOT
    {
        std::error_code ec;
        sfs::path r(LAUNCHER_ROOT);
        if (sfs::exists(r / "CMakeLists.txt", ec)) return r;
    }
#endif
#if defined(_WIN32)
    std::wstring buf(32768, L'\0');
    DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (n == 0 || n >= buf.size()) return sfs::current_path();
    buf.resize(n);
    sfs::path dir = sfs::path(buf).parent_path();
    const std::string leaf = dir.filename().string();
    // build/Release/CyberLauncher.exe (Visual Studio) -> корінь проєкту
    if (leaf == "Release" || leaf == "Debug" || leaf == "RelWithDebInfo" || leaf == "MinSizeRel")
        return dir.parent_path().parent_path();
    if (leaf == "build") return dir.parent_path();
    return dir;  // розпакований реліз: все лежить поруч з exe
#elif defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::string buf(size, '\0');
    if (_NSGetExecutablePath(buf.data(), &size) != 0) return sfs::current_path();
    sfs::path exe = sfs::canonical(sfs::path(buf.c_str()));
    if (exe.parent_path().filename() == "MacOS") {  // CyberLauncher.app/Contents/MacOS/CyberLauncher
        const char* home = std::getenv("HOME");
        if (home) return sfs::path(home) / "Library" / "Application Support" / "CyberLauncher";
    }
    return exe.parent_path().parent_path();  // build/launcher -> проєкт
#else
    if (auto p = std::getenv("XDG_DATA_HOME"); p && sfs::path(p).is_absolute())
        return sfs::path(p) / "CyberLauncher";
    if (auto p = std::getenv("HOME")) return sfs::path(p) / ".local/share/CyberLauncher";
    return sfs::current_path();
#endif
}

// Усі дані гри (версії, бібліотеки, ресурси, світи) лежать у <проєкт>/game
inline fs::path rootDir() { return projectDir() / "game"; }

struct VersionInfo {
    std::string id, type, url;
};

// Стан, який оновлює робочий потік і читає вікно
struct Status {
    std::atomic<int> javaMajor{0};
    std::atomic<int> exitCode{0};
    std::atomic<float> progress{0.f};
    std::atomic<bool> busy{false};
    std::atomic<bool> gameRunning{false};
    std::mutex m;
    std::string text;
    std::vector<std::string> lines;

    void setText(const std::string& s) {
        std::lock_guard<std::mutex> l(m);
        text = s;
    }
    void log(const std::string& s) {
        std::lock_guard<std::mutex> l(m);
        text = s;
        lines.push_back(s);
    }
};

inline std::string urlEncode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}

// "net.fabricmc:fabric-loader:0.15.11" -> "net/fabricmc/fabric-loader/0.15.11/fabric-loader-0.15.11.jar"
inline std::string mavenPath(const std::string& name) {
    std::vector<std::string> parts;
    size_t start = 0, pos;
    while ((pos = name.find(':', start)) != std::string::npos) {
        parts.push_back(name.substr(start, pos - start));
        start = pos + 1;
    }
    parts.push_back(name.substr(start));
    if (parts.size() < 3) throw std::runtime_error("Некоректна назва бібліотеки: " + name);
    std::string group = parts[0];
    for (char& ch : group)
        if (ch == '.') ch = '/';
    std::string file = parts[1] + "-" + parts[2];
    if (parts.size() > 3) file += "-" + parts[3];
    return group + "/" + parts[1] + "/" + parts[2] + "/" + file + ".jar";
}

// Завантажувати файли дозволено лише з відомих хостів Modrinth
inline bool allowedDownloadUrl(const std::string& u) {
    static const char* prefixes[] = {"https://cdn.modrinth.com/", "https://github.com/",
                                     "https://raw.githubusercontent.com/", "https://gitlab.com/"};
    for (const char* p : prefixes)
        if (u.rfind(p, 0) == 0) return true;
    return false;
}

// Безпечне ім'я файлу чи слаг: лише літери, цифри, '-', '_' (і '.', якщо дозволено)
inline std::string safeName(const std::string& s, bool allowDot) {
    std::string out;
    for (unsigned char c : s)
        out += (std::isalnum(c) || c == '-' || c == '_' || (allowDot && c == '.')) ? static_cast<char>(c) : '_';
    if (out.empty() || out == "." || out == "..") out = "_";
    return out;
}

// Відносний шлях із файлу збірки: без абсолютних шляхів і ".."
inline fs::path safeRelPath(const std::string& rel) {
    const auto p=fs::u8path(rel);
    // Windows розрізняє корінь поточного диска та абсолютний шлях із літерою.
    if (rel.empty() || rel.front()=='/' || p.has_root_path() ||
        rel.find(':') != std::string::npos || rel.find(char(0)) != std::string::npos || rel.find('\\') != std::string::npos)
        throw std::runtime_error("Небезпечний шлях у збірці: " + rel);
    for (const auto& part : p) {
        const auto name=u8(part);
        if (name.empty() || name=="." || name==".." || name.back()==' ' || name.back()=='.')
            throw std::runtime_error("Небезпечний шлях у збірці: " + rel);
    }
    return p.lexically_normal();
}

#ifdef _WIN32
inline std::wstring widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

// Екранування одного аргументу за правилами CommandLineToArgvW
inline std::wstring quoteArg(const std::wstring& a) {
    if (!a.empty() && a.find_first_of(L" \t\n\v\"") == std::wstring::npos) return a;
    std::wstring r = L"\"";
    for (size_t i = 0;; ++i) {
        size_t bs = 0;
        while (i < a.size() && a[i] == L'\\') { ++bs; ++i; }
        if (i == a.size()) { r.append(bs * 2, L'\\'); break; }
        if (a[i] == L'"') { r.append(bs * 2 + 1, L'\\'); r += L'"'; }
        else { r.append(bs, L'\\'); r += a[i]; }
    }
    r += L'"';
    return r;
}

inline std::wstring buildCommandLine(const std::vector<std::string>& args) {
    std::wstring cmd;
    for (size_t i = 0; i < args.size(); ++i) {
        if (i) cmd += L' ';
        cmd += quoteArg(widen(args[i]));
    }
    return cmd;
}
#endif

// Запускає зовнішню програму без оболонки, повертає код завершення
inline int runCommand(std::vector<std::string> args) {
#ifdef _WIN32
    std::wstring cmd = buildCommandLine(args);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                        nullptr, &si, &pi))
        return -1;
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return static_cast<int>(code);
#else
    std::vector<char*> argv;
    for (auto& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        execv(argv[0], argv.data());
        _exit(127);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

} // namespace core
