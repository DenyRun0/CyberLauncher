#pragma once
#include "platform.hpp"

namespace core {
// Застосовується лише до архівів зі звіреним digest релізу. Джерело, призначення
// та архів попередньої версії мають лежати на одному томі.
inline bool windowsBundleFile(const fs::path& name) {
    if (name.is_absolute() || name.has_root_name() || name.empty()) return false;
    for (const auto& part:name) if (part==".." || part==".") return false;
    if (name=="CyberLauncher.exe") return true;
    if (name.extension()!=".dll" && name.extension()!=".qm") return false;
    if (!name.has_parent_path()) return true;
    static const std::set<fs::path> dirs={"platforms","imageformats","styles","generic","iconengines",
        "networkinformation","tls","translations","platforminputcontexts","platformthemes"};
    return dirs.count(*name.begin())>0;
}

inline void installBundle(const fs::path& staged,const fs::path& installed,const fs::path& backup,
                          const std::vector<fs::path>& paths) {
    struct Entry { fs::path src,dst,prev; bool saved=false, replaced=false; };
    std::vector<Entry> plan;
    std::set<fs::path> unique;
    for (auto& path:paths) {
        if (path.empty() || path.has_root_path() || !unique.insert(path).second)
            throw std::runtime_error("Invalid package entry");
        fs::path base=installed;
        for (const auto& part:path) {
            base/=part;
            if (part==".." || part=="." || fs::is_symlink(base)) throw std::runtime_error("Invalid install path");
        }
        auto src=staged/path, dst=installed/path, prev=backup/path;
        if (!fs::exists(src) || fs::is_symlink(src) || fs::exists(prev) ||
            (fs::exists(dst) && fs::is_directory(dst)!=fs::is_directory(src)))
            throw std::runtime_error("Invalid package layout");
        plan.push_back({src,dst,prev});
    }
    if (plan.empty() || !fs::create_directory(backup)) throw std::runtime_error("Backup unavailable");
    try {
        for (auto& e:plan) {
            fs::create_directories(e.dst.parent_path());
            if (fs::exists(e.dst)) {
                fs::create_directories(e.prev.parent_path());
                fs::rename(e.dst,e.prev);
                e.saved=true;
            }
            fs::rename(e.src,e.dst);
            e.replaced=true;
        }
    } catch (...) {
        std::error_code ec;
        bool incomplete=false;
        for (auto it=plan.rbegin();it!=plan.rend();++it) {
            if (it->replaced) {
                fs::rename(it->dst,it->src,ec);
                if (ec) { incomplete=true; continue; }
            }
            if (it->saved) {
                fs::rename(it->prev,it->dst,ec);
                if (ec) incomplete=true;
            }
        }
        if (incomplete) throw std::runtime_error("Restore backup · "+u8(backup));
        throw;
    }
}
} // namespace core
