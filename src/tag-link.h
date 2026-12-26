#pragma once
#include "tag-state.h"

namespace tagLink {
using Entity = tagRoster::Entity;
constexpr Cell ADD_TAG = 0x1FA587E85DE97A2A;
constexpr Cell REMOVE_TAG = 0xF707E2C0E9A5A84B;
inline bool ready{}, removeReady{};

struct Trial {
    Cell at{};
    bool nativeInput{}, decided{};
    int desired{tagState::UNKNOWN};
    tagRoster::Snapshot changed{};
};
inline Trial trial{};

inline void report(Cell now, const char* phase, Entity ped, int state, std::string& log) {
    char line[192]{};
    std::snprintf(line, sizeof line, "%llu link-%s trigger=%llu ped=%016llX:%016llX tagged=%d\n",
        now, phase, trial.at, ped[0], ped[1], state);
    log += line;
}

// 添加与取消是不同的原生接口。只有添加需要第三个参数。
inline void apply(Cell now, Entity e, int prior, std::string& log) {
    const bool add = trial.desired == 1;
    report(now, add ? "add-request" : "remove-request", e, prior, log);
    nativeInit(add ? ADD_TAG : REMOVE_TAG);
    nativePush64(e[0]);
    nativePush64(e[1]);
    if (add) nativePush64(0);
    nativeCall();
    trial.changed.others[trial.changed.count++] = e;
    report(now, "immediate", e, tagState::query(e), log);
}

// 只处理按键时的快照，逐人复查归属、存活与当前状态，不补扫增援。
inline void applyRoster(Cell now, Entity anchor, const tagRoster::Member& base, std::string& log) {
    const auto& list = tagState::roster;
    for (U i = 0; i < list.count; ++i) {
        const Entity e = list.others[i];
        if (e == anchor || !tagRoster::isPed(e)) continue;
        if (tagRoster::exclude(base, tagRoster::read(e))) continue;
        const int state = tagState::query(e);
        if (state == tagState::UNKNOWN || state == trial.desired) continue;
        apply(now, e, state, log);
    }
}

inline const char* attempt(Cell now, std::string& log) {
    if (!ready) return "unavailable";
    if (!trial.nativeInput) return "no-native-input";
    const Entity anchor = tagState::anchor;
    const auto& prior = tagState::before;
    if (trial.at != tagState::trigger || prior.ped != anchor || prior.value == tagState::UNKNOWN)
        return "unknown-before";
    const int current = tagState::query(anchor);
    if (current == tagState::UNKNOWN || current == prior.value) return "no-confirmed-change";
    if (!current && !removeReady) return "remove-unavailable";
    const auto base = tagRoster::read(anchor);
    if (tagRoster::exclude(base, base)) return "invalid-anchor";
    trial.desired = current;
    applyRoster(now, anchor, base, log);
    if (!trial.changed.count) return "no-eligible-candidate";
    return nullptr;
}

inline void decide(Cell now, std::string& log) {
    if (!trial.at || trial.decided) return;
    trial.decided = true;
    if (const auto* reason = attempt(now, log))
        log += std::to_string(now) + " link-skip trigger=" + std::to_string(trial.at) + " reason=" + reason + "\n";
}

inline void finish(Cell now, std::string& log) {
    U verified{};
    for (U i = 0; i < trial.changed.count; ++i) {
        const auto e = trial.changed.others[i];
        const int state = tagState::query(e);
        report(now, "verify", e, state, log);
        if (state == trial.desired) ++verified;
    }
    if (trial.changed.count) {
        log += std::string("link-summary mode=") + (trial.desired ? "add" : "remove")
            + " requested=" + std::to_string(trial.changed.count) + " verified=" + std::to_string(verified) + "\n";
    } else if (trial.at && !trial.decided) log += "link-skip reason=missed-window\n";
    trial = {};
}
}
