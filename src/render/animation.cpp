#include "render/animation.h"

namespace spotcloud::render {

void AnimationController::Start(float startVal, float targetVal, int durationMs) {
    m_startVal = startVal;
    m_targetVal = targetVal;
    m_currentValue = startVal;
    m_durationMs = (durationMs > 0) ? durationMs : 200;
    m_progress = 0.0f;
    m_active = true;
    m_startTime = std::chrono::steady_clock::now();
}

void AnimationController::Update(const std::chrono::steady_clock::time_point& now) {
    if (!m_active) return;

    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - m_startTime).count();
    if (elapsed >= m_durationMs) {
        Finish();
        return;
    }

    m_progress = static_cast<float>(elapsed) / static_cast<float>(m_durationMs);
    float eased = EaseOutCubic(m_progress);
    m_currentValue = m_startVal + (m_targetVal - m_startVal) * eased;
}

void AnimationController::Finish() {
    m_progress = 1.0f;
    m_currentValue = m_targetVal;
    m_active = false;
}

} // namespace spotcloud::render
