#pragma once
#include "downloads.hpp"
namespace core {
inline json modHistory(const fs::path& mods) {
    auto file=mods.parent_path()/".cyber-mod-history.json";
    if (!fs::exists(file)) return json::array();
    if (fs::is_symlink(file) || fs::file_size(file)>4*1024*1024) throw std::runtime_error("Invalid mod history");
    std::ifstream input(file);
    auto history=json::parse(input);
    if (!history.is_array()) throw std::runtime_error("Invalid mod history");
    return history;
}

inline void logMod(const fs::path& file,const std::string& action,const fs::path& backup={},
                   const fs::path& old={},const std::string& oldHash={},const std::string& hash={}) {
    try {
        auto dir=file.parent_path();
        auto history=modHistory(dir);
        history.push_back({{"time",std::chrono::system_clock::to_time_t(std::chrono::system_clock::now())},
            {"action",action},{"name",u8(file.filename())},{"backup",u8(backup.filename())},
            {"previous",u8(old.filename())},{"oldHash",oldHash},{"hash",hash}});
        while (history.size()>500) history.erase(history.begin());
        saveJson(dir.parent_path()/".cyber-mod-history.json",history);
    } catch (...) { /* The installed files remain valid if the log cannot be saved. */ }
}

// Only restore a verified pair from the specific update transaction. Preserve
// the newer version separately even if restoring the previous one fails.
inline void restoreMod(const fs::path& dir,const json& entry,const fs::path& archive) {
    auto jar=[](const std::string& name) {
        auto path=safeRelPath(name);
        if (path!=path.filename() || path.extension()!=".jar") throw std::runtime_error("Invalid JAR name");
        return path;
    };
    auto current=dir/jar(entry.at("name").get<std::string>());
    auto previous=dir/jar(entry.at("previous").get<std::string>());
    const auto id=entry.at("backup").get<std::string>();
    const auto oldHash=entry.at("oldHash").get<std::string>(),hash=entry.at("hash").get<std::string>();
    const auto source=rootDir()/"backups"/id/"old";
    auto saved=source/previous.filename();
    if (entry.value("action","")!="update" || id.rfind("mods-",0)!=0 || safeName(id,false)!=id ||
        fs::is_symlink(dir.parent_path()) || fs::is_symlink(dir) || fs::is_symlink(source) ||
        fs::is_symlink(source.parent_path()) || fs::is_symlink(rootDir()/"backups") ||
        oldHash.size()!=40 || hash.size()!=40 || !validFile(current,0,hash) || !validFile(saved,0,oldHash) ||
        (current!=previous && fs::exists(fs::symlink_status(previous))) ||
        fs::exists(fs::path(previous).concat(".disabled")))
        throw std::runtime_error("Файли змінилися або резервна копія недоступна.");
    PendingFile replacement(previous);
    fs::copy_file(saved,replacement.path);
    if (!validFile(replacement.path,0,oldHash)) throw std::runtime_error("Backup verification failed");
    auto recovery=archive/current.filename();
    fs::copy_file(current,recovery);
    if (!validFile(recovery,0,hash) || !validFile(current,0,hash))
        throw std::runtime_error("Файл змінився. Відновлення зупинено.");
    if (current==previous) fs::rename(replacement.path,previous);
    else {
        fs::create_hard_link(replacement.path,previous);
        try {
            if (!validFile(current,0,hash)) throw std::runtime_error("Mod changed");
            fs::remove(current);
        } catch (...) {
            std::error_code ec;
            if (fs::equivalent(previous,replacement.path,ec)) fs::remove(previous,ec);
            throw;
        }
    }
    logMod(previous,"restore",archive);
}
} // namespace core
