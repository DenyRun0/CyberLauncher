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
    std::string author, updated, clientSide, serverSide;
    long long follows = 0;
    std::vector<std::string> tags;
};

struct SearchParams {
    std::string query;
    std::string projectType = "mod";  // "mod" або "modpack"
    std::string loader = "fabric";
    std::string category;             // наприклад "optimization"
    std::string index = "downloads";  // downloads, relevance, newest, updated
    std::vector<std::string> versions;  // версії гри (достатньо збігу з однією)
    std::vector<std::string> categories;
    std::string environment;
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
    for (const auto& category:p.categories)
        facets.push_back(json::array({"categories:"+category}));
    if (p.environment=="client" || p.environment=="server")
        facets.push_back(json::array({p.environment+"_side:required",p.environment+"_side:optional"}));
    std::string url = "https://api.modrinth.com/v2/search?limit=" + std::to_string(p.limit) +
                      "&offset=" + std::to_string(p.offset) + "&facets=" + urlEncode(facets.dump());
    if (!p.query.empty()) url += "&query=" + urlEncode(p.query);
    url += "&index=" + urlEncode(p.index.empty() ? std::string("relevance") : p.index);
    return url;
}

struct SearchPage {
    std::vector<ModHit> hits;
    int total=0;
};

inline SearchPage parseSearchPage(const json& response) {
    SearchPage page;
    const auto& hits=response.at("hits");
    if (!hits.is_array()) throw std::runtime_error("Invalid Modrinth response");
    for (const auto& h:hits) {
        if (!h.is_object()) continue;
        auto field=[&](const char* key) -> std::string {
            auto it=h.find(key);
            return it!=h.end() && it->is_string()?it->get<std::string>():std::string{};
        };
        ModHit m;
        m.projectId=field("project_id");
        m.title=field("title");
        if (m.projectId.empty() || m.title.empty()) continue;
        m.description=field("description");
        m.iconUrl=field("icon_url");
        m.author=field("author");
        m.updated=field("date_modified");
        m.clientSide=field("client_side");
        m.serverSide=field("server_side");
        m.downloads=h.value("downloads",0LL);
        m.follows=h.value("follows",0LL);
        auto tags=h.find("display_categories");
        if (tags==h.end() || !tags->is_array() || tags->empty()) tags=h.find("categories");
        if (tags!=h.end() && tags->is_array())
            for (const auto& c:*tags) if (c.is_string()) m.tags.push_back(c.get<std::string>());
        page.hits.push_back(std::move(m));
    }
    page.total=std::max(int(page.hits.size()),response.value("total_hits",int(page.hits.size())));
    return page;
}

inline SearchPage searchPage(const SearchParams& p) {
    return parseSearchPage(json::parse(httpGet(buildSearchUrl(p))));
}

inline std::vector<ModHit> searchProjects(const SearchParams& p) {
    return searchPage(p).hits;
}

inline fs::path cachedIcon(const std::string& id) {
    if (id.empty() || id!=safeName(id,false)) return {};
    const auto folder=rootDir()/"cache"/"icons";
    for (const auto* ext:{".png",".webp",".jpg",".jpeg",".gif"}) {
        auto file=folder/(id+ext);
        std::error_code ec;
        if (fs::is_regular_file(fs::symlink_status(file,ec)) && fs::file_size(file,ec)>0 && !ec) return file;
    }
    return {};
}

// Persist the exact project ID with the verified content hash. Renaming a JAR
// or disabling it does not change its identity. No local filenames are uploaded.
inline void rememberProject(const json& file,const std::string& id) {
    try {
        auto hash=file.at("hashes").at("sha1").get<std::string>();
        if (hash.size()!=40 || hash.find_first_not_of("0123456789abcdef")!=std::string::npos ||
            id!=safeName(id,false)) return;
        saveJson(rootDir()/"cache"/"projects"/(hash+".json"),{{"id",id}});
    } catch (...) { /* A metadata cache failure must not invalidate an install. */ }
}

inline void fetchIcons(const std::vector<ModHit>& hits,
                       const std::function<void(const std::string&, const std::string&)>& onIcon) {
    std::vector<const ModHit*> missing;
    std::set<std::string> seen;
    for (const auto& h:hits) {
        if (!seen.insert(h.projectId).second || h.projectId!=safeName(h.projectId,false)) continue;
        auto file=cachedIcon(h.projectId);
        if (!file.empty()) onIcon(h.projectId,u8(file));
        else if (h.iconUrl.rfind("https://cdn.modrinth.com/",0)==0) missing.push_back(&h);
    }
    std::atomic<size_t> next{0};
    auto run=[&] {
        while (!g_cancel) {
            auto index=next.fetch_add(1);
            if (index>=missing.size()) break;
            const auto& h=*missing[index];
            try {
                std::string ext=fs::path(h.iconUrl.substr(0,h.iconUrl.find('?'))).extension().string();
                if (ext!=".jpg" && ext!=".jpeg" && ext!=".webp" && ext!=".gif") ext=".png";
                auto dest=rootDir()/"cache"/"icons"/(h.projectId+ext);
                if (downloadFile(h.iconUrl,dest)) onIcon(h.projectId,u8(dest));
            } catch (...) { /* Keep the local avatar if a CDN request fails. */ }
        }
    };
    std::vector<std::thread> workers;
    try {
        for (size_t i=1;i<std::min<size_t>(4,missing.size());++i) workers.emplace_back(run);
    } catch (...) { /* Remaining work runs on the caller. */ }
    run();
    for (auto& thread:workers) thread.join();
}

// Встановлює мод та всі його обов'язкові залежності (наприклад, Fabric API)
inline const json& selectVersion(const json& versions,const std::string& pin,
                                 const std::string& project,const std::string& mc,Loader loader) {
    for (const auto& v:versions) {
        if (v.value("project_id","")!=project || (!pin.empty() && v.value("id","")!=pin)) continue;
        const auto& games=v.at("game_versions");
        const auto& loaders=v.at("loaders");
        if (std::find(games.begin(),games.end(),mc)==games.end() ||
            std::find(loaders.begin(),loaders.end(),loaderSlug(loader))==loaders.end()) continue;
        return v;
    }
    throw std::runtime_error("Немає сумісної версії мода для "+mc);
}

inline void installMod(const std::string& projectId, const std::string& mc, Loader loader,
                       const fs::path& modsDir, Status& st, std::set<std::string>& visited,
                       int depth = 0, const std::string& pin = {}) {
    if (depth > 6 || !visited.insert(projectId).second) return;
    checkCancel();
    std::string url = "https://api.modrinth.com/v2/project/" + urlEncode(projectId) +
                      "/version?loaders=" + urlEncode(std::string("[\"") + loaderSlug(loader) + "\"]") +
                      "&game_versions=" + urlEncode("[\"" + mc + "\"]");
    json versions = json::parse(httpGet(url));
    const auto& v=selectVersion(versions,pin,projectId,mc,loader);
    if (!v.contains("files") || v["files"].empty()) throw std::runtime_error("У моді немає файлів");
    const json* file = &v["files"][0];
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

    rememberProject(*file,projectId);

    if (v.contains("dependencies")) {
        for (auto& d : v["dependencies"]) {
            if (d.value("dependency_type", std::string()) != "required") continue;
            if (!d.contains("project_id") || d["project_id"].is_null()) continue;
            auto pinned=d.contains("version_id") && d["version_id"].is_string()?d["version_id"].get<std::string>():"";
            installMod(d["project_id"].get<std::string>(), mc, loader, modsDir, st, visited, depth+1,pinned);
        }
    }
}

} // namespace core
