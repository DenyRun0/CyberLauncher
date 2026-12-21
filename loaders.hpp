#pragma once
#include "catalog.hpp"

namespace core {
inline json cachedFabric(const fs::path& cache, const std::function<json()>& request) {
    auto valid = [](const json& p) {
        return p.contains("mainClass") && p["mainClass"].is_string() &&
               p.contains("libraries") && p["libraries"].is_array();
    };
    try {
        auto j = request();
        if (!valid(j)) throw std::runtime_error("Некоректний профіль Fabric");
        saveJson(cache,j);
        return j;
    } catch (...) {
        checkCancel();
        std::ifstream in(cache);
        if (!in) throw;
        auto j = json::parse(in);
        if (!valid(j)) throw;
        return j;
    }
}

inline json fabricProfile(const std::string& mc, const std::string& version) {
    auto cache = rootDir()/"versions"/safeName(mc,true)/("fabric-"+safeName(version.empty()?"stable":version,true)+".json");
    return cachedFabric(cache,[&] {
        std::string base = "https://meta.fabricmc.net/v2/versions/loader/" + urlEncode(mc);
        auto lv = version;
        if (lv.empty()) {
            auto loaders = json::parse(httpGet(base));
            if (!loaders.is_array() || loaders.empty()) throw std::runtime_error("Fabric не підтримує " + mc);
            for (const auto& e: loaders) {
                if (e.at("loader").value("stable",false)) {
                    lv = e.at("loader").at("version").get<std::string>();
                    break;
                }
            }
            if (lv.empty()) lv = loaders.at(0).at("loader").at("version").get<std::string>();
        }
        return json::parse(httpGet(base+"/"+urlEncode(lv)+"/profile/json"));
    });
}

inline std::string neoVersion(const std::string& xml, const std::string& mc) {
    std::string family = mc.rfind("1.",0)==0 ? mc.substr(2) : mc;
    if (family.find('.')==std::string::npos) family += ".0";
    std::string best, beta;
    for (size_t i=0; (i=xml.find("<version>",i))!=std::string::npos;) {
        i+=9;
        auto end=xml.find('<',i);
        if (end==std::string::npos) break;
        auto version=xml.substr(i,end-i);
        if (version.rfind(family+".",0)!=0 || version!=safeName(version,true)) continue;
        if (version.find('-')==std::string::npos) best=version;
        else beta=version;
    }
    return best.empty()?beta:best;
}

inline json forgeProfile(Loader loader, const std::string& mc, const std::string& pinned,
                         const std::string& java, Status& st) {
    const bool neo = loader == Loader::NeoForge;
    const auto root = rootDir();
    const auto dir = root/"versions";
    auto findInstalled = [&](const std::string& wanted) -> json {
        for (const auto& e : fs::directory_iterator(dir)) {
            if (!e.is_directory() || e.is_symlink()) continue;
            auto id = u8(e.path().filename());
            if (neo ? id.rfind("neoforge-",0)!=0 : id.rfind(mc+"-forge-",0)!=0) continue;
            if (!wanted.empty() && id != (neo?"neoforge-":mc+"-forge-")+wanted) continue;
            std::ifstream file(e.path()/(id+".json"));
            if (!file) continue;
            auto p = json::parse(file,nullptr,false);
            if (p.is_object() && p.value("inheritsFrom","")==mc && p.contains("mainClass") && p.contains("libraries"))
                return p;
        }
        return nullptr;
    };
    auto installed = findInstalled(pinned);
    if (!installed.is_null()) return installed;
    const std::string base = neo ? "https://maven.neoforged.net/releases/net/neoforged/neoforge/"
                                 : "https://maven.minecraftforge.net/net/minecraftforge/forge/";
    auto version = pinned;
    if (version.empty()) {
        if (neo) version = neoVersion(httpGet(base+"maven-metadata.xml"),mc);
        else {
            auto promos=json::parse(httpGet("https://files.minecraftforge.net/net/minecraftforge/forge/promotions_slim.json")).at("promos");
            version = promos.value(mc+"-recommended",promos.value(mc+"-latest",""));
        }
    }
    if (version.empty() || safeName(version,true)!=version || version.find("..")!=std::string::npos)
        throw std::runtime_error("Немає сумісного завантажувача для " + mc);
    auto build = neo ? version : mc+"-"+version;
    auto name = std::string(loaderSlug(loader))+"-"+build+"-installer.jar";
    auto url = base+build+"/"+name;
    auto jar = root/"cache"/"installers"/name;
    st.log("Встановлюю "+name);
    auto checksum = httpGet(url+".sha1").substr(0,40);
    if (checksum.size()!=40 || !downloadFile(url,jar,0,checksum))
        throw std::runtime_error("Не вдалося перевірити інсталятор");
    if (!fs::exists(root/"launcher_profiles.json"))
        saveJson(root/"launcher_profiles.json",{{"profiles",json::object()}});
    checkCancel();
    int result = runCommand({java,"-Djava.awt.headless=true","-jar",u8(jar),
                             neo?"--install-client":"--installClient",u8(root)});
    checkCancel();
    auto profile = findInstalled(version);
    if (result!=0 || profile.is_null()) throw std::runtime_error("Помилка встановлення "+name);
    return profile;
}
} // namespace core
