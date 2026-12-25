#pragma once

namespace gameMenu {
// 复用电台字幕已验证的 1.0.2.1 前端、用户暂停、菜单暂停和系统暂停标志。
inline constexpr Cell FLAGS[]{0x09848C01, 0x0ABBE2E0, 0x0ABBE2E1, 0x07446278};
inline bool active() {
    if (getGameVersion() != 1794606036) return false;
    const auto base = reinterpret_cast<Cell>(getGameBase());
    static bool reported{};
    for (Cell offset : FLAGS) {
        BYTE value{};
        if (!base || !ReadProcessMemory(GetCurrentProcess(),
                reinterpret_cast<const void*>(base + offset), &value, sizeof(value), nullptr)) {
            if (!reported) logLine("[LittleViceTweaks] Cannot read pause flags");
            reported = true;
            continue;
        }
        if (value) return true;
    }
    return false;
}
}
