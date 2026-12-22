#include "../core.hpp"
#include "../updates.hpp"
#include <iostream>

using namespace core;

void expect(bool ok, const std::string& what) {
    if (!ok) throw std::runtime_error(what);
    std::cout << what << '\n';
}

template<class F> bool rejected(F f) {
    try { f(); } catch (const std::exception&) { return true; }
    return false;
}

int main() try {
    std::cout << std::unitbuf << "launcher tests start\n";
    auto dir=fs::temp_directory_path()/("cyber-suite-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(dir)) return 2;
    struct Temp { fs::path p; ~Temp(){std::error_code e;fs::remove_all(p,e);} } tmp{dir};
    testRoot=dir;
    auto choices=json::parse(R"([{"project_id":"p","id":"new","loaders":["forge"],"game_versions":["1.21.1"]},
        {"project_id":"p","id":"old","loaders":["fabric"],"game_versions":["1.21.1"],"dependencies":[]}])");
    expect(selectVersion(choices,"old","p","1.21.1",Loader::Fabric).at("id")=="old","exact compatible mod version");
    expect(rejected([&]{selectVersion(choices,"new","p","1.21.1",Loader::Fabric);}) &&
            rejected([&]{selectVersion(choices,"old","p","1.20",Loader::Fabric);}) &&
            rejected([&]{selectVersion(choices,"old","another","1.21.1",Loader::Fabric);}),"reject mismatched version, project and loader");
    expect(!checkCompatibility(json::array({choices[1]}),"1.20",Loader::Fabric).empty(),"prelaunch compatibility");
    {
        auto dependency=[](std::string id,std::string pin="",std::string kind="required"){
            return json{{"project_id",id},{"version_id",pin},{"dependency_type",kind}};
        };
        auto makeVersion=[](std::string id,json deps){
            return json{{"project_id",id},{"id",id+"1"},{"dependencies",deps},
                        {"loaders",{"fabric"}},{"game_versions",{"1.21.1"}},
                        {"files",json::array({{{"filename",id+".jar"}}})}};
        };
        auto a=makeVersion("a",{dependency("b"),dependency("","b1"),dependency("c","","optional")});
        auto b=makeVersion("b",json::array({dependency("a")}));
        auto resolve=[&](std::string project,std::string pin,std::string,Loader){
            if (project=="a") return a;
            if (project=="b" || pin=="b1") return b;
            throw std::runtime_error("unexpected dependency");
        };
        auto planFor=[&](json installed,std::string root=""){
            return planDependencies(installed,root,"","1.21.1",Loader::Fabric,resolve);
        };
        InstallPlan plan;
        plan.additions=planFor(json::array(),"a");
        expect(plan.additions.size()==2 && planFor(json::array({a})).size()==1 && planFor({a,b}).empty(),
               "transitive resolution, cycle, optional, version-only, CyberFix");
        auto multi=planDependencies(json::array(),"a","","1.21.1",Loader::Fabric,resolve,{"b","a"});
        expect(multi.size()==2,"shared dependency installed once across batch");
        auto wrong=b;wrong["id"]="b2";
        expect(rejected([&]{planFor({a,wrong});}),"preserve conflicting installed pin");
        auto incompatible=b;incompatible["dependencies"]=json::array({dependency("a","","incompatible")});
        expect(rejected([&]{planFor({a,incompatible});}),"incompatible projects");
        auto folder=dir/"transaction";
        Status installStatus;
        auto write=[](const json& file,const fs::path& path){std::ofstream(path)<<file.dump();};
        expect(rejected([&]{applyPlan(plan,folder,installStatus,[&](const json& file,const fs::path& path){
            if (file.at("filename")=="a.jar") throw std::runtime_error("interrupted");
            write(file,path);
        });}) && fs::is_empty(folder),"no partial install on download failure");
        auto collision=plan;
        collision.additions[0]["files"][0]["filename"]="b.jar";
        expect(rejected([&]{applyPlan(collision,folder,installStatus,write);}) && fs::is_empty(folder),
               "rollback on name collision");
        applyPlan(plan,folder,installStatus,write);
        const auto hashes=installedHashes(folder);
        expect(hashes.size()==2 && rejected([&]{applyPlan(plan,folder,installStatus,write);})
               && installedHashes(folder)==hashes,"do not overwrite installed mods");
    }
    {
        auto dirMods=dir/"restore"/"mods";
        fs::create_directories(dirMods);
        auto saved=uniqueBackup(rootDir(),"mods");
        fs::create_directory(saved/"old");
        auto old=saved/"old"/"old.jar",now=dirMods/"new.jar";
        std::ofstream(old)<<"old";std::ofstream(now)<<"new";
        logMod(now,"update",saved,old,sha1File(old),sha1File(now));
        auto record=modHistory(dirMods).at(0);
        auto target=uniqueBackup(rootDir(),"restore");
        auto invalid=record;invalid["previous"]="../old.jar";
        expect(rejected([&]{restoreMod(dirMods,invalid,target);}),"reject invalid restore path");
        std::ofstream(now)<<"changed";
        expect(rejected([&]{restoreMod(dirMods,record,target);}),"reject changed mod");
        std::ofstream(now)<<"new";
        restoreMod(dirMods,record,target);
        expect(!fs::exists(now) && sha1File(dirMods/"old.jar")==sha1File(old) &&
               sha1File(target/"new.jar")==record.at("hash") && modHistory(dirMods).size()==2,
               "version rollback preserves both versions and history");
    }
    TransferMeter meter;
    {
        MeterScope track(meter);
        transferControl(nullptr,500,100,0,0);
        expect(meter.received==100 && meter.expected==500,"transfer progress");
        meter.cancelled=true;
        expect(rejected([]{checkCancel();}),"queue cancellation");
    }
    checkCancel();
    expect(activeMeter==nullptr,"transfer meter reset");
    const auto sample=parseSearchPage(json::parse(R"({"total_hits":42,"hits":[
      {"project_id":"abc","title":"Map","icon_url":null,"author":"Studio","follows":93,
       "display_categories":["adventure","fabric"],"categories":["unused"],"downloads":708},
      {"project_id":"xyz","title":"Cloud","categories":["shader"]}]})"));
    expect(sample.total==42 && sample.hits.size()==2 && sample.hits[0].iconUrl.empty() &&
           sample.hits[0].author=="Studio" && sample.hits[0].follows==93 &&
           sample.hits[0].tags.size()==2 && sample.hits[1].tags.at(0)=="shader","catalog cards and null avatar");
    SearchParams params;
    params.projectType="modpack";params.versions={"1.21.1"};params.environment="client";
    params.categories={"adventure","lightweight"};params.limit=10;params.offset=20;
    auto url=buildSearchUrl(params);
    expect(url.find("limit=10&offset=20")!=std::string::npos &&
           url.find(urlEncode("project_type:modpack"))!=std::string::npos &&
           url.find(urlEncode("client_side:optional"))!=std::string::npos &&
           url.find(urlEncode("versions:1.21.1"))!=std::string::npos &&
           url.find(urlEncode("categories:lightweight"))!=std::string::npos,"catalog filters and paging");
    const auto icons=rootDir()/"cache"/"icons";
    fs::create_directories(icons);
    std::ofstream(icons/"abc.webp")<<"fixture";
    int foundIcons=0;
    fetchIcons(sample.hits,[&](auto id,auto path){if (id=="abc" && path==u8(icons/"abc.webp")) ++foundIcons;});
    expect(foundIcons==1 && cachedIcon("../abc").empty(),"use cached avatars offline");
    rememberProject({{"hashes",{{"sha1",std::string(40,'f')}}}},"abc");
    expect(fs::exists(rootDir()/"cache"/"projects"/(std::string(40,'f')+".json")),"remember installed project");
    const auto mods=dir/"test-instance"/"mods";
    fs::create_directories(mods);
    std::ofstream(mods/"demo.jar")<<"fixture-jar";
    rememberProject({{"hashes",{{"sha1",sha1File(mods/"demo.jar")}}}},"demo");
    auto index=indexMods(mods);
    expect(index.projects.at("demo")==mods/"demo.jar","catalog matches installed project");
    expect(indexMods(dir/"other"/"mods",index).projects.empty(),"catalog isolates instances");
    modstate::toggle(mods,"demo.jar");
    index=indexMods(mods,index);
    expect(index.projects.at("demo")==mods/"demo.jar.disabled","disabled mod stays installed");
    fs::remove(mods/"demo.jar.disabled");
    expect(indexMods(mods,index).projects.empty(),"removal restores install action");
    std::ofstream(mods/"demo.jar")<<"unrelated";
    expect(indexMods(mods,index).projects.empty(),"unknown file with same name is not a match");
    const auto original=createProfile("Sky","1.21.1",Loader::Fabric,3,{},"0.16.9");
    Profile profile;
    expect(loadProfile(original,profile) && profile.ramGb==3,"per-instance memory");
    const auto base=profile.dir;
    fs::create_directories(base/"saves"/"My world");
    std::ofstream(base/"saves"/"My world"/"level.dat")<<"world";
    std::ofstream(base/"mods"/"original.jar")<<"mod";
    fs::create_directories(base/"config"/"nested");
    std::ofstream(base/"config"/"nested"/"options")<<"config";
    auto second=createProfile("Second","1.21.1",Loader::Fabric,5,base,profile.loaderVersion);
    editProfile(second,"New",4);
    expect(loadProfile(second,profile) && profile.ramGb==4 && profile.name=="New" &&
           profile.loaderVersion=="0.16.9" && fs::exists(profile.dir/"config"/"nested"/"options") &&
           fs::exists(profile.dir/"mods"/"original.jar") && !fs::exists(profile.dir/"saves"),"independent copy");
    expect(rejected([&]{editProfile("../test","bad",2);}) && rejected([&]{editProfile(original,"bad",99);}),"invalid edits");
    expect(rejected([&]{createProfile("Missing","1.21.1",Loader::Fabric,4,dir/"absent");}) &&
           listProfiles().size()==2,"failed copy leaves no profile");
    const auto flags=json::parse(R"([{"value":["--quickPlaySingleplayer","world"]}])");
    std::vector<std::string> args;
    appendQuickPlay(flags,base,"My world",args);
    expect(args==std::vector<std::string>{"--quickPlaySingleplayer","My world"},"single argument for a world with spaces");
    const auto online=json::parse(R"([{"value":["--quickPlayMultiplayer","server"]}])");
    args.clear();
    appendQuickPlay(online,base,"",args,"example.org:25565");
    expect(args==std::vector<std::string>{"--quickPlayMultiplayer","example.org:25565"} &&
           rejected([&]{appendQuickPlay(online,base,"",args,"example.org --test");}) &&
           rejected([&]{appendQuickPlay(online,base,"My world",args,"example.org");}),"server quick play and invalid targets");
    expect(rejected([&]{appendQuickPlay(flags,base,"../World",args);}) &&
           rejected([&]{appendQuickPlay(json::array(),base,"My world",args);}) &&
           rejected([&]{appendQuickPlay(flags,profile.dir,"My world",args);}),"reject missing, out-of-scope or unsupported world");
#ifndef _WIN32
    fs::create_directory_symlink(base/"saves",base/"config"/"link");
    expect(rejected([&]{createProfile("Link","1.21.1",Loader::Fabric,2,base);}),"reject linked config");
#endif
    testRoot.clear();
    auto data=dir/"instances"/"pack-test";
    fs::create_directories(data/"saves"/"World");
    std::ofstream(data/"saves"/"World"/"level.dat")<<"test";
    saveJson(dir/"profiles"/"test.json",{{"slug","test"}});
    auto backup=backupWorlds(dir,data);
    expect(fs::exists(backup/"saves"/"World"/"level.dat") && fs::exists(data/"saves"),"world copy");
    expect(rejected([&]{archiveProfile(dir,"../test");}),"reject bad profile");
    auto archived=archiveProfile(dir,"test");
    expect(fs::exists(archived/"pack-test"/"saves"/"World"/"level.dat") && fs::exists(archived/"test.json") && !fs::exists(data),"reversible archive");
    expect(rejected([&]{archiveProfile(dir,"test");}),"missing profile");
    for (auto path:{"../a","/x","C:foo","a\\b","C:/data","//server/share","mods/../bad","mods/a. ","mods/.. "})
        expect(rejected([&]{safeRelPath(path);}),std::string("reject unsafe path ")+path);
    expect(safeRelPath("mods/sample.jar")==fs::path("mods")/"sample.jar","valid relative path");
    auto file=dir/"fabric.json";
    auto ok=cachedFabric(file,[]{return json{{"mainClass","KnotClient"},{"libraries",json::array()}};});
    auto offline=cachedFabric(file,[]()->json{throw std::runtime_error("offline");});
    expect(offline==ok,"cached Fabric");
    expect(rejected([&]{cachedFabric(dir/"empty",[]{return json{};});}),"reject invalid profile");
    expect(neoVersion("<version>21.1.15</version><version>21.1.17-beta</version><version>21.11.2</version>","1.21.1")=="21.1.15","NeoForge series");
    for (auto loader:{Loader::Vanilla,Loader::Fabric,Loader::Forge,Loader::NeoForge})
        expect(parseLoader(loaderSlug(loader))==loader,"loader roundtrip");
    std::ofstream(dir/"sample")<<"abc";
    expect(validFile(dir/"sample",3,"a9993e364706816aba3e25717850c26c9cd0d89d") && !validFile(dir/"sample",3,"bad"),"same-size damage");
    Status st;
    std::atomic<int> calls{0};
    std::vector<Resource> files;
    for (int i=0;i<20;++i) files.push_back({"",dir/std::to_string(i),10,""});
    files.push_back(files[0]);
    parallelFiles(files,st,[&](auto&){++calls;return true;});
    expect(calls==20,"parallel queue deduplication");
    expect(rejected([&]{parallelFiles(files,st,[](auto&){return false;});}),"worker failure propagation");
    {
        LaunchScope scope;
        cancelLaunch=true;
        expect(rejected([&]{parallelFiles(files,st,[](auto&){return true;});}),"launch cancellation");
        cancelLaunch=false;
    }
    expect(classify("java.lang.OutOfMemoryError")==Problem::Memory && classify("Incompatible mods found")==Problem::Conflict,"diagnosis");
    expect(missingProject("depends on (fabric-api), which is missing!")=="P7dR8mSH","known dependency");
    auto v=json::parse(R"({"a":{"id":"1","project_id":"p","name":"mod","dependencies":[{"dependency_type":"required","project_id":"m"}]}})");
    expect(!conflicts(v).empty(),"missing dependency");
    v["b"]={{"id","2"},{"project_id","m"},{"dependencies",json::array()}};
    expect(conflicts(v).empty(),"present dependency");
    v["a"]["dependencies"][0]["dependency_type"]="incompatible";
    expect(!conflicts(v).empty(),"known conflict");
    std::ofstream(dir/"one.jar")<<"a";
    std::ofstream(dir/"two.jar")<<"a";
    expect(rejected([&]{installedHashes(dir);}),"duplicate detection");
    int step=0;
    auto mock=[&](std::string,std::string,std::string)->json {
        switch (++step) {
            case 1:return {{"Token","xbox"}};
            case 2:return json::parse(R"({"Token":"xsts","DisplayClaims":{"xui":[{"uhs":"fake"}]}})");
            case 3:return {{"access_token","fake"},{"expires_in",3600}};
            case 4:return json::parse(R"({"items":[{"name":"game_minecraft"}]})");
            default:return {{"name","Test"},{"id",std::string(32,'1')}};
        }
    };
    auto a=minecraftSession("test","mock",mock);
    expect(a.active() && a.name=="Test" && step==5,"Microsoft mocked account");
    step=0;
    expect(rejected([&]{minecraftSession("test","mock",[&](auto u,auto b,auto t){
        if (step==3) return json{{"items",json::array()}};
        return mock(u,b,t);
    });}),"missing license");
    auto source=dir/"stage", target=dir/"installed", old=dir/"backup";
    fs::create_directories(source);
    fs::create_directories(target/"game");
    std::ofstream(source/"app")<<"new";
    std::ofstream(target/"app")<<"previous";
    std::ofstream(target/"game"/"saves")<<"world";
    installBundle(source,target,old,{"app"});
    expect(logTail(target/"app")=="new" && logTail(old/"app")=="previous","update with backup");
    expect(logTail(target/"game"/"saves")=="world","update preserves worlds");
    expect(!windowsBundleFile("game/evil.dll") && !windowsBundleFile("../file.dll")
           && windowsBundleFile("platforms/qwindows.dll"),"Windows archive allowlist");
    std::ofstream(source/"app")<<"next";
    fs::create_directories(source/"plugins");
    std::ofstream(source/"plugins"/"qt.dll")<<"library";
    std::ofstream(target/"plugins")<<"blocked";
    expect(rejected([&]{ installBundle(source,target,dir/"rollback",{"app","plugins/qt.dll"}); }),
           "failed second install step");
    expect(logTail(target/"app")=="new" && logTail(source/"app")=="next","update rollback");

} catch (const fs::filesystem_error& e) {
    std::cerr << "filesystem failure " << e.code().value() << ": " << e.what() << '\n';
    return 2;
} catch (const std::exception& e) {
    std::cerr << "launcher test failure: " << e.what() << '\n';
    return 1;
}
