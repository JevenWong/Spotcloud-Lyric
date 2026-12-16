#include "config/config.h"
#include "utils/string_utils.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#include <filesystem>
#include <fstream>

namespace spotcloud::config {

void to_json(nlohmann::json& j, const WindowGeometry& g) {
    j = nlohmann::json{
        {"x", g.x},
        {"y", g.y},
        {"collapsedWidth", g.collapsedWidth},
        {"collapsedHeight", g.collapsedHeight},
        {"expandedWidth", g.expandedWidth},
        {"expandedHeight", g.expandedHeight}
    };
}

void from_json(const nlohmann::json& j, WindowGeometry& g) {
    WindowGeometry def;
    g.x = j.value("x", def.x);
    g.y = j.value("y", def.y);
    g.collapsedWidth = j.value("collapsedWidth", def.collapsedWidth);
    g.collapsedHeight = j.value("collapsedHeight", def.collapsedHeight);
    g.expandedWidth = j.value("expandedWidth", def.expandedWidth);
    g.expandedHeight = j.value("expandedHeight", def.expandedHeight);
}

void to_json(nlohmann::json& j, const AppSettings& s) {
    j = nlohmann::json{
        {"geometry", s.geometry},
        {"isPinned", s.isPinned},
        {"clickThrough", s.clickThrough},
        {"musicOnlyFilter", s.musicOnlyFilter},
        {"customCacheDir", utils::Utf16ToUtf8(s.customCacheDir)},
        {"carouselIntervalMs", s.carouselIntervalMs},
        {"transparencyLevel", s.transparencyLevel},
        {"colorScheme", s.colorScheme}
    };
}

void from_json(const nlohmann::json& j, AppSettings& s) {
    AppSettings def;

    if (j.contains("geometry")) {
        try {
            j.at("geometry").get_to(s.geometry);
        } catch (...) {
            s.geometry = def.geometry;
        }
    } else {
        s.geometry = def.geometry;
    }

    if (j.contains("isPinned")) {
        s.isPinned = j.value("isPinned", def.isPinned);
    } else if (j.contains("isLocked")) {
        // Alias support for architecture specification
        s.isPinned = j.value("isLocked", def.isPinned);
    } else {
        s.isPinned = def.isPinned;
    }

    s.clickThrough = j.value("clickThrough", def.clickThrough);

    if (j.contains("musicOnlyFilter")) {
        s.musicOnlyFilter = j.value("musicOnlyFilter", def.musicOnlyFilter);
    } else if (j.contains("isMusicOnly")) {
        // Alias support for architecture specification
        s.musicOnlyFilter = j.value("isMusicOnly", def.musicOnlyFilter);
    } else {
        s.musicOnlyFilter = def.musicOnlyFilter;
    }

    if (j.contains("customCacheDir")) {
        std::string cacheDirUtf8 = j.value("customCacheDir", "");
        s.customCacheDir = utils::Utf8ToUtf16(cacheDirUtf8);
    } else {
        s.customCacheDir = def.customCacheDir;
    }

    s.carouselIntervalMs = j.value("carouselIntervalMs", def.carouselIntervalMs);
    s.transparencyLevel = j.value("transparencyLevel", def.transparencyLevel);
    s.colorScheme = j.value("colorScheme", def.colorScheme);
}

std::wstring GetDefaultConfigPath() {
    PWSTR appDataPath = nullptr;
    if (SUCCEEDED(::SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appDataPath))) {
        std::filesystem::path fullPath = std::filesystem::path(appDataPath) / L"spotcloud-lyric" / L"config.json";
        ::CoTaskMemFree(appDataPath);
        return fullPath.wstring();
    }

    // Fallback: %APPDATA% environment variable
    wchar_t buf[MAX_PATH];
    DWORD len = ::GetEnvironmentVariableW(L"APPDATA", buf, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        std::filesystem::path fullPath = std::filesystem::path(buf) / L"spotcloud-lyric" / L"config.json";
        return fullPath.wstring();
    }

    return L"config.json";
}

AppSettings LoadConfig(const std::wstring& path) {
    std::wstring targetPath = path.empty() ? GetDefaultConfigPath() : path;
    std::error_code ec;
    if (!std::filesystem::exists(targetPath, ec)) {
        return AppSettings{};
    }

    try {
        std::ifstream file(targetPath, std::ios::in | std::ios::binary);
        if (!file.is_open()) {
            return AppSettings{};
        }

        nlohmann::json j = nlohmann::json::parse(file, nullptr, false);
        if (j.is_discarded() || !j.is_object()) {
            // Malformed or non-object JSON; fallback gracefully to defaults
            return AppSettings{};
        }

        AppSettings settings;
        from_json(j, settings);
        return settings;
    } catch (...) {
        // Resilient recovery against IO errors or parsing issues
        return AppSettings{};
    }
}

bool SaveConfig(const AppSettings& settings, const std::wstring& path) {
    std::wstring targetPath = path.empty() ? GetDefaultConfigPath() : path;
    try {
        std::filesystem::path fsPath(targetPath);
        if (fsPath.has_parent_path()) {
            std::filesystem::create_directories(fsPath.parent_path());
        }

        nlohmann::json j;
        to_json(j, settings);

        std::ofstream file(targetPath, std::ios::out | std::ios::trunc | std::ios::binary);
        if (!file.is_open()) {
            return false;
        }

        std::string serialized = j.dump(4);
        file.write(serialized.data(), serialized.size());
        file.close();
        return file.good();
    } catch (...) {
        return false;
    }
}

} // namespace spotcloud::config
