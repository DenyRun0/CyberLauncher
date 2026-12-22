#pragma once
#include "addons.hpp"

namespace core {
struct InstallPlan {
    std::map<std::string,fs::path> before;
    std::vector<json> additions;
    size_t known=0;
};

inline std::string dependencyId(const json& d,const char* key) {
    auto it=d.find(key);
    return it!=d.end() && it->is_string()?it->get<std::string>():"";
}

inline json resolveVersion(const std::string& project,const std::string& pin,
                           const std::string& mc,Loader loader) {
    const std::string base="https://api.modrinth.com/v2/";
    if (!pin.empty()) return json::parse(httpGet(base+"version/"+urlEncode(pin)));
    auto versions=json::parse(httpGet(base+"project/"+urlEncode(project)+
        "/version?loaders="+urlEncode(json::array({loaderSlug(loader)}).dump())+
        "&game_versions="+urlEncode(json::array({mc}).dump())));
    return selectVersion(versions,{},project,mc,loader);
}

// Resolve before writing. A repeated edge may impose a different exact version.
// An empty root scans all installed projects for CyberFix.
template<class Resolve>
inline std::vector<json> planDependencies(const json& installed,const std::string& root,
        const std::string& pin,const std::string& mc,Loader loader,Resolve resolve,
        const std::vector<std::string>& extra={}) {
    std::map<std::string,json> chosen;
    std::map<std::string,std::string> byVersion;
    std::set<std::string> expanded;
    using Request=std::pair<std::string,std::string>;
    std::vector<Request> exact,flex;
    std::vector<json> additions;
    auto need=[&](std::string id,std::string version) {
        if (id.empty() && version.empty()) throw std::runtime_error("Невідома обов’язкова залежність");
        (version.empty()?flex:exact).emplace_back(id,version);
    };
    for (const auto& v:installed) {
        auto id=v.at("project_id").get<std::string>();
        auto ver=v.at("id").get<std::string>();
        if (!chosen.emplace(id,v).second) throw std::runtime_error("Дві версії мода · "+v.value("name",id));
        byVersion[ver]=id;
        if (root.empty()) need(id,ver);
    }
    if (!root.empty()) need(root,pin);
    for (const auto& id:extra) need(id,{});
    while (!exact.empty() || !flex.empty()) {
        checkCancel();
        auto& requests=exact.empty()?flex:exact;
        auto [project,version]=requests.back();
        requests.pop_back();
        if (project.empty() && byVersion.count(version)) project=byVersion.at(version);
        if (!chosen.count(project)) {
            if (additions.size()>=128) throw std::runtime_error("Понад 128 нових залежностей. Перевір збірку.");
            auto v=resolve(project,version,mc,loader);
            if (project.empty()) project=v.at("project_id").template get<std::string>();
            if (project.empty() || v.at("project_id")!=project || (!version.empty() && v.at("id")!=version))
                throw std::runtime_error("Невідповідна залежність · "+project);
            if (!chosen.count(project)) {
                chosen.emplace(project,v);
                byVersion[v.at("id").template get<std::string>()]=project;
                additions.push_back(v);
            }
        }
        const auto& selected=chosen.at(project);
        if (!version.empty() && selected.at("id")!=version)
            throw std::runtime_error("Конфлікт версій · "+project+" · "+selected.value("id","")+" / "+version);
        if (!expanded.insert(project).second) continue;
        selectVersion(json::array({selected}),version,project,mc,loader);
        for (const auto& d:selected.at("dependencies"))
            if (d.value("dependency_type","")=="required")
                need(dependencyId(d,"project_id"),dependencyId(d,"version_id"));
    }
    for (const auto& entry:chosen) {
        for (const auto& d:entry.second.at("dependencies")) {
            if (d.value("dependency_type","")!="incompatible") continue;
            auto version=dependencyId(d,"version_id"),project=dependencyId(d,"project_id");
            if (version.empty()?chosen.count(project):byVersion.count(version))
                throw std::runtime_error("Несумісні моди · "+entry.second.value("name",entry.first)+" / "+
                                         (project.empty()?byVersion.at(version):project));
        }
    }
    return additions;
}

inline void checkModDirectory(const fs::path& dir) {
    if (fs::is_symlink(dir) || fs::is_symlink(dir.parent_path()))
        throw std::runtime_error("Посилання у шляху збірки");
}

inline InstallPlan inspectMods(const fs::path& dir,const std::string& mc,Loader loader,
                               const std::string& root={},const std::string& pin={},
                               const std::vector<std::string>& extra={}) {
    checkModDirectory(dir);
    InstallPlan plan;
    plan.before=installedHashes(dir);
    json known=json::object(),batch=json::array();
    for (const auto& entry:plan.before) {
        batch.push_back(entry.first);
        if (batch.size()==100 || entry.first==plan.before.rbegin()->first) {
            known.update(lookupMods(batch,mc,loader,false));
            batch.clear();
        }
    }
    plan.known=known.size();
    plan.additions=planDependencies(known,root,pin,mc,loader,resolveVersion,extra);
    return plan;
}

// Temporary files have no .jar suffix. Linking publishes without replacing an
// existing file. Rollback only unlinks names still pointing at our staged data.
inline void applyPlan(const InstallPlan& plan,const fs::path& dir,Status& status,
                      std::function<void(const json&,const fs::path&)> fetch=fetchPackage) {
    checkModDirectory(dir);
    std::vector<std::unique_ptr<PendingFile>> staged;
    std::vector<fs::path> targets;
    for (auto it=plan.additions.rbegin();it!=plan.additions.rend();++it) {
        checkCancel();
        const auto& file=primaryFile(*it);
        auto name=packageName(file,".jar"),dest=dir/name;
        if (fs::exists(fs::symlink_status(dest)) || fs::exists(fs::symlink_status(dir/(u8(name)+".disabled"))))
            throw std::runtime_error("Файл уже існує · "+u8(name));

        targets.push_back(dest);
        staged.push_back(std::make_unique<PendingFile>(dest));
    }
    std::atomic<size_t> next{0};
    std::mutex lock;
    size_t completed=0;
    std::exception_ptr failure;
    TransferMeter local;
    auto* meter=activeMeter?activeMeter:&local;
    auto run=[&]{
        MeterScope scope(*meter);
        try {
            for (;;) {
                auto i=next.fetch_add(1);
                if (i>=targets.size()) return;
                checkCancel();
                const auto& file=primaryFile(plan.additions[targets.size()-1-i]);
                status.log("↓ "+u8(targets[i].filename()));
                fetch(file,staged[i]->path);
                std::lock_guard<std::mutex> guard(lock);
                status.progress=float(++completed)/targets.size();
            }
        } catch (...) {
            std::lock_guard<std::mutex> guard(lock);
            if (!failure) failure=std::current_exception();
            next=targets.size();
        }
    };
    std::vector<std::thread> workers;
    try {
        for (size_t i=1;i<std::min<size_t>(targets.size(),3);++i) workers.emplace_back(run);
    } catch (...) { /* Caller processes remaining downloads. */ }
    run();
    for (auto& thread:workers) thread.join();
    if (failure) std::rethrow_exception(failure);
    checkCancel();
    checkModDirectory(dir);
    if (installedHashes(dir)!=plan.before) throw std::runtime_error("Список модів змінився. Повтори перевірку.");
    size_t placed=0;
    try {
        for (;placed<targets.size();++placed)
            fs::create_hard_link(staged[placed]->path,targets[placed]);
    } catch (...) {
        std::error_code ec;
        for (size_t i=0;i<placed;++i)
            if (!fs::is_symlink(targets[i],ec) && fs::equivalent(staged[i]->path,targets[i],ec))
                fs::remove(targets[i],ec);
        throw;
    }
    for (const auto& dest:targets) logMod(dest,"install");
    for (const auto& v:plan.additions) rememberProject(primaryFile(v),v.at("project_id").get<std::string>());
}

inline void installMod(const std::string& project,const std::string& mc,Loader loader,
                       const fs::path& dir,Status& status,const std::string& pin={}) {
    status.setText("Modrinth · "+project);
    auto plan=inspectMods(dir,mc,loader,project,pin);
    applyPlan(plan,dir,status);
}
} // namespace core
