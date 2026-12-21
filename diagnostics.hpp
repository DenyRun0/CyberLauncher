#pragma once
#include "platform.hpp"

namespace core {
enum class Problem { None, Memory, Java, Dependency, Conflict, Duplicate, Damaged, Graphics, Unknown };
inline Problem classify(std::string s) {
    std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){ return char(std::tolower(c)); });
    auto has = [&](const char* pattern){ return s.find(pattern) != std::string::npos; };
    if (has("outofmemoryerror") || has("could not reserve enough space")) return Problem::Memory;
    if (has("unsupportedclassversionerror") || has("requires java ") || has("unsupported class file major version")) return Problem::Java;
    if (has("duplicate mod") || has("duplicatemodsfound")) return Problem::Duplicate;
    if (has("which is missing") || has("missing mandatory dependencies") || has("missing or unsupported mandatory dependencies"))
        return Problem::Dependency;
    if (has("incompatible mods") || has("modresolutionexception") || has("mixinapplyerror") || has("is incompatible with")) return Problem::Conflict;
    if (has("zipexception") || has("invalid or corrupt jarfile") || has("zip end header not found")) return Problem::Damaged;
    if (has("glfw error") || has("failed to create window") || has("pixel format not accelerated")) return Problem::Graphics;
    return Problem::Unknown;
}

inline std::string advice(Problem p, bool en=false) {
    switch (p) {
    case Problem::Memory: return en ? "Check RAM in Settings and close other apps." : "Перевір виділену пам’ять у налаштуваннях і закрий зайві програми.";
    case Problem::Java: return en ? "Check the required Java version." : "Перевір, яка версія Java потрібна грі та модам.";
    case Problem::Duplicate: return en ? "Disable duplicate versions of the same mod." : "Вимкни дублікати мода у вкладці «Моди».";
    case Problem::Dependency: return en ? "A mod dependency is missing. See the log for its name." : "Бракує залежності мода. Знайди її назву в журналі й встанови у вкладці «Моди».";
    case Problem::Conflict: return en ? "Possible mod conflict. Disable the last mod you installed." : "Можливий конфлікт модів. Спробуй вимкнути останній встановлений мод.";
    case Problem::Damaged: return en ? "Check the archive in the log and reinstall it." : "Можливо, пошкоджено архів. Знайди його назву в журналі й перевстанови.";
    case Problem::Graphics: return en ? "Check graphics drivers and disable shaders." : "Перевір драйвер відеокарти й спробуй вимкнути шейдери.";
    default: return en ? "Open game.log for details." : "Відкрий game.log, щоб переглянути подробиці.";
    }
}

inline std::string logTail(const fs::path& file) {
    std::ifstream f(file,std::ios::binary|std::ios::ate);
    if (!f) return {};
    auto n = std::clamp<std::streamoff>(f.tellg(),0,256*1024);
    f.seekg(-n,std::ios::end);
    std::string s(size_t(n),' ');
    f.read(s.data(),n);
    return s;
}

inline std::string missingProject(const std::string& log) {
    // Тільки відомі ID, без виконання команд чи відкриття посилань із логу.
    std::istringstream input(log);
    std::string line;
    while (std::getline(input,line)) {
        if (line.find("which is missing") == std::string::npos) continue;
        if (line.find("(fabric-api)") != std::string::npos) return "P7dR8mSH";
        if (line.find("(cloth-config)") != std::string::npos) return "9s6osm5g";
    }
    return {};
}
} // namespace core
