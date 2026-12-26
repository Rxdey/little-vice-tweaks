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

inline void record(std::string& log, Entity e, const Member& m, const char* reason) {
    char line[240]{};
    std::snprintf(line, sizeof line,
        "  %s ped=%016llX:%016llX owner=%08X candidateHash=%08X relation=%08X mission=%d dead=%d player=%d\n",
        reason ? reason : "candidate", e[0], e[1], m.owner, m.script, m.relation,
        int(m.mission), int(m.dead), int(m.player));
    log += line;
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
inline bool nearby(Entity anchor, std::string& log, Visit visit) {
    const auto pos = headlights::call(COORDS, {anchor[0], anchor[1], 0});
    if (!headlights::positionValid(pos)) { log += "skip=invalid-position\n"; return false; }
    const U id = U(headlights::call(CREATE, {1})[0]);
    if (!U(headlights::call(VALID, {id})[0])) {
        logLine("[TagProbe] invalid temporary itemset");
        log += "error=itemset\n";
        return false;
    }
    const ItemSet cleanup{id};
    const U found = U(headlights::call(NEAR_POINT, {pos[0], pos[1], std::bit_cast<U>(RADIUS), id, 1})[0]);
    const U total = U(headlights::call(SET_SIZE, {id})[0]);
    if (found > INT_MAX || total > INT_MAX) {
        logLine("[TagProbe] invalid nearby count");
        log += "error=count\n";
        return false;
    }
    log += "radius=" + std::to_string(U(RADIUS)) + " found=" + std::to_string(found)
        + " size=" + std::to_string(total) + " truncated=" + std::to_string(int(total > LIMIT)) + "\n";
    for (U i = 0; i < std::min(total, LIMIT); ++i) {
        const Cell item = headlights::call(ITEM, {i, id})[0];
        visit(headlights::call(ENTITY, {item}));
    }
    return true;
}

inline void scan(Cell now, const std::array<Entity, 3>& targets, std::string& log, Snapshot& snapshot) {
    snapshot.count = 0;
    log += std::to_string(now) + " ROSTER ";
    const bool aim = isPed(targets[0]), locked = isPed(targets[1]);
    if (aim && locked && targets[0] != targets[1]) { log += "skip=ambiguous\n"; return; }
    if (!aim && !locked) { log += "skip=no-ped\n"; return; }
    const Entity anchor = locked ? targets[1] : targets[0];
    const auto base = read(anchor);
    if (const auto* reason = exclude(base, base)) {
        log += "skip=" + std::string(reason) + "\n";
        return;
    }
    Snapshot raw;
    if (!nearby(anchor, log, [&raw](Entity e) { raw.others[raw.count++] = e; })) return;
    record(log, anchor, base, "anchor");
    std::array<Entity, LIMIT> seen{};
    U used{}, candidates{}, invalid{}, duplicates{};
    bool anchorSeen{};
    for (U i = 0; i < raw.count; ++i) {
        const Entity e = raw.others[i];
        if (e == anchor) { anchorSeen = true; continue; }
        if (!isPed(e)) { ++invalid; continue; }
        const auto end = seen.begin() + used;
        if (std::find(seen.begin(), end, e) != end) { ++duplicates; continue; }
        seen[used++] = e;
        const auto member = read(e);
        const char* reason = exclude(base, member);
        if (!reason) snapshot.others[candidates++] = e;
        record(log, e, member, reason);
    }
    snapshot.count = candidates;
    log += "ROSTER end anchorSeen=" + std::to_string(int(anchorSeen)) +
        " additional=" + std::to_string(candidates) + " excluded=" + std::to_string(used - candidates)
        + " invalid=" + std::to_string(invalid) + " duplicates=" + std::to_string(duplicates) + "\n";
}
}
