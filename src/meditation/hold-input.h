#pragma once

enum class Device { Keyboard, Xbox, PlayStation };

// 切换场景、失焦或卡帧后必须重新按下，不能沿用上一段计时。
struct HoldInput {
    Cell start{}, previous{};
    bool armed{};
    Device source{};
    float progress{};

    bool update(Cell now, Device device, bool held) {
        if (previous && (now - previous > 250 || (start && device != source))) *this = {};
        previous = now;
        source = device;
        if (!held) {
            start = 0;
            armed = true;
            progress = 0;
        } else if (armed) {
            if (!start) start = now;
            progress = std::min(1.f, float(now - start) / 1000.f);
            if (progress >= 1.f) {
                armed = false;
                return true;
            }
        }
        return false;
    }
};
