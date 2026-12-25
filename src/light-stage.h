#pragma once
#include <atomic>
#include <cstring>
#include "light-profile.h"

namespace lightStage {
using namespace headlights;
using Vector = std::array<float, 4>;
using Reset = void (*)();
using Emit = void (*)(const Vector*, int, int, int, float, float);
struct Pose {
    Vector origin{}, forward{}, up{};
    Cell at{};
    int level{};

    // 只传车辆坐标系，不跨线程保留游戏实体或上一帧的灯光列表。
    Vector position(Zone zone) const {
        auto point = origin;
        for (int j = 0; j < 3; ++j)
            point[j] += forward[j] * zone.distance + up[j] * zone.height;
        return point;
    }
    bool fresh(Cell now) const { return level > 0 && level <= settings::MAX_LIGHT_LEVEL && now >= at && now - at <= 150; }
};

inline Reset original{};
inline Emit emit{};
inline volatile const U* count{};
inline volatile const U* slot{};
inline SRWLOCK lock = SRWLOCK_INIT;
inline Pose current;
inline std::atomic<bool> enabled{};
inline std::atomic<Cell> lastCycle{};
inline std::atomic<U> cycles{}, submissions{}, rejected{};
inline bool installed{};
inline std::atomic<U> drawing{};
inline U consecutiveRejects{};

inline void clear() {
    if (!installed) return;
    AcquireSRWLockExclusive(&lock);
    current = {};
    ReleaseSRWLockExclusive(&lock);
}

inline bool publish(const Pose& pose) {
    if (!installed || !enabled) return false;
    const Cell last = lastCycle.load();
    if (!last || pose.at > last + 150) {
        clear();
        return false;
    }
    AcquireSRWLockExclusive(&lock);
    current = pose;
    ReleaseSRWLockExclusive(&lock);
    return true;
}

inline void illuminate(const Pose& pose) {
    const auto profile = PROFILES[pose.level];
    for (int i = 0; i < profile.count; ++i) {
        // 游戏绘制入口使用对齐的四浮点坐标。
        alignas(16) const Vector point = pose.position(ZONES[i]);
        emit(&point, 255, 244, 225, ZONES[i].radius, powerAt(profile, i));
    }
}

// 在游戏完成动态光源列表切换后提交。此处不调用 ViceHook 的脚本接口。
inline void beginLights() {
    const U previous = *slot;
    original();
    if (!enabled || previous > 1 || *slot != (previous ^ 1u)) return;
    AcquireSRWLockShared(&lock);
    const auto pose = current;
    const Cell now = GetTickCount64();
    lastCycle = now;
    const bool ready = enabled && pose.fresh(now);
    if (ready) ++drawing;
    ReleaseSRWLockShared(&lock);
    if (!ready) return;

    ++cycles;
    const U before = *count;
    const U needed = U(PROFILES[pose.level].count);
    if (before <= 384u - needed) {
        illuminate(pose);
        if (*count >= before + needed) {
            ++submissions;
            consecutiveRejects = 0;
        } else {
            ++rejected;
            if (++consecutiveRejects >= 3) enabled = false;
        }
    } else ++rejected;
    --drawing;
}

inline void shutdown() {
    enabled = false;
    clear();
    while (drawing.load()) Sleep(1);
}

inline void install(HMODULE module) {
    if (getGameVersion() != 1794606036) return;
    auto* base = static_cast<BYTE*>(getGameBase());
    // 限定 Xbox 1.0.2.1，核对灯光更新、列表轮换和 DRAW_LIGHT_WITH_RANGE 的实际绘制入口。
    constexpr BYTE BEGIN[]{0x48,0x83,0xec,0x28,0xe8,0xc7,0x71,0x0a,0x05,0x90,0x48,0x83,0xc4,0x28};
    constexpr BYTE SWAP[]{0x89,0x0d,0x70,0xbb,0x40,0x03};
    constexpr BYTE DRAW[]{0x48,0x83,0xec,0x48,0xc5,0xf8,0x28,0x11,0xc5,0xfa,0x10,0x44,0x24,0x70};
    BYTE bytes[sizeof DRAW]{};
    U initial[4]{};
    if (!base || !memRead(base + 0x54C1CAA, bytes, sizeof SWAP) || std::memcmp(bytes, SWAP, sizeof SWAP) ||
        !memRead(base + 0x3C34B80, bytes, sizeof DRAW) || std::memcmp(bytes, DRAW, sizeof DRAW) ||
        !memRead(base + 0x88CD814, initial, sizeof initial) || initial[3] > 1) {
        logLine("[Headlights] Light stage mismatch, using script drawing");
        return;
    }
    slot = reinterpret_cast<const volatile U*>(base + 0x88CD820);
    count = reinterpret_cast<const volatile U*>(base + 0x88CD814);
    emit = reinterpret_cast<Emit>(base + 0x3C34B80);
    installed = runtime::installHook(module, base + 0x41AA50, reinterpret_cast<void*>(beginLights),
        reinterpret_cast<void**>(&original), BEGIN, sizeof BEGIN) > 0;
    if (installed) unloadHandlerRegister(module, shutdown);
    enabled = installed;
    logLine(installed ? "[Headlights] Light stage ready" : "[Headlights] Stage unavailable, using script drawing");
}
}
