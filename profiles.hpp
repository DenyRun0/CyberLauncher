#pragma once
#include "catalog.hpp"

namespace core {
// ---------- Збірки (.mrpack) і профілі ----------

struct Profile {
    int ramGb=0; // 0 uses the launcher default
    Loader loader = Loader::Fabric;
    std::string slug, name, mcVersion, loaderVersion, versionNumber;
    fs::path dir;  // папка гри цієї збірки
};

inline fs::path profilesDir() { return rootDir() / "profiles"; }

inline bool loadProfile(const std::string& slug, Profile& out) {
    try {
        std::ifstream f(profilesDir() / (safeName(slug, false) + ".json"));
        if (!f) return false;
        json j = json::parse(f);
        out.ramGb=std::clamp(j.value("ramGb",0),0,16);
        out.slug = safeName(slug, false);
        out.loader = parseLoader(j.value("loader","fabric"));
        out.name = j.value("name", out.slug);
        out.mcVersion = j.value("mcVersion", std::string());
        out.loaderVersion = j.value("loaderVersion", std::string());
        out.versionNumber = j.value("versionNumber", std::string());
        out.dir = rootDir() / "instances" / ("pack-" + out.slug);
        return !out.mcVersion.empty();
    } catch (...) {
        return false;
    }
}

inline std::vector<Profile> listProfiles() {
    std::vector<Profile> out;
    std::error_code ec;
    if (!fs::exists(profilesDir(), ec)) return out;
    for (const auto& e : fs::directory_iterator(profilesDir(), ec)) {
        if (!e.is_regular_file() || e.path().extension() != ".json") continue;
        Profile p;
        if (loadProfile(e.path().stem().string(), p)) out.push_back(p);
    }
    std::sort(out.begin(), out.end(), [](const Profile& a, const Profile& b) { return a.name < b.name; });
    return out;
}

// Збереження й архіви ніколи не лежать усередині теки, яку прибираємо.
inline fs::path uniqueBackup(const fs::path& root, const std::string& label) {
    auto base = root / "backups";
    fs::create_directories(base);
    auto stamp = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    for (unsigned i=0; i<1000; ++i) {
        auto path = base / (safeName(label,false) + "-" + std::to_string(stamp) + "-" + std::to_string(i));
        if (fs::create_directory(path)) return path;
    }
    throw std::runtime_error("Не вдалося створити архів");
}

inline fs::path backupWorlds(const fs::path& root, const fs::path& dir) {
    const auto saves = dir / "saves";
    if (!fs::is_directory(saves) || fs::is_empty(saves)) throw std::runtime_error("Немає світів для копіювання");
    if (fs::is_symlink(dir) || fs::is_symlink(saves)) throw std::runtime_error("Посилання у папці світів");
    const auto dest = uniqueBackup(root, u8(dir.filename()));
    try {
        fs::create_directory(dest / "saves");
        for (auto& item : fs::recursive_directory_iterator(saves)) {
            checkCancel();
            auto path = dest / "saves" / item.path().lexically_relative(saves);
            if (item.is_symlink()) throw std::runtime_error("Посилання у папці світів");
            if (item.is_directory()) fs::create_directory(path);
            else if (item.is_regular_file()) fs::copy_file(item.path(),path);
        }
        return dest;
    } catch (...) {
        std::error_code ec;
        fs::remove_all(dest,ec);
        throw;
    }
}

inline fs::path archiveProfile(const fs::path& root, const std::string& slug) {
    if (safeName(slug,false)!=slug) throw std::runtime_error("Некоректна збірка");
    const auto data = root / "instances" / ("pack-"+slug);
    const auto info = root / "profiles" / (slug+".json");
    if (!fs::is_regular_file(info) || fs::is_symlink(info) || fs::is_symlink(data))
        throw std::runtime_error("Немає профілю для архівування");
    const auto dest = uniqueBackup(root,slug);
    bool moved = false;
    try {
        if (fs::exists(data)) { fs::rename(data,dest/data.filename()); moved = true; }
        fs::rename(info,dest/info.filename());
    } catch (...) {
        if (moved) fs::rename(dest/data.filename(),data);
        throw;
    }
    return dest;
}

// Updates retain the loader pin and Modrinth project metadata.
inline void editProfile(const std::string& slug, const std::string& name, int ram) {
    if (slug!=safeName(slug,false) || name.empty() || ram<0 || ram>16)
        throw std::runtime_error("Некоректний профіль");
    auto path=profilesDir()/(slug+".json");
    if (!fs::is_regular_file(fs::symlink_status(path))) throw std::runtime_error("Немає профілю");
    json data;
    { std::ifstream in(path); in >> data; }
    data["name"]=name;
    data["ramGb"]=ram;
    saveJson(path,data);
}

// Only configuration and add-ons are duplicated. Saves, accounts and logs stay in place.
inline void copySetup(const fs::path& from, const fs::path& to) {
    if (!fs::is_directory(fs::symlink_status(from))) throw std::runtime_error("Немає папки збірки");
    for (auto name: {"mods","resourcepacks","shaderpacks","config","options.txt"}) {
        const auto src=from/name;
        if (!fs::exists(fs::symlink_status(src))) continue;
        auto copy=[&](const fs::path& path) {
            checkCancel();
            const auto dest=to/path.lexically_relative(from);
            const auto status=fs::symlink_status(path);
            if (fs::is_directory(status)) fs::create_directories(dest);
            else if (fs::is_regular_file(status)) fs::copy_file(path,dest);
            else throw std::runtime_error("Збірка містить посилання або спеціальний файл");
        };
        copy(src);
        if (fs::is_directory(src))
            for (const auto& e:fs::recursive_directory_iterator(src)) copy(e.path());
    }
}

inline std::string createProfile(const std::string& title, const std::string& mc, Loader loader,
                                 int ram=0, const fs::path& source={}, const std::string& pin={}) {
    if (title.empty() || mc.empty() || ram<0 || ram>16) throw std::runtime_error("Перевір назву, версію та пам’ять");
    auto slug = "local-"+std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    auto dir = rootDir()/"instances"/("pack-"+slug);
    fs::create_directories(dir.parent_path());
    auto file=profilesDir()/(slug+".json");
    if (fs::exists(file) || !fs::create_directory(dir)) throw std::runtime_error("Збірка вже існує");
    try {
        if (!source.empty()) copySetup(source,dir);
        fs::create_directories(dir / "mods");
        saveJson(file,{{"name",title},{"slug",slug},{"mcVersion",mc},{"ramGb",ram},
                 {"loader",loaderSlug(loader)},{"loaderVersion",pin},{"custom",true}});
    } catch (...) {
        std::error_code ec;
        fs::remove_all(dir,ec);
        throw;
    }
    return slug;
}

inline fs::path worldPath(const fs::path& instance, const std::string& name) {
    auto folder=safeRelPath(name);
    if (folder!=folder.filename()) throw std::runtime_error("Некоректна назва світу");
    auto world=instance/"saves"/folder;
    if (fs::is_symlink(instance) || fs::is_symlink(instance/"saves") || fs::is_symlink(world) ||
        !fs::is_regular_file(fs::symlink_status(world/"level.dat")))
        throw std::runtime_error("Світ недоступний");
    return world;
}

inline void appendQuickPlay(const json& gameArgs, const fs::path& instance,
                            const std::string& name, std::vector<std::string>& args) {
    if (name.empty()) return;
    worldPath(instance,name);
    for (const auto& entry:gameArgs) {
        if (!entry.is_object() || !entry.contains("value")) continue;
        const auto& flags=entry["value"];
        if (flags.is_array() && std::find(flags.begin(),flags.end(),"--quickPlaySingleplayer")!=flags.end()) {
            args.insert(args.end(),{"--quickPlaySingleplayer",name});
            return;
        }
    }
    throw std::runtime_error("Версія без Quick Play. Запусти гру з головної сторінки.");
}

// Розпаковує .mrpack у tmp і повертає modrinth.index.json
inline json extractMrpack(const fs::path& mrpack, const fs::path& tmp) {
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp);
    int code;
    if (kIsWindows) {
        // tar.exe (bsdtar) входить до Windows 10 1803+ і вміє розпаковувати zip
        const char* sr = std::getenv("SystemRoot");
        std::string tar = std::string(sr ? sr : "C:\\Windows") + "\\System32\\tar.exe";
        code = runCommand({tar, "-xf", u8(mrpack), "-C", u8(tmp)});
    } else {
        code = runCommand({"/usr/bin/unzip", "-o", "-q", u8(mrpack), "-d", u8(tmp)});
    }
    if (code != 0 && code != 1) throw std::runtime_error("Не вдалося розпакувати збірку (код " + std::to_string(code) + ")");
    // Символічні посилання у збірці небезпечні
    for (const auto& e : fs::recursive_directory_iterator(tmp, ec))
        if (e.is_symlink()) throw std::runtime_error("Збірка містить символічні посилання, її відхилено");
    std::ifstream f(tmp / "modrinth.index.json");
    if (!f) throw std::runtime_error("У збірці немає modrinth.index.json");
    return json::parse(f);
}

// Копіює файли з overrides та client-overrides у папку гри
inline void applyOverrides(const fs::path& tmp, const fs::path& instance) {
    for (const char* dir : {"overrides", "client-overrides"}) {
        fs::path src = tmp / dir;
        std::error_code ec;
        if (fs::exists(src, ec))
            fs::copy(src, instance, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    }
}

// Завантажує збірку з Modrinth, ставить її файли й створює профіль. Повертає slug профілю.
inline std::string installModpack(const std::string& projectId, Status& st, Loader loader = Loader::Fabric) {
    fs::path root = rootDir();
    st.progress = 0.f;
    st.log("Отримую інформацію про збірку ...");
    json proj = json::parse(httpGet("https://api.modrinth.com/v2/project/" + urlEncode(projectId)));
    std::string slug = safeName(proj.value("slug", projectId), false);
    if (fs::exists(profilesDir()/(slug+".json")) || fs::exists(root/"instances"/("pack-"+slug)))
        throw std::runtime_error("Ця збірка вже є. Спочатку перенеси попередню в архів.");
    std::string title = proj.value("title", slug);

    std::set<std::string> supported;
    for (const auto& v : fetchVersions()) supported.insert(v.id);

    json versions = json::parse(httpGet("https://api.modrinth.com/v2/project/" + urlEncode(projectId) +
                                        "/version?loaders=" + urlEncode(json::array({loaderSlug(loader)}).dump())));
    json* chosen = nullptr;
    json* packFile = nullptr;
    for (auto& v : versions) {
        bool ok = false;
        for (auto& g : v["game_versions"])
            if (supported.count(g.get<std::string>())) ok = true;
        if (!ok) continue;
        for (auto& f : v["files"]) {
            std::string fn = f.value("filename", std::string());
            if (fn.size() > 7 && fn.compare(fn.size() - 7, 7, ".mrpack") == 0) { packFile = &f; break; }
        }
        if (packFile) { chosen = &v; break; }
    }
    if (!chosen) throw std::runtime_error("Немає сумісної версії збірки");
    const std::string versionNumber = chosen->value("version_number", std::string());

    std::string packUrl = (*packFile)["url"].get<std::string>();
    if (!allowedDownloadUrl(packUrl)) throw std::runtime_error("Недозволене джерело файлу збірки");
    fs::path packPath = root / "cache" / "packs" / safeName((*packFile)["filename"].get<std::string>(), true);
    st.log("Завантажую " + title + " " + versionNumber + " ...");
    if (!downloadFile(packUrl, packPath, (*packFile)["size"].get<std::uintmax_t>(),packFile->at("hashes").at("sha1").get<std::string>()))
        throw std::runtime_error("Не вдалося завантажити файл збірки");
    st.progress = 0.04f;

    fs::path tmp = root / "cache" / ("unpack-" + slug);
    std::error_code ec;
    try {
        json idx = extractMrpack(packPath, tmp);
        json deps = idx.value("dependencies", json::object());
        std::string mc = deps.value("minecraft", std::string());
        std::string key = loader == Loader::Fabric ? "fabric-loader" : loaderSlug(loader);
        if (!deps.contains(key)) throw std::runtime_error("Інший завантажувач збірки");
        if (!supported.count(mc))
            throw std::runtime_error("Збірка для Minecraft " + mc + ", який лаунчер не підтримує (потрібна 1.19+)");
        std::string loaderVersion = deps[key].get<std::string>();

        fs::path instance = tmp / "staged-game";
        if (fs::exists(instance)) throw std::runtime_error("Некоректна структура архіву");
        fs::create_directories(instance);

        json& files = idx["files"];
        size_t total = files.size(), i = 0;
        for (auto& f : files) {
            checkCancel();
            ++i;
            if (f.contains("env") && f["env"].value("client", std::string("required")) == "unsupported") continue;
            fs::path dest = instance / safeRelPath(f["path"].get<std::string>());
            std::uintmax_t size = f.value("fileSize", static_cast<std::uintmax_t>(0));
            bool done = false;
            for (auto& u : f["downloads"]) {
                std::string url = u.get<std::string>();
                if (!allowedDownloadUrl(url)) continue;
                if (downloadFile(url, dest, size, f.at("hashes").at("sha1").get<std::string>())) { done = true; break; }
            }
            if (!done) throw std::runtime_error("Не вдалося завантажити " + f["path"].get<std::string>());
            st.progress = 0.05f + 0.9f * float(i) / float(total);
            if (i % 5 == 0 || i == total)
                st.setText("Файли збірки: " + std::to_string(i) + "/" + std::to_string(total));
        }
        applyOverrides(tmp, instance);

        json prof = {{"slug", slug}, {"name", title}, {"mcVersion", mc}, {"loader", loaderSlug(loader)},
                     {"loaderVersion", loaderVersion}, {"versionNumber", versionNumber},
                     {"projectId", projectId}};
        fs::create_directories(profilesDir());
        const auto finalDir = root / "instances" / ("pack-" + slug);
        fs::create_directories(finalDir.parent_path());
        fs::rename(instance, finalDir);
        try { saveJson(profilesDir() / (slug + ".json"), prof); }
        catch (...) { fs::rename(finalDir,instance); throw; }
    } catch (...) {
        fs::remove_all(tmp, ec);
        throw;
    }
    fs::remove_all(tmp, ec);
    st.progress = 1.f;
    return slug;
}

} // namespace core
