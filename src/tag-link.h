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
};
inline Trial trial{};

// 添加与取消是不同的原生接口。只有添加需要第三个参数。
inline void apply(Entity e) {
    const bool add = trial.desired == 1;
    nativeInit(add ? ADD_TAG : REMOVE_TAG);
    nativePush64(e[0]);
    nativePush64(e[1]);
    if (add) nativePush64(0);
    nativeCall();
}

// 只处理按键时的快照，逐人复查归属、存活与当前状态，不补扫增援。
inline void applyRoster(Entity anchor, const tagRoster::Member& base) {
    const auto& list = tagState::roster;
    for (U i = 0; i < list.count; ++i) {
        const Entity e = list.others[i];
        if (e == anchor || !tagRoster::isPed(e)) continue;
        if (tagRoster::exclude(base, tagRoster::read(e))) continue;
        const int state = tagState::query(e);
        if (state == tagState::UNKNOWN || state == trial.desired) continue;
        apply(e);
    }
}

inline void decide() {
    if (!trial.at || trial.decided) return;
    trial.decided=true;
    if (!ready || !trial.nativeInput) return;
    const Entity anchor = tagState::anchor;
    const auto& prior = tagState::before;
    if (trial.at != tagState::trigger || prior.ped != anchor || prior.value == tagState::UNKNOWN)
        return;
    const int current = tagState::query(anchor);
    if (current == tagState::UNKNOWN || current == prior.value || (!current && !removeReady)) return;
    const auto base = tagRoster::read(anchor);
    if (tagRoster::exclude(base, base)) return;
    trial.desired = current;
    applyRoster(anchor,base);
}
}
