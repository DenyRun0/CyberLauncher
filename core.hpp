#pragma once
#include "profiles.hpp"
#include "java.hpp"
#include "loaders.hpp"
#include "diagnostics.hpp"
#include "account.hpp"
#include "dependencies.hpp"

namespace core {
// ---------- Правила та аргументи ----------

inline bool rulesAllow(const json& obj) {
    if (!obj.contains("rules")) return true;
    bool allowed = false;
    for (auto& r : obj["rules"]) {
        bool match = true;
        if (r.contains("features")) match = false;
        if (r.contains("os")) {
            auto& os = r["os"];
            if (os.contains("name") && os["name"] != kOsName) match = false;
            // "arch": "x86" означає 32-бітну систему, "arm64" - ARM
            if (os.contains("arch")) {
                const std::string a = os["arch"].get<std::string>();
                if (a != kArch) match = false;
            }
            if (os.contains("version")) match = false;
        }
        if (match) allowed = (r["action"] == "allow");
    }
    return allowed;
}

inline void collectArgs(const json& arr, std::vector<std::string>& out) {
    for (auto& a : arr) {
        if (a.is_string()) { out.push_back(a.get<std::string>()); continue; }
        if (!rulesAllow(a)) continue;
        auto& v = a["value"];
        if (v.is_string()) out.push_back(v.get<std::string>());
        else for (auto& x : v) out.push_back(x.get<std::string>());
    }
}

inline std::string substitute(std::string s, const std::map<std::string, std::string>& vars) {
    for (auto& kv : vars) {
        std::string key = "${" + kv.first + "}";
        size_t pos;
        while ((pos = s.find(key)) != std::string::npos) s.replace(pos, key.size(), kv.second);
    }
    return s;
}
// The game metadata declares which Quick Play flags are supported.
// Pass the target verbatim as one process argument, outside placeholder substitution.
inline void appendQuickPlay(const json& gameArgs, const fs::path& instance,
                            const std::string& world, std::vector<std::string>& args,
                            const std::string& server={}) {
    if (world.empty() && server.empty()) return;
    if (!world.empty()) worldPath(instance,world);
    if (!server.empty() && (!world.empty() || server.size()>255 || server.front()=='-' ||
        server.find_first_of(" /@?#\\\t\n\r")!=std::string::npos || server.find(char(0))!=std::string::npos))
        throw std::runtime_error("Перевір адресу сервера");
    const std::string flag=server.empty()?"--quickPlaySingleplayer":"--quickPlayMultiplayer";
    for (const auto& entry:gameArgs) {
        if (!entry.is_object() || !entry.contains("value")) continue;
        const auto& flags=entry["value"];
        if (flags.is_array() && std::find(flags.begin(),flags.end(),flag)!=flags.end()) {
            args.insert(args.end(),{flag,server.empty()?world:server});
            return;
        }
    }
    throw std::runtime_error("Версія без Quick Play. Запусти гру з головної сторінки.");
}

// ---------- Встановлення і запуск ----------

// ---------- Запуск процесу гри ----------

// Запускає Java з аргументами args (args[0] - java), вивід пише у logPath.
// Окремий потік чекає на завершення гри й оновлює Status.
inline void spawnGame(const std::vector<std::string>& args, const fs::path& gameDir,
                      const fs::path& logPath, Status& st) {
    const std::string logStr = u8(logPath);
    auto onExit = [&st, logStr](int code) {
        st.exitCode = code;
        st.gameRunning = false;
        st.log(code == 0 ? "Гру закрито"
                         : "Гра завершилась з кодом " + std::to_string(code) + ". Деталі: " + logStr);
    };
#ifdef _WIN32
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof sa;
    sa.bInheritHandle = TRUE;
    HANDLE hLog = CreateFileW(logPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    HANDLE hNul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = hNul;
    si.hStdOutput = hLog;
    si.hStdError = hLog;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = buildCommandLine(args);
    const std::wstring wdir = gameDir.wstring();
    const BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                   nullptr, wdir.c_str(), &si, &pi);
    if (hLog != INVALID_HANDLE_VALUE) CloseHandle(hLog);
    if (hNul != INVALID_HANDLE_VALUE) CloseHandle(hNul);
    if (!ok) throw std::runtime_error("Не вдалося запустити процес");
    CloseHandle(pi.hThread);
    st.gameRunning = true;
    HANDLE proc = pi.hProcess;
    std::thread([proc, onExit] {
        WaitForSingleObject(proc, INFINITE);
        DWORD code = 1;
        GetExitCodeProcess(proc, &code);
        CloseHandle(proc);
        onExit(static_cast<int>(code));
    }).detach();
#else
    std::vector<std::string> a = args;
    std::vector<char*> argv;
    for (auto& s : a) argv.push_back(s.data());
    argv.push_back(nullptr);
    const std::string gameDirStr = gameDir.string();
    int logfd = open(logPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    pid_t pid = fork();
    if (pid < 0) {
        if (logfd >= 0) close(logfd);
        throw std::runtime_error("Не вдалося запустити процес");
    }
    if (pid == 0) {
        if (logfd >= 0) { dup2(logfd, 1); dup2(logfd, 2); }
        if (chdir(gameDirStr.c_str()) != 0) _exit(126);
        execv(argv[0], argv.data());
        _exit(127);
    }
    if (logfd >= 0) close(logfd);
    st.gameRunning = true;
    std::thread([pid, onExit] {
        int status = 0;
        waitpid(pid, &status, 0);
        onExit(WIFEXITED(status) ? WEXITSTATUS(status) : -1);
    }).detach();
#endif
}


inline void installAndRun(const VersionInfo& ver, const std::string& player, int ramGb,
                           Loader loader, Status& st,
                           const fs::path& instanceOverride = fs::path(),
                           const std::string& loaderVersion = {}, const Account& user = {},
                           const std::string& world = {}, const std::string& server = {}) {
    LaunchScope scope;
    checkCancel();
    fs::path root = rootDir();
    fs::path vdir = root / "versions" / ver.id;
    fs::path vjson = vdir / (ver.id + ".json");
    fs::path gameDir = instanceOverride.empty() ? instanceDir(ver.id, loader) : instanceOverride;

    st.progress = 0.f;
    st.log("Отримую опис версії " + ver.id + " ...");
    json vj;
    try {
        vj = json::parse(httpGet(ver.url));
        fs::create_directories(vdir);
        saveJson(vjson, vj);
    } catch (const std::exception&) {
        checkCancel();
        if (!fs::exists(vjson)) throw;
        std::ifstream f(vjson);
        vj = json::parse(f);
        st.log("Немає мережі: використовую збережений опис версії");
    }
    if (!vj.contains("arguments"))
        throw std::runtime_error("Ця версія не підтримується (потрібна 1.19+)");
    std::vector<std::string> quickPlay;
    appendQuickPlay(vj["arguments"]["game"],gameDir,world,quickPlay,server);
    st.progress = 0.03f;
    checkCancel();

    // client.jar
    st.log("Завантажую клієнт ...");
    auto& cl = vj["downloads"]["client"];
    fs::path jar = vdir / (ver.id + ".jar");
    if (!downloadFile(cl["url"].get<std::string>(), jar, cl["size"].get<std::uintmax_t>(), cl.value("sha1","")))
        throw std::runtime_error("Не вдалося завантажити client.jar");
    st.progress = 0.05f;

    // Бібліотеки
    std::vector<const json*> libs;
    for (auto& lib : vj["libraries"]) {
        if (!rulesAllow(lib)) continue;
        if (!lib.contains("downloads") || !lib["downloads"].contains("artifact")) continue;
        libs.push_back(&lib);
    }
    std::vector<std::string> cp;
    for (size_t k = 0; k < libs.size(); ++k) {
        checkCancel();
        auto& a = (*libs[k])["downloads"]["artifact"];
        fs::path p = root / "libraries" / a["path"].get<std::string>();
        if (!downloadFile(a["url"].get<std::string>(), p, a["size"].get<std::uintmax_t>(), a.value("sha1","")))
            throw std::runtime_error("Не вдалося завантажити " + a["path"].get<std::string>());
        cp.push_back(u8(p));
        st.progress = 0.05f + 0.25f * float(k + 1) / float(libs.size());
        st.setText("Бібліотеки: " + std::to_string(k + 1) + "/" + std::to_string(libs.size()));
    }
    cp.push_back(u8(jar));
    st.log("Бібліотек: " + std::to_string(libs.size()));

    // Java
    int major = vj.contains("javaVersion") ? vj["javaVersion"]["majorVersion"].get<int>() : 17;
    std::string javaBin = ensureJava(major, st);  // шукає, а якщо немає, завантажує сама
    if (javaBin.empty())
        throw std::runtime_error("Не знайдено Java " + std::to_string(major) +
                                 ". Встанови JDK " + std::to_string(major) + " з adoptium.net");
    st.javaMajor = major;
    st.log("Java " + std::to_string(major) + ": " + javaBin);

    std::string mainClass = vj.at("mainClass").get<std::string>();
    std::string versionName = ver.id;
    std::vector<std::string> extraJvm, extraGame;
    if (loader != Loader::Vanilla) {
        st.log(std::string("Профіль ") + loaderSlug(loader));
        auto profile = loader == Loader::Fabric ? fabricProfile(ver.id,loaderVersion)
            : forgeProfile(loader,ver.id,loaderVersion,javaBin,st);
        versionName = profile.value("id",ver.id);
        std::vector<std::string> additional;
        for (auto& lib : profile.at("libraries")) {
            checkCancel();
            if (!rulesAllow(lib)) continue;
            auto artifact = lib.value("downloads",json::object()).value("artifact",json::object());
            auto rel = artifact.value("path",mavenPath(lib.at("name").get<std::string>()));
            auto path = root / "libraries" / safeRelPath(rel);
            auto url = artifact.value("url","");
            if (url.empty() && loader == Loader::Fabric) {
                auto base = lib.value("url","https://maven.fabricmc.net/");
                url = base + ((!base.empty() && base.back()=='/')?"":"/") + rel;
            }
            if (url.empty() ? !validFile(path,0,"") : !downloadFile(url,path,artifact.value("size",0ULL),artifact.value("sha1","")))
                throw std::runtime_error("Відсутня бібліотека "+rel);
            if (std::find(cp.begin(),cp.end(),u8(path))==cp.end()) additional.push_back(u8(path));
        }
        cp.insert(cp.begin(),additional.begin(),additional.end());
        mainClass = profile.at("mainClass").get<std::string>();
        auto args=profile.value("arguments",json::object());
        collectArgs(args.value("jvm",json::array()), extraJvm);
        collectArgs(args.value("game",json::array()), extraGame);
        fs::create_directories(gameDir / "mods");
    }

    // Assets
    auto& ai = vj["assetIndex"];
    std::string assetId = ai["id"].get<std::string>();
    fs::path assets = root / "assets";
    fs::path indexPath = assets / "indexes" / (assetId + ".json");
    if (!downloadFile(ai["url"].get<std::string>(), indexPath, ai["size"].get<std::uintmax_t>(), ai.value("sha1","")))
        throw std::runtime_error("Не вдалося завантажити assetIndex");
    std::ifstream f(indexPath);
    json idx = json::parse(f);
    std::vector<Resource> files;
    for (const auto& el : idx.at("objects")) {
        auto hash = el.at("hash").get<std::string>();
        if (hash.size()!=40 || hash.find_first_not_of("0123456789abcdef")!=std::string::npos)
            throw std::runtime_error("Некоректний індекс ресурсів");
        auto pre=hash.substr(0,2);
        files.push_back({"https://resources.download.minecraft.net/"+pre+"/"+hash,
                        assets/"objects"/pre/hash, el.at("size").get<std::uintmax_t>(),hash});
    }
    st.log("Перевіряю ресурси…");
    parallelFiles(files,st,[](const Resource& r){ return downloadFile(r.url,r.dest,r.size,r.hash); });
    st.log("Ресурси готові ("+std::to_string(files.size())+")");
    checkCancel();

    // Аргументи
    fs::path natives = vdir / "natives";
    fs::create_directories(natives);
    fs::create_directories(gameDir);

    std::string cpStr;
    for (size_t k = 0; k < cp.size(); ++k) cpStr += (k ? std::string(1, kPathSep) : std::string()) + cp[k];

    std::map<std::string, std::string> vars = {
        {"auth_player_name", user.active() ? user.name : player},
        {"version_name", versionName},
        {"library_directory", u8(root/"libraries")},
        {"classpath_separator", std::string(1,kPathSep)},
        {"game_directory", u8(gameDir)},
        {"assets_root", u8(assets)},
        {"assets_index_name", assetId},
        {"auth_uuid", user.uuid},
        {"auth_access_token", user.token},
        {"clientid", user.clientId},
        {"auth_xuid", user.xuid},
        {"user_type", user.active() ? "msa" : "legacy"},
        {"version_type", vj["type"].get<std::string>()},
        {"natives_directory", u8(natives)},
        {"launcher_name", "CyberLauncher"},
        {"launcher_version", launcherVersion},
        {"classpath", cpStr},
    };

    std::vector<std::string> raw = {javaBin, "-Xmx" + std::to_string(ramGb) + "G"};
    collectArgs(vj["arguments"]["jvm"], raw);
    raw.insert(raw.end(), extraJvm.begin(), extraJvm.end());
    raw.push_back(mainClass);
    collectArgs(vj["arguments"]["game"], raw);
    raw.insert(raw.end(), extraGame.begin(), extraGame.end());

    std::vector<std::string> args;
    for (auto& s : raw) args.push_back(substitute(s, vars));

    args.insert(args.end(),quickPlay.begin(),quickPlay.end());

    // Запуск: вивід гри йде у файл game.log
    const fs::path logPath = root / "game.log";
    st.log("Запускаю Minecraft " + ver.id + " ...");
    checkCancel();
    if (loader != Loader::Vanilla) installedHashes(gameDir/"mods");
    if (!user.name.empty() && !user.active()) throw std::runtime_error("Увійди через Microsoft повторно");
    spawnGame(args, gameDir, logPath, st);
    st.progress = 1.f;
}

} // namespace core
