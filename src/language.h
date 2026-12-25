#pragma once
#include "settings.h"

namespace ui {
// 绘制时读取当前语言，切换后无需重新加载插件。
inline const char* text(const char* zh, const char* en) {
    return settings::current.english ? en : zh;
}

struct Label {
    const char* zh;
    const char* en;
    const char* get() const { return text(zh, en); }
};

inline const char* quickFinish() { return text("快速完成", "Quick Finish"); }
}
