#pragma once
#include "downloads.hpp"

namespace core {
// ---------- Завантажувачі модів, збірки і Modrinth ----------

enum class Loader { Vanilla = 0, Fabric = 1, Forge = 2, NeoForge = 3 };

inline const char* loaderSlug(Loader l) {
    switch (l) {
        case Loader::Fabric: return "fabric";
        case Loader::Forge: return "forge";
        case Loader::NeoForge: return "neoforge";
        default: return "vanilla";
    }
}
inline Loader parseLoader(const std::string& slug) {
    for (auto l: {Loader::Vanilla,Loader::Fabric,Loader::Forge,Loader::NeoForge})
        if (slug == loaderSlug(l)) return l;
    throw std::runtime_error("Невідомий завантажувач");
}

// Окрема папка гри для кожної версії з Fabric (щоб моди не змішувались)
inline fs::path instanceDir(const std::string& versionId, Loader l) {
    if (l != Loader::Vanilla) return rootDir() / "instances" / (safeName(versionId,true) + "-" + loaderSlug(l));
    return rootDir() / "instance";
}
// ---------- Каталог Modrinth ----------

struct ModHit {
    std::string projectId, title, description, iconUrl;
    long long downloads = 0;
};

struct SearchParams {
    std::string query;
    std::string projectType = "mod";  // "mod" або "modpack"
    std::string loader = "fabric";
    std::string category;             // наприклад "optimization"
    std::string index = "downloads";  // downloads, relevance, newest, updated
    std::vector<std::string> versions;  // версії гри (достатньо збігу з однією)
    int offset = 0;
    int limit = 20;
};

inline std::string buildSearchUrl(const SearchParams& p) {
    json facets = json::array();
    facets.push_back(json::array({"project_type:" + p.projectType}));
    if (!p.versions.empty()) {
        json g = json::array();
        for (const auto& v : p.versions) g.push_back("versions:" + v);
        facets.push_back(g);
    }
    if (!p.loader.empty()) facets.push_back(json::array({"categories:" + p.loader}));
    if (!p.category.empty()) facets.push_back(json::array({"categories:" + p.category}));
    std::string url = "https://api.modrinth.com/v2/search?limit=" + std::to_string(p.limit) +
                      "&offset=" + std::to_string(p.offset) + "&facets=" + urlEncode(facets.dump());
    if (!p.query.empty()) url += "&query=" + urlEncode(p.query);
    url += "&index=" + urlEncode(p.index.empty() ? std::string("relevance") : p.index);
    return url;
}

inline std::vector<ModHit> searchProjects(const SearchParams& p) {
    json j = json::parse(httpGet(buildSearchUrl(p)));
    std::vector<ModHit> out;
    for (auto& h : j["hits"]) {
        ModHit m;
        m.projectId = h["project_id"].get<std::string>();
        m.title = h.value("title", std::string());
        m.description = h.value("description", std::string());
        if (h.contains("icon_url") && h["icon_url"].is_string()) m.iconUrl = h["icon_url"].get<std::string>();
        m.downloads = h.value("downloads", 0LL);
        out.push_back(m);
    }
    return out;
}

// Завантажує іконки проєктів у кеш; кожну готову повідомляє через onIcon
inline void fetchIcons(const std::vector<ModHit>& hits,
                       const std::function<void(const std::string&, const std::string&)>& onIcon) {
    for (const auto& h : hits) {
        if (g_cancel) return;
        if (h.iconUrl.empty() || !allowedDownloadUrl(h.iconUrl)) continue;
        std::string ext = "png";
        std::string clean = h.iconUrl.substr(0, h.iconUrl.find('?'));
        size_t dot = clean.rfind('.'), slash = clean.rfind('/');
        if (dot != std::string::npos && slash != std::string::npos && dot > slash) {
            std::string e = clean.substr(dot + 1);
            for (char& ch : e) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (e == "png" || e == "jpg" || e == "jpeg" || e == "webp" || e == "gif") ext = e;
        }
        fs::path p = rootDir() / "cache" / "icons" / (safeName(h.projectId, false) + "." + ext);
        try {
            if (downloadFile(h.iconUrl, p)) onIcon(h.projectId, u8(p));
        } catch (...) {
        }
    }
}

// Встановлює мод та всі його обов'язкові залежності (наприклад, Fabric API)
inline void installMod(const std::string& projectId, const std::string& mc, Loader loader,
                       const fs::path& modsDir, Status& st, std::set<std::string>& visited,
                       int depth = 0) {
    if (depth > 6 || !visited.insert(projectId).second) return;
    checkCancel();
    std::string url = "https://api.modrinth.com/v2/project/" + urlEncode(projectId) +
                      "/version?loaders=" + urlEncode(std::string("[\"") + loaderSlug(loader) + "\"]") +
                      "&game_versions=" + urlEncode("[\"" + mc + "\"]");
    json versions = json::parse(httpGet(url));
    if (!versions.is_array() || versions.empty())
        throw std::runtime_error("Немає сумісної версії мода для " + mc);
    json& v = versions[0];
    if (!v.contains("files") || v["files"].empty()) throw std::runtime_error("У моді немає файлів");
    json* file = &v["files"][0];
    for (auto& f : v["files"])
        if (f.value("primary", false)) { file = &f; break; }

    std::string filename = (*file)["filename"].get<std::string>();
    if (filename.find('/') != std::string::npos || filename.find('\\') != std::string::npos ||
        filename.find("..") != std::string::npos)
        throw std::runtime_error("Небезпечна назва файлу: " + filename);
    std::string fileUrl = (*file)["url"].get<std::string>();
    if (!allowedDownloadUrl(fileUrl)) throw std::runtime_error("Недозволене джерело файлу: " + fileUrl);

    st.log("Встановлюю " + filename + " ...");
    fs::path dest = modsDir / filename;
    if (dest.extension() != ".jar" || filename.find(':') != std::string::npos ||
        !downloadFile(fileUrl, dest, file->at("size").get<std::uintmax_t>(), file->at("hashes").at("sha1").get<std::string>()))
        throw std::runtime_error("Не вдалося перевірити " + filename);

    if (v.contains("dependencies")) {
        for (auto& d : v["dependencies"]) {
            if (d.value("dependency_type", std::string()) != "required") continue;
            if (!d.contains("project_id") || d["project_id"].is_null()) continue;
            installMod(d["project_id"].get<std::string>(), mc, loader, modsDir, st, visited, depth + 1);
        }
    }
}

} // namespace core
