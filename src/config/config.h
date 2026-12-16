#pragma once

#include <string>
#include <nlohmann/json.hpp>

namespace spotcloud::config {

struct WindowGeometry {
    int x = -1;
    int y = -1;
    int collapsedWidth = 480;
    int collapsedHeight = 58;
    int expandedWidth = 480;
    int expandedHeight = 400;

    bool operator==(const WindowGeometry& other) const = default;
};

struct AppSettings {
    WindowGeometry geometry;
    bool isPinned = false;
    bool clickThrough = false;
    bool musicOnlyFilter = true;
    std::wstring customCacheDir;
    int carouselIntervalMs = 6000;
    int transparencyLevel = 2; // Tray panel-opacity preset: 0 = I (opaque) .. 3 = IIII (most transparent)
    int colorScheme = 0;       // Tray colour scheme: 0 = 常规, 1 = 多彩

    bool operator==(const AppSettings& other) const = default;
};

// nlohmann::json serialization ADL functions
void to_json(nlohmann::json& j, const WindowGeometry& g);
void from_json(const nlohmann::json& j, WindowGeometry& g);

void to_json(nlohmann::json& j, const AppSettings& s);
void from_json(const nlohmann::json& j, AppSettings& s);

// Persistence APIs
[[nodiscard]] std::wstring GetDefaultConfigPath();
[[nodiscard]] AppSettings LoadConfig(const std::wstring& path = L"");
bool SaveConfig(const AppSettings& settings, const std::wstring& path = L"");

} // namespace spotcloud::config
