#pragma once
#include <array>
#include <atomic>
#include <cstdio>
#include <string>
#include "tag-action.h"

namespace tagProbe {
using Entity = headlights::Pair;
// 1.0.2.1 NativeDB：实体占两个槽，不能只比较低 32 位。
constexpr Cell PLAYER_INDEX = 0x26A8372BB81C7A4F, AIM = 0xF47CF152597E83EE,
    LOCK = 0x6637598F5199C222;
constexpr Cell EXISTS = 0xD1F0E9882BD42914, PED = 0xD225B15A307E896E,
    OWNER = 0x5B4D4934A2E49B9E, RELATION = 0x9D26A0FB82422FB7,
    MISSION = 0xB24B442EEC7E6F09, DEAD = 0x18AFB44582A4E077;
constexpr Cell THREAD_ACTIVE = 0x27059BE8B91651C9, THREAD_HASH = 0xCA4D7C2F8DB34762;
constexpr Cell WINDOW = 1000;
inline std::atomic_bool active{}, keyTap{};
inline std::wstring path;
inline std::string pending;
inline Cell lastFlush{}, nextSample{}, until{}, lastTrigger{};
inline bool installed{};

struct Input {
    bool ready{}, held{}, priorKey{}, priorPad{};
    bool press(bool connected, WORD buttons, bool blocked, bool key = false, bool tap = false) {
        const bool pad = connected && (buttons & XINPUT_GAMEPAD_DPAD_RIGHT) != 0;
        const bool edge = !blocked && !held && (tap || (key && !priorKey) || (ready && pad && !priorPad));
        ready = connected;
        priorKey = key;
        priorPad = pad;
        held = (held || edge) && (key || pad);
        return edge;
    }
};
inline Input input;

inline bool flush(Cell now) {
    lastFlush = now;
    if (pending.empty()) return true;
    if (path.empty()) { pending.clear(); return false; }
    FILE* file{};
    const auto error = _wfopen_s(&file, path.c_str(), L"ab");
    const bool written = !error && file && std::fwrite(pending.data(), 1, pending.size(), file) == pending.size();
    const bool closed = file && std::fclose(file) == 0;
    pending.clear();
    if (written && closed) return true;
    logLine("[TagProbe] cannot append LittleViceTweaks/tag-probe.log");
    showNotification(ui::text("标记日志写入失败", "Cannot write tag log"));
    path.clear();
    return false;
}

inline Entity target(Cell id, U player) {
    alignas(16) Entity out{};
    const auto ok = headlights::call(id, {player, reinterpret_cast<Cell>(&out)});
    return U(ok[0]) ? out : Entity{};
}

}
#include "tag-roster.h"
#include "tag-state.h"
#include "tag-link.h"
#include "tag-delta.h"

namespace tagProbe {
inline bool rosterReady{};
inline Cell followAt{};

inline bool shouldTrigger(Cell now, bool nativeEdge) {
    return nativeEdge && !followAt && (!lastTrigger || now - lastTrigger >= 250);
}

inline void resolveTarget(Cell now) {
    const auto changed = tagDelta::resolve(now, pending);
    tagState::roster.count = 0;
    if (changed.at && rosterReady) {
        // 准星可能停在遮挡物或相邻 NPC 上，按实际变化的实体筛选据点。
        tagState::anchor = changed.ped;
        tagState::before = changed;
        tagRoster::scan(now, {changed.ped, changed.ped, Entity{}}, pending, tagState::roster);
        tagState::members(now, "candidate-before-link", pending);
        tagLink::decide(now, pending);
    } else {
        tagLink::trial.decided = true;
        pending += "link-skip reason=no-unique-change\n";
    }
    tagDelta::cache.clear();
    followAt = 0;
    nextSample = now;
}

inline bool prepare() {
    if (getGameVersion() != 1794606036) {
        logLine("[TagProbe] unsupported build");
        return false;
    }
    for (Cell id : {PLAYER_INDEX, headlights::PLAYER, AIM, LOCK, EXISTS, PED,
            OWNER, RELATION, MISSION, DEAD, THREAD_ACTIVE, THREAD_HASH}) {
        if (nativeExists(id)) continue;
        char line[96]{};
        std::snprintf(line, sizeof line, "[TagProbe] missing native %016llX", id);
        logLine(line);
        return false;
    }
    if (!installed) {
        tagAction::install();
        rosterReady = tagRoster::available();
        installed = true;
    }
    return true;
}

inline void begin(Cell now) {
    if (!prepare()) {
        showNotification(ui::text("据点联动标记不可用，请查看插件日志", "Group tagging unavailable. Check plugin log"));
        return;
    }
    path = settings::dataDirectory.empty() ? L"" : settings::dataDirectory + L"\\tag-probe.log";
    tagState::reset();
    tagDelta::cache.clear();
    tagDelta::aimCam = nativeExists(tagDelta::AIM_CAM) != FALSE;
    tagDelta::firstPerson = nativeExists(tagDelta::FIRST_PERSON) != FALSE;
    tagState::ready = nativeExists(tagState::QUERY) != FALSE;
    if (!tagState::ready) logLine("[TagProbe] tag query FB7F68BFFB948678 unavailable");
    tagLink::trial = {};
    tagLink::ready = tagState::ready && rosterReady && tagAction::controls && nativeExists(tagLink::ADD_TAG);
    tagLink::removeReady = tagLink::ready && nativeExists(tagLink::REMOVE_TAG);
    if (!tagLink::ready) logLine("[TagProbe] group tagging unavailable");
    else if (!tagLink::removeReady) logLine("[TagProbe] group untagging unavailable");
    followAt = 0;
    pending = "\nBEGIN tick=" + std::to_string(now) + " linkAll=" + std::to_string(int(tagLink::ready))
        + " unlinkAll=" + std::to_string(int(tagLink::removeReady))
        + " tagQuery=" + std::to_string(int(tagState::ready))
        + " roster=" + std::to_string(int(rosterReady)) + "\n";
    input = {};
    keyTap = false;
    nextSample = until = lastTrigger = 0;
    tagAction::reset();
    active = true;
    flush(now);
    if (tagLink::removeReady)
        showNotification(ui::text("据点联动标记与取消已开启", "Group tagging and untagging on"));
    else showNotification(tagLink::ready ?
        ui::text("据点联动标记已开启，取消不可用", "Group tagging on, untagging unavailable") :
        ui::text("据点联动标记不可用", "Group tagging unavailable"));
}

inline void stop(Cell now) {
    active = false;
    if (tagState::trigger) pending += "tag-window interrupted=stop\n";
    tagLink::trial = {};
    tagState::reset();
    tagDelta::cache.clear();
    followAt = until = 0;
    pending += "END tick=" + std::to_string(now) + " inputEdges=" + std::to_string(tagAction::inputs) + "\n";
    flush(now);
}

inline void step(Cell now, bool connected, WORD buttons, bool blocked, bool scope = false, bool enabled = true) {
    if (!enabled) {
        if (active.load()) stop(now);
        return;
    }
    DWORD process{};
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    blocked = blocked || process != GetCurrentProcessId() || gameMenu::active();
    if (!active.load()) {
        if (blocked) return;
        begin(now);
        if (!active.load()) return;
    }
    const bool tap = keyTap.exchange(false);
    const bool key = (GetAsyncKeyState(VK_RIGHT) & 0x8000) != 0;
    const bool physical = input.press(connected, buttons, blocked, key, tap);
    const bool nativeEdge = !blocked && tagAction::poll(now, physical, pending);
    if (blocked) {
        if (until) {
            pending += "link-interrupted=blocked\n";
            flush(now);
            tagLink::trial = {};
            tagState::reset();
        }
        tagDelta::cache.clear();
        followAt = until = 0;
        pending.clear();
        return;
    }
    // 物理按键仅冻结前态。跨帧到达的原生动作是唯一触发源。
    if (physical) tagDelta::cache.physicalAt = now;
    const bool pressed = shouldTrigger(now, nativeEdge);
    if (pressed) {
        if (until) tagLink::finish(now, pending);
        tagLink::trial = {now, true};
        tagDelta::freeze(now);
        lastTrigger = now;
        until = now + WINDOW;
        followAt = now + 250;
        pending += std::to_string(now) + " RIGHT down source=native cached=" + std::to_string(tagDelta::cache.size) + "\n";
        tagState::reset();
        tagState::trigger = now;
    }
    const bool end = until && now >= until;
    if (end) {
        if (tagState::anchor != Entity{}) tagState::sample(now, tagState::anchor, false, false, true, pending);
        tagLink::finish(now, pending);
        tagState::reset();
        followAt = until = 0;
    } else if (followAt && now >= followAt) {
        resolveTarget(now);
    } else if (!followAt && tagLink::ready && !tagDelta::waiting(now)) {
        if (now >= nextSample) {
            const U player = U(headlights::call(PLAYER_INDEX)[0]);
            tagDelta::track(now, target(AIM, player), target(LOCK, player), scope);
            nextSample = now + 80;
        }
        tagDelta::tick(now);
    }
    if (!until && !end) pending.clear();
    if (pressed || end || now - lastFlush >= 250 || pending.size() >= 16384) flush(now);
}
}
