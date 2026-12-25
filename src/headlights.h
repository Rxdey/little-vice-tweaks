#pragma once
#include <array>
#include <bit>
#include <cmath>
#include "language.h"
#include "light-stage.h"
#include "light-timing.h"

namespace headlights {
// 来源 ViceHook 0.20 SDK / ScriptHook VI NativeDB，实体与向量均占两个槽。
using Pair = std::array<Cell, 2>;
constexpr Cell PLAYER = 0x6471F11FF69D8A77, VEHICLE = 0xE5D157829F6B52FE,
    SEAT = 0x8F49AC9944BF22DD, OFFSET = 0x4F1ED7B7E7660CD7,
    LIGHT = 0xF206D80B2D261FB3, HOUR = 0x3D4E6E6637D30DF7;
// 1.0.2.1：按车辆和灯组哈希读取灯光组件的当前开关，避免依赖按键或强制远光。
constexpr Cell LIGHT_ACTIVE = 0x67AB7A0838693A63;
constexpr U BEAM_A = 0xC6A2C4F2, BEAM_B = 0xE3A0BAC9;
inline unsigned beamMask{};
enum class State { Off, Unsupported, Day, OnFoot, Passenger, Dark, Invalid, Active };
inline State state{};
inline const char* status() {
    switch (state) {
    case State::Unsupported: return ui::text("游戏版本或灯光接口不支持。", "Unsupported game version or lighting API.");
    case State::Day: return ui::text("白天暂停补光，夜间为 19:00 至次日 06:00。", "Night only. Active from 19:00 to 06:00 in game.");
    case State::OnFoot: return ui::text("请进入车辆并坐到驾驶位。", "Get in the driver seat to use extra lighting.");
    case State::Passenger: return ui::text("未识别到玩家驾驶，补光暂停。", "Extra lighting is only available to the driver.");
    case State::Dark: return ui::text("未检测到前灯开启，暂停补光。", "Turn on the headlights to use extra lighting.");
    case State::Invalid: return ui::text("无法取得有效坐标，补光暂停。", "Vehicle position unavailable. Lighting paused.");
    case State::Active: return ui::text("正在补光。左右调整，切回关闭可对照原车灯。", "Active. Use left or right to adjust the level.");
    default: return ui::text("左右调整车前补光，不改原车灯。", "Use left or right to set the lighting level.");
    }
}

inline bool available() {
    if (getGameVersion() != 1794606036) return false;
    for (Cell id : {PLAYER, VEHICLE, SEAT, OFFSET, LIGHT, HOUR, LIGHT_ACTIVE})
        if (!nativeExists(id)) return false;
    return true;
}

inline Pair call(Cell id, std::initializer_list<Cell> args = {}) {
    nativeInit(id);
    for (Cell value : args) nativePush64(value);
    const auto* r = nativeCall();
    return r ? Pair{r[0], r[1]} : Pair{};
}

inline bool positionValid(Pair pos) {
    auto xyz = std::bit_cast<std::array<float, 4>>(pos);
    for (int i = 0; i < 3; ++i)
        if (!std::isfinite(xyz[i]) || std::abs(xyz[i]) > 100000.f) return false;
    return xyz[0] != 0 || xyz[1] != 0 || xyz[2] != 0;
}

inline lightStage::Vector offsetAt(Pair car, float distance, float height) {
    const auto offset = std::bit_cast<Pair>(lightStage::Vector{0, distance, height, 0});
    return std::bit_cast<lightStage::Vector>(call(OFFSET, {car[0], car[1], offset[0], offset[1]}));
}

inline bool readPose(Pair car, int level, lightStage::Pose& pose) {
    pose.origin = offsetAt(car, 0, 0);
    const auto ahead = offsetAt(car, 64, 0);
    const auto above = offsetAt(car, 0, 16);
    if (!positionValid(std::bit_cast<Pair>(pose.origin))) return false;
    float forwardLength{}, upLength{}, dot{};
    for (int j = 0; j < 3; ++j) {
        const float f = (ahead[j] - pose.origin[j]) / 64.f;
        const float u = (above[j] - pose.origin[j]) / 16.f;
        pose.forward[j] = f;
        pose.up[j] = u;
        forwardLength += f * f;
        upLength += u * u;
        dot += f * u;
    }
    pose.at = GetTickCount64();
    pose.level = level;
    return std::abs(forwardLength - 1) < .05f && std::abs(upLength - 1) < .05f && std::abs(dot) < .05f;
}

inline void drawSource(Pair point, float radius, float power) {
    nativeInit(LIGHT);
    for (Cell arg : std::array<Cell,7>{point[0], point[1], 255, 244, 225,
            std::bit_cast<U>(radius), std::bit_cast<U>(power)})
        nativePush64(arg);
    nativeCall();
}

inline State render(const settings::Options& o) {
    beamMask = 0;
    if (!o.lightLevel) return State::Off;
    static const bool supported = available();
    if (!supported) return State::Unsupported;
    const U hour = U(call(HOUR)[0]);
    if (hour >= 24 || (hour >= 6 && hour < 19)) return State::Day;
    const auto ped = call(PLAYER);
    if (ped == Pair{}) return State::OnFoot;
    const auto car = call(VEHICLE, {ped[0], ped[1], 0});
    if (car == Pair{}) return State::OnFoot;
    if (call(SEAT, {car[0], car[1], 0xffffffffu}) != ped) return State::Passenger;

    if (call(LIGHT_ACTIVE, {car[0], car[1], BEAM_A})[0]) beamMask |= 1;
    if (call(LIGHT_ACTIVE, {car[0], car[1], BEAM_B})[0]) beamMask |= 2;
    if (!beamMask) return State::Dark;

    lightStage::Pose pose{};
    if (!readPose(car, o.lightLevel, pose)) return State::Invalid;
    const bool viaStage = lightStage::publish(pose);
    static bool lastPath{};
    if (lastPath != viaStage) {
        logLine(viaStage ? "[Headlights] Drawing in light stage" : "[Headlights] Drawing in script");
        lastPath = viaStage;
    }
    if (!viaStage) {
        // 未检测到有效的灯光更新入口时，保留原有脚本绘制路径。
        const auto profile = PROFILES[o.lightLevel];
        for (int i = 0; i < profile.count; ++i)
            drawSource(std::bit_cast<Pair>(pose.position(ZONES[i])), ZONES[i].radius, powerAt(profile, i));
    }
    lightTiming::sample(car[0], car[1], hour, o.lightLevel);
    return State::Active;
}

inline void step() {
    static unsigned previousMask{};
    static int previousLevel{};
    if (previousLevel != settings::current.lightLevel) lightTiming::batch = {};
    const auto next = render(settings::current);
    if (next != State::Active) {
        if (state == State::Active) lightStage::clear();
        lightTiming::batch = {};
    }
    if (next == state && previousMask == beamMask && previousLevel == settings::current.lightLevel) return;
    previousMask = beamMask;
    previousLevel = settings::current.lightLevel;
    state = next;
    char line[256]{};
    std::snprintf(line, sizeof line, "[Headlights] level=%d beams=%u %s", previousLevel,
        beamMask, state == State::Off ? "Off" : status());
    logLine(line);
}
}
