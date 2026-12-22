#pragma once
#include "catalog.hpp"
#include "modstate.hpp"
#include "account.hpp"
#include "modhistory.hpp"

namespace core {
inline std::string contentFolder(const std::string& type) {
    if (type=="shader") return "shaderpacks";
    if (type=="resourcepack") return "resourcepacks";
    return "mods";
}

inline fs::path packageName(const json& file, const std::string& extension) {
    auto name=file.at("filename").get<std::string>();
    auto path=safeRelPath(name);
    if (path.filename()!=path || path.extension()!=extension || name.find('/')!=std::string::npos)
        throw std::runtime_error("Некоректне ім’я файлу");
    return path;
}

inline const json& primaryFile(const json& version) {
    const auto& files=version.at("files");
    for (const auto& f : files) if (f.value("primary",false)) return f;
    return files.at(0);
}

inline void fetchPackage(const json& file, const fs::path& dest) {
    const auto url=file.at("url").get<std::string>();
    auto hash=file.at("hashes").at("sha1").get<std::string>();
    if (!allowedDownloadUrl(url) || hash.size()!=40 ||
        !downloadFile(url,dest,file.at("size").get<std::uintmax_t>(),hash))
        throw std::runtime_error("Помилка перевірки "+u8(dest.filename()));
}

inline void installExtra(const std::string& project, const std::string& mc, const fs::path& dir) {
    auto versions=json::parse(httpGet("https://api.modrinth.com/v2/project/"+urlEncode(project)+
                          "/version?game_versions="+urlEncode(json::array({mc}).dump())));
    if (versions.empty()) throw std::runtime_error("Немає версії для "+mc);
    const auto& file=primaryFile(versions.at(0));
    fetchPackage(file,dir/packageName(file,".zip"));
    rememberProject(file,project);
}

// Only files present in this instance count. Cache digests across refreshes,
// but always recheck the actual file before moving it to backups.
struct ModIndex {
    struct Stamp { fs::file_time_type modified; std::uintmax_t size; std::string hash; };
    std::map<fs::path,Stamp> files;
    std::map<std::string,fs::path> projects;
};

inline std::string cachedModId(const std::string& hash) {
    if (hash.size()!=40) return {};
    std::ifstream stream(rootDir()/"cache"/"projects"/(hash+".json"));
    if (!stream) return {};
    auto data=json::parse(stream,nullptr,false);
    if (!data.is_object() || !data.contains("id") || !data["id"].is_string()) return {};
    return data["id"].get<std::string>();
}

inline json lookupMods(const json& batch,const std::string& mc,Loader loader,bool update);

inline ModIndex indexMods(const fs::path& dir,const ModIndex& previous={},bool online=false) {
    std::map<std::string,fs::path> unknown;
    ModIndex result;
    if (!fs::exists(dir) || fs::is_symlink(dir.parent_path()) || fs::is_symlink(dir)) return result;
    for (const auto& entry:fs::directory_iterator(dir)) {
        const auto& path=entry.path();
        if (!modstate::supported(path) || !fs::is_regular_file(entry.symlink_status())) continue;
        ModIndex::Stamp stamp{entry.last_write_time(),entry.file_size(),{}};
        auto old=previous.files.find(path);
        if (old!=previous.files.end() && old->second.modified==stamp.modified && old->second.size==stamp.size)
            stamp.hash=old->second.hash;
        else stamp.hash=sha1File(path);
        if (stamp.hash.empty()) continue;
        result.files.emplace(path,stamp);
        auto id=cachedModId(stamp.hash);
        if (!id.empty()) result.projects.emplace(id,path);
        else if (online) unknown.emplace(stamp.hash,path);
    }
    // Same Modrinth hash lookup as the update checker. Never send file names.
    json batch=json::array();
    for (const auto& pair:unknown) {
        batch.push_back(pair.first);
        if (batch.size()<100 && pair.first!=unknown.rbegin()->first) continue;
        try {
            auto versions=lookupMods(batch,{},Loader::Vanilla,false);
            for (const auto& hash:batch) {
                auto key=hash.get<std::string>();
                if (!versions.contains(key)) continue;
                auto id=cachedModId(key);
                if (!id.empty()) result.projects.emplace(id,unknown.at(key));
            }
        } catch (const std::exception&) { break; } // Keep local matches offline.
        batch.clear();
    }
    return result;
}

inline std::map<std::string,fs::path> installedHashes(const fs::path& dir) {
    std::map<std::string,fs::path> hashes;
    if (!fs::exists(dir)) return hashes;
    for (auto& file : fs::directory_iterator(dir)) {
        checkCancel();
        if (file.is_symlink() || !file.is_regular_file() || file.path().extension()!=".jar") continue;
        auto hash=sha1File(file.path());
        if (hash.empty()) throw std::runtime_error("Не вдалося прочитати "+u8(file.path().filename()));
        if (!hashes.emplace(hash,file.path()).second)
            throw std::runtime_error("Дублікати модів · "+u8(hashes.at(hash).filename())+" / "+u8(file.path().filename()));
    }
    return hashes;
}

// За один запит отримуємо дані набору модів, включно з несумісними залежностями.
inline json lookupMods(const json& batch, const std::string& mc, Loader loader, bool update) {
    json params={{"algorithm","sha1"},{"hashes",batch}};
    if (update) {
        params["game_versions"]=json::array({mc});
        params["loaders"]=json::array({loaderSlug(loader)});
    }
    auto result=requestJson(std::string("https://api.modrinth.com/v2/version_files")+(update?"/update":""),params.dump());
    for (const auto& v:result) {
        if (!v.contains("files") || !v.contains("project_id") || !v["project_id"].is_string()) continue;
        for (const auto& file:v["files"]) rememberProject(file,v["project_id"].get<std::string>());
    }
    return result;
}

inline std::string conflicts(const json& versions) {
    std::set<std::string> projects, ids;
    std::string warnings;
    for (const auto& v : versions) {
        auto project=v.at("project_id").get<std::string>();
        if (!projects.insert(project).second) warnings+="• "+v.value("name",project)+" · duplicate\n";
        ids.insert(v.at("id").get<std::string>());
    }
    for (const auto& v : versions) {
        for (const auto& dep : v.at("dependencies")) {
            auto project=dep.contains("project_id") && dep["project_id"].is_string()?dep["project_id"].get<std::string>():"";
            auto version=dep.contains("version_id") && dep["version_id"].is_string()?dep["version_id"].get<std::string>():"";
            if (project.empty() && version.empty()) continue;
            bool found=version.empty()?projects.count(project):ids.count(version);
            auto type=dep.value("dependency_type","");
            if ((type=="incompatible" && found) || (type=="required" && !found))
                warnings+="• "+v.value("name","")+" · "+type+" · "+(project.empty()?version:project)+"\n";
        }
    }
    return warnings;
}

inline std::string checkCompatibility(const json& versions,const std::string& mc,Loader loader) {
    auto issues=conflicts(versions);
    for (const auto& v:versions) {
        auto supports=[&](const char* field,const std::string& value) {
            const auto& options=v.at(field);
            return std::find(options.begin(),options.end(),value)!=options.end();
        };
        if (!supports("game_versions",mc) || !supports("loaders",loaderSlug(loader)))
            issues+="• "+v.value("name","")+" · потрібна інша версія гри або завантажувач\n";
    }
    return issues;
}

inline std::string preflightMods(const fs::path& dir,const std::string& mc,Loader loader) {
    const auto hashes=installedHashes(dir);
    json versions=json::object(),batch=json::array();
    for (const auto& entry:hashes) {
        batch.push_back(entry.first);
        if (batch.size()==100 || entry.first==hashes.rbegin()->first) {
            versions.update(lookupMods(batch,mc,loader,false));
            batch.clear();
        }
    }
    auto result=checkCompatibility(versions,mc,loader);
    if (versions.size()<hashes.size())
        result+="• Modrinth не розпізнав файлів: "+std::to_string(hashes.size()-versions.size())+"\n";
    return result;
}

struct ModChange { fs::path oldFile, newFile; std::string hash; json file; };
struct ModReview { std::string issues; size_t known=0, total=0; std::vector<ModChange> changes; };

inline ModReview reviewMods(const fs::path& dir, const std::string& mc, Loader loader) {
    const auto hashes=installedHashes(dir);
    json versions=json::object(), updates=json::object(), batch=json::array();
    for (const auto& entry:hashes) {
        batch.push_back(entry.first);
        if (batch.size()==100 || entry.first==hashes.rbegin()->first) {
            versions.update(lookupMods(batch,mc,loader,false));
            updates.update(lookupMods(batch,mc,loader,true));
            batch.clear();
        }
    }
    ModReview report{conflicts(versions),versions.size(),hashes.size(),{}};
    for (const auto& pair:hashes) {
        const auto& hash=pair.first;
        if (!versions.contains(hash) || !updates.contains(hash)) continue;
        const auto& latest=updates.at(hash);
        auto& current=versions.at(hash);
        if (latest.at("project_id")!=current.at("project_id") || latest.at("id")==current.at("id") ||
            latest.value("version_type","")!="release" || latest.value("date_published","")<=current.value("date_published","")) continue;
        auto file=primaryFile(latest);
        if (file.at("hashes").at("sha1")==hash) continue;
        report.changes.push_back({pair.second,dir/packageName(file,".jar"),hash,file});
    }
    auto proposed=versions;
    for (const auto& c:report.changes) proposed[c.hash]=updates.at(c.hash);
    auto future=conflicts(proposed);
    if (!future.empty() && future!=report.issues) report.issues+="After update\n"+future;
    return report;
}

inline void applyModChanges(const std::vector<ModChange>& changes, const fs::path& backup) {
    fs::create_directories(backup/"old");
    fs::create_directories(backup/"new");
    std::set<fs::path> targets;
    for (const auto& c:changes) {
        if (!targets.insert(c.newFile).second || (c.newFile!=c.oldFile && fs::exists(c.newFile))
            || !validFile(c.oldFile,0,c.hash)) throw std::runtime_error("Список модів змінився. Перевір його знову.");
        fetchPackage(c.file,backup/"new"/c.newFile.filename());
    }
    size_t removed=0, placed=0;
    try {
        for (const auto& c:changes) {
            fs::rename(c.oldFile,backup/"old"/c.oldFile.filename());
            ++removed;
        }
        for (const auto& c:changes) {
            fs::rename(backup/"new"/c.newFile.filename(),c.newFile);
            ++placed;
        }
    } catch (...) {
        std::error_code ec;
        for (size_t i=0;i<placed;++i) fs::rename(changes[i].newFile,backup/"new"/changes[i].newFile.filename(),ec);
        for (size_t i=0;i<removed;++i) fs::rename(backup/"old"/changes[i].oldFile.filename(),changes[i].oldFile,ec);
        throw;
    }
    for (const auto& c:changes) logMod(c.newFile,"update",backup,c.oldFile,c.hash,c.file.at("hashes").at("sha1").get<std::string>());
}
} // namespace core
