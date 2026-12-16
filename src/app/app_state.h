#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <string>
#include <vector>
#include <optional>

#include "render/ui_components.h"
#include "config/config.h"

namespace spotcloud::app {

struct AppState {
    spotcloud::render::RenderState render;
    spotcloud::config::AppSettings settings;

    int64_t carouselDelayMs = 6000;

    std::wstring currentTrackKey;
};

} // namespace spotcloud::app
