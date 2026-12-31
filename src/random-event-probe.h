#pragma once
#include "random-event-preview.h"

namespace randomProbe {
inline Cell nextPoll{};
inline Stats totals{};
inline bool available{};
inline bool featureOn{};

// 总开关关闭时让出全部组合键。暂停采集时仍保留恢复键。
inline bool handleKey(unsigned combo) {
    if (!settings::eventEnabled()) return false;
    if (settings::current.eventManual && settings::current.eventKey && combo == settings::current.eventKey) {
        preview = true;
        return true;
    }
    if (combo == (settings::ALT | '4')) {
        toggle = true;
        return true;
    }
    return false;
}

inline void drain() {
    static std::array<Event, queue.size()> batch{};
    const auto n = take(batch.data(), totals);
    for (size_t i=0; i<n; ++i) record(batch[i]);
}

inline void unload() {
    overlay::owner=nullptr;
    hud::clear();
    active=false;
}

// 始终注册监听，菜单里的开关可在运行中随时启停采集。
inline void start(HMODULE module) {
    if (getGameVersion() != 1794606036 || settings::dataDirectory.empty()) {
        logLine("[RandomProbe] unsupported build or missing settings directory");
        return;
    }
    overlay::owner=module;
    U count{};
    for (const auto& spec : SPECS) {
        const bool ok = nativeExists(spec.hash) && runtime::watchNative(spec.hash, observe);
        if (spec.hash == SPECS[Outcome].hash) alertsEnabled = ok;
        if (ok) ++count;
        else logLine(spec.label);
    }
    canQuery = nativeExists(VALID) && nativeExists(GUID_OF) && nativeExists(TYPE);
    canLocate = nativeExists(TRANSFORM) != FALSE;
    canPlayer = nativeExists(headlights::PLAYER) && nativeExists(COORDS);
    alertsEnabled = alertsEnabled && canQuery && canPlayer;
    available = count > 0;
    if (!available) {
        showNotification(ui::text("随机事件采集启动失败","Event probe unavailable"));
        return;
    }
    unloadHandlerRegister(module, unload);
    featureOn = settings::eventEnabled();
    active = featureOn;
    if (!(count == Count && canQuery && canLocate && canPlayer))
        logLine("[RandomProbe] Event probe limited");
}

inline void step(Cell now) {
    hud::resumeClock(now);
    if (const auto err=overlay::failure.exchange(0)) {
        char note[96]{};
        std::snprintf(note, sizeof note, "[RandomProbe] preview overlay failed, code=%lu", err);
        logLine(note);
        hud::clear();
        showNotification(ui::text("候选标记绘制失败","Candidate overlay failed"));
    }
    const bool change = toggle.exchange(false);
    const bool inspect = preview.exchange(false);
    if (!available) {
        if (inspect) showNotification(ui::text("事件采集不可用","Event capture unavailable"));
        return;
    }
    // 菜单开关决定总启用状态，切换时立即停采或恢复，不依赖 Alt+4 暂停。
    const bool enabled = settings::eventEnabled();
    if (enabled != featureOn) {
        featureOn = enabled;
        if (enabled) {
            live.fill({});
            mission = -1;
            active = true;
        } else {
            if (active.exchange(false)) drain();
            hud::clear();
            bannerUntil = 0;
        }
    }
    if (!enabled) return;
    if (!settings::current.eventManual && hud::expires) hud::clear();
    if (!settings::current.eventNotify) bannerUntil = 0;
    if (!active.load()) {
        if (!change) {
            if (inspect) showNotification(ui::text("采集已暂停 · Alt+4 恢复","Paused · Alt+4 resume"));
            return;
        }
        live.fill({});
        mission = -1;
        active = true;
    } else if (change) active = false;
    if (!change && !inspect && now < nextPoll) return;
    nextPoll = now + 50;
    Pair player{};
    AcquireSRWLockShared(&lock);
    const bool hasEvents = used != 0;
    ReleaseSRWLockShared(&lock);
    if (inspect || hasEvents || (canQuery && needsQuery)) player = playerPosition();
    drain();
    if (active.load()) enrich(now, player);
    if (!active.load()) bannerUntil = 0;
    hud::prune(now);
    if (inspect && active.load()) showCandidates(now, player);
    if (change) showNotification(active.load() ? ui::text("事件提醒和采集已恢复","Alerts and capture resumed")
        : ui::text("事件提醒和采集已暂停","Alerts and capture paused"));
}
}
