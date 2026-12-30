#pragma once
#ifndef LVT_RANDOM_EVENT
#error Local experiments require a development build.
#endif
#include "random-event-preview.h"
#include "random-event-details.h"

namespace randomProbe {
inline std::wstring path;
inline Cell nextPoll{}, nextFlush{}, nextStats{};
inline Stats totals{};
inline bool available{};
// 实验开关关闭时让出全部组合键。暂停采集时仍保留恢复键。
inline bool handleKey(unsigned combo) {
    if (!settings::randomEventAlert) return false;
    switch (combo) {
    case settings::ALT | '4': toggle = true; break;
    case settings::ALT | '5': mark = true; break;
    case settings::ALT | '6': preview = true; break;
    default: return false;
    }
    return true;
}
constexpr Cell MAX_BYTES = 8 * 1024 * 1024;

inline void stamp(Cell now, const char* action) {
    SYSTEMTIME t{};
    GetLocalTime(&t);
    line("%llu %s %04u-%02u-%02u %02u:%02u:%02u.%03u", now, action,
        U(t.wYear), U(t.wMonth), U(t.wDay), U(t.wHour), U(t.wMinute), U(t.wSecond), U(t.wMilliseconds));
}

inline void summary(Cell now) {
    line("%llu STATS dropped=%u malformed=%u limited=%u evicted=%u", now, totals.dropped,
        totals.malformed, totals.limited, evictions);
    for (U i=0; i<Count; ++i) line("  %s=%llu", SPECS[i].label, totals.calls[i]);
    nextStats = now + 30000;
}

// 仅轮转本采集器的日志，保留上一卷，标记观察点后立即写盘。
inline bool append() {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) {
        if (data.nFileSizeHigh || data.nFileSizeLow + pending.size() > MAX_BYTES) {
            if (!MoveFileExW(path.c_str(), (path + L".previous").c_str(), MOVEFILE_REPLACE_EXISTING)) return false;
        }
    } else if (GetLastError() != ERROR_FILE_NOT_FOUND) return false;
    FILE* f{};
    if (_wfopen_s(&f, path.c_str(), L"ab") || !f) return false;
    const bool ok = std::fwrite(pending.data(), 1, pending.size(), f) == pending.size();
    return std::fclose(f) == 0 && ok;
}

inline bool flush(Cell now) {
    nextFlush = now + 1000;
    if (pending.empty()) return true;
    const bool ok = append();
    pending.clear();
    if (!ok) {
        hud::clear();
        active = available = false;
        logLine("[RandomProbe] log write or rotation failed, capture stopped");
    }
    return ok;
}

inline void drain(Cell now, Pair player) {
    static std::array<Event, queue.size()> batch{};
    const auto n = take(batch.data(), totals);
    // 暂停和卸载时只排空已复制的数据，不再访问游戏对象。
    U threads = active.load() ? 2u : 0u;
    U entities = threads;
    for (size_t i=0; i<n; ++i) {
        const auto& e = batch[i];
        if (e.kind == BindThread) binding(e, threads);
        else if (e.kind == SonarPoint || e.kind == SonarEntity) sonar(e, player, entities);
        else record(e, player);
    }
    if (now >= nextStats) summary(now);
}

inline void unload() {
    hud::clear();
    if (!active.exchange(false)) return;
    const Cell now = GetTickCount64();
    drain(now, {});
    summary(now);
    stamp(now, "END");
    flush(now);
}

inline void start(HMODULE module) {
    if (!settings::randomEventAlert) return;
    if (getGameVersion() != 1794606036 || settings::dataDirectory.empty()) {
        logLine("[RandomProbe] unsupported build or missing settings directory");
        return;
    }
    path = settings::dataDirectory + L"\\random-event-probe.log";
    const Cell now = GetTickCount64();
    stamp(now, "BEGIN random-event-v4");
    initDetails();
    U count{};
    for (const auto& spec : SPECS) {
        const bool ok = nativeExists(spec.hash) && runtime::watchNative(spec.hash, observe);
        if (spec.hash == SPECS[Outcome].hash) alertsEnabled = ok;
        line("  watch %s=%d", spec.label, int(ok));
        if (ok) ++count;
        else logLine(spec.label);
    }
    canQuery = nativeExists(VALID) && nativeExists(GUID_OF) && nativeExists(TYPE)
        && nativeExists(NAME) && nativeExists(MANAGED);
    canLocate = nativeExists(TRANSFORM) != FALSE;
    canPlayer = nativeExists(headlights::PLAYER) && nativeExists(COORDS);
    alertsEnabled = alertsEnabled && canQuery && canPlayer;
    line("  alerts=%d", int(alertsEnabled));
    line("  watches=%u/%u metadata=%d transform=%d player=%d", count, U(Count),
        int(canQuery), int(canLocate), int(canPlayer));
    available = flush(now) && count > 0;
    if (!available) {
        showNotification(ui::text("随机事件采集启动失败，请检查日志","Event probe unavailable. Check logs."));
        return;
    }
    unloadHandlerRegister(module, unload);
    nextStats = now + 30000;
    active = true;
    if (!(count == Count && canQuery && canLocate && canPlayer))
        logLine("[RandomProbe] Event probe limited, see random-event-probe.log");
}

inline void step(Cell now) {
    const bool change = toggle.exchange(false);
    const bool bookmark = mark.exchange(false);
    const bool inspect = preview.exchange(false);
    if (!available) {
        if (inspect) showNotification(ui::text("事件采集不可用","Event capture unavailable"));
        return;
    }
    if (!active.load()) {
        if (!change) {
            if (bookmark || inspect) showNotification(ui::text("采集已暂停 · Alt+4 恢复","Paused · Alt+4 resume"));
            return;
        }
        live.fill({});
        mission = -1;
        stamp(now, "RESUME");
        active = true;
    } else if (change) active = false;
    if (!change && !bookmark && !inspect && now < nextPoll) return;
    nextPoll = now + 50;
    Pair player{};
    AcquireSRWLockShared(&lock);
    const bool hasEvents = used != 0;
    ReleaseSRWLockShared(&lock);
    if (inspect || bookmark || hasEvents || (canQuery && needsQuery)) player = playerPosition();
    drain(now, player);
    if (active.load()) enrich(now, player);
    if (!active.load()) bannerUntil = 0;
    hud::prune(now);
    if (inspect && active.load()) showCandidates(now, player);
    if (bookmark && active.load()) {
        stamp(now, "BOOKMARK");
        snapshot(now, player);
    }
    if (change && !active.load()) stamp(now, "PAUSE");
    if (change || bookmark) summary(now);
    if ((change || bookmark || now >= nextFlush || pending.size() >= 32768) && !flush(now)) {
        showNotification(ui::text("随机事件日志写入失败，采集已停止","Event log write failed. Capture stopped."));
        return;
    }
    if (change) showNotification(active.load() ? ui::text("事件提醒和采集已恢复","Alerts and capture resumed")
        : ui::text("事件提醒和采集已暂停","Alerts and capture paused"));
    else if (bookmark) {
        const auto tip = std::string(ui::text("随机事件观察点已记录 #","Event bookmark #")) + std::to_string(marks);
        showNotification(tip.c_str());
    }
}
}
