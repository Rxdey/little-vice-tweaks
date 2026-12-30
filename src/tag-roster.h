#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <string>

namespace tagRoster {
using Entity = headlights::Pair;
constexpr Cell CREATE = 0xCCDFF9A55E50E9F7, VALID = 0xAC10A3892CF89A2E,
    DESTROY = 0xEFAB646D8ED43960, SET_SIZE = 0x539FE756AA0D1C8A,
    NEAR_POINT = 0xF9ACE1E1A64A83B4, ITEM = 0xF05489EDD8A5D1D3,
    ENTITY = 0x2B1050F111FB3F50, COORDS = 0x6C660BB25792A0F9,
    PLAYER = 0x73934974EDACB3CB;
constexpr float RADIUS = 150.f;
constexpr U LIMIT = 256;

struct Member {
    U owner{}, relation{}, script{};
    bool mission{}, dead{}, player{};
};

// 关系组仅作交叉验证，不能单独推断据点或敌意。
inline const char* exclude(const Member& anchor, const Member& other) {
    if (other.player) return "player";
    if (other.dead) return "dead";
    if (!other.owner || other.owner != anchor.owner) return "owner";
    if (!other.mission) return "non-mission";
    if (!other.relation || other.relation != anchor.relation) return "relation";
    if (!other.script || other.script != anchor.script) return "script";
    return nullptr;
}

inline bool available() {
    for (Cell id : {CREATE, VALID, DESTROY, SET_SIZE, NEAR_POINT, ITEM, ENTITY, COORDS, PLAYER,
            tagProbe::THREAD_ACTIVE, tagProbe::THREAD_HASH}) {
        if (nativeExists(id)) continue;
        char msg[96]{};
        std::snprintf(msg, sizeof msg, "[TagProbe] roster missing native %016llX", id);
        logLine(msg);
        return false;
    }
    return true;
}

inline bool isPed(Entity e) {
    return e != Entity{} && U(headlights::call(tagProbe::EXISTS, {e[0], e[1]})[0]) &&
        U(headlights::call(tagProbe::PED, {e[0], e[1]})[0]);
}

inline Member read(Entity e) {
    const auto get = [e](Cell id) { return U(headlights::call(id, {e[0], e[1]})[0]); };
    const U owner = get(tagProbe::OWNER);
    const bool live = owner && U(headlights::call(tagProbe::THREAD_ACTIVE, {owner, 0})[0]);
    const U script = live ? U(headlights::call(tagProbe::THREAD_HASH, {owner})[0]) : 0;
    return {owner, get(tagProbe::RELATION), script, get(tagProbe::MISSION) != 0,
        get(tagProbe::DEAD) != 0, get(PLAYER) != 0};
}

struct ItemSet {
    const U id;
    ~ItemSet() { headlights::call(DESTROY, {id}); }
};

struct Snapshot {
    std::array<Entity, LIMIT> others{};
    U count{};
};

// 共用原有的临时集合查询，回调结束即释放，不跨帧保存游戏资源。
template<class Visit>
inline bool nearby(Entity anchor, Visit visit) {
    const auto pos = headlights::call(COORDS, {anchor[0], anchor[1], 0});
    if (!headlights::positionValid(pos)) return false;
    const U id = U(headlights::call(CREATE, {1})[0]);
    if (!U(headlights::call(VALID, {id})[0])) {
        logLine("[TagProbe] invalid temporary itemset");
        return false;
    }
    const ItemSet cleanup{id};
    const U found = U(headlights::call(NEAR_POINT, {pos[0], pos[1], std::bit_cast<U>(RADIUS), id, 1})[0]);
    const U total = U(headlights::call(SET_SIZE, {id})[0]);
    if (found > INT_MAX || total > INT_MAX) {
        logLine("[TagProbe] invalid nearby count");
        return false;
    }
    for (U i = 0; i < std::min(total, LIMIT); ++i) {
        const Cell item = headlights::call(ITEM, {i, id})[0];
        visit(headlights::call(ENTITY, {item}));
    }
    return true;
}

inline void scan(const std::array<Entity, 3>& targets, Snapshot& snapshot) {
    snapshot.count = 0;
    const bool aim = isPed(targets[0]), locked = isPed(targets[1]);
    if ((aim && locked && targets[0] != targets[1]) || (!aim && !locked)) return;
    const Entity anchor = locked ? targets[1] : targets[0];
    const auto base = read(anchor);
    if (exclude(base, base)) return;
    Snapshot raw;
    if (!nearby(anchor, [&raw](Entity e) { raw.others[raw.count++] = e; })) return;
    std::array<Entity, LIMIT> seen{};
    U used{}, candidates{};
    for (U i = 0; i < raw.count; ++i) {
        const Entity e = raw.others[i];
        if (e == anchor || !isPed(e)) continue;
        const auto end = seen.begin() + used;
        if (std::find(seen.begin(), end, e) != end) continue;
        seen[used++] = e;
        const auto member = read(e);
        const char* reason = exclude(base, member);
        if (!reason) snapshot.others[candidates++] = e;
    }
    snapshot.count = candidates;
}
}
