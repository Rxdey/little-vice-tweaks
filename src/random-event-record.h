#pragma once
#include "random-event-alert.h"
#include <cstdarg>
#include <string>

namespace randomProbe {
constexpr Cell VALID = 0x7C9005E835A5EA6D, GUID_OF = 0xCF9E785D13044A44,
    TYPE = 0x5EDFE108B19BE3E9, NAME = 0xFDE509DAE3D96C66, MANAGED = 0xC4A38EA3C3ACF553,
    TRANSFORM = 0x80FEFC7717285E68, COORDS = 0x6C660BB25792A0F9;
inline bool canQuery{}, canLocate{}, canPlayer{};
inline std::string pending;
inline int mission = -1;
inline U marks{}, evictions{};
struct Instance {
    U id{};
    Pair guid{}, pos{};
    Cell seen{}, posAt{};
    U state{};
    bool hasState{}, initialized{}, queried{};
    Signal signal{};
    U guidType{};
    bool itemsRead{};
};
inline void readItems(Instance& row, Cell now);
inline std::array<Instance, 256> live{};
inline size_t cursor{};
inline bool needsQuery{};

inline void line(const char* format, ...) {
    char buffer[384]{};
    va_list args;
    va_start(args, format);
    const int n = std::vsnprintf(buffer, sizeof buffer, format, args);
    va_end(args);
    if (n < 0 || size_t(n) >= sizeof buffer) {
        logLine("[RandomProbe] invalid record length");
        return;
    }
    pending.append(buffer, size_t(n));
    pending += '\n';
}

inline Instance* findId(U id) {
    if (!id) return nullptr;
    for (auto& row : live) if (row.id == id) return &row;
    return nullptr;
}

inline Instance& insert(U id, Cell at) {
    auto* slot = &live.front();
    for (auto& row : live) {
        if (!row.id) { slot = &row; break; }
        if (row.seen < slot->seen) slot = &row;
    }
    if (slot->id) ++evictions;
    *slot = {};
    slot->id = id;
    slot->seen = at;
    return *slot;
}

inline Pair playerPosition() {
    if (!canPlayer) return {};
    const auto ped = headlights::call(headlights::PLAYER);
    if (ped == Pair{}) return {};
    return headlights::call(COORDS, {ped[0], ped[1], 0});
}

inline double distanceTo(Pair pos, Pair player) {
    if (!headlights::positionValid(pos) || !headlights::positionValid(player)) return -1.;
    const auto p = std::bit_cast<Vector>(pos), q = std::bit_cast<Vector>(player);
    return std::hypot(double(p[0]-q[0]), double(p[1]-q[1]), double(p[2]-q[2]));
}

inline void location(Cell at, const char* label, U id, Pair guid, Pair pos, Pair player) {
    const auto p = std::bit_cast<std::array<float,4>>(pos);
    const bool known = headlights::positionValid(pos);
    const double distance = distanceTo(pos, player);
    line("%llu %s id=%u guid=%016llX:%016llX xyz=%.2f,%.2f,%.2f valid=%d distance=%.1f",
        at, label, id, guid[0], guid[1], p[0], p[1], p[2], int(known), distance);
}

inline void record(const Event& e, Pair player) {
    const auto label = SPECS[e.kind].label;
    if (e.kind == Mission) {
        mission = int(e.value);
        line("%llu MISSION flag=%u", e.at, e.value);
        return;
    }
    if (e.kind == Select) {
        line("%llu SELECT arg0=%u mission=%d", e.at, e.value, mission);
        return;
    }
    if (e.kind == Position) {
        U id{};
        if (e.guid != Pair{} && headlights::positionValid(e.pos)) {
            for (auto& row : live) if (row.id && row.guid == e.guid) {
                row.pos = e.pos;
                row.posAt = row.seen = e.at;
                id = row.id;
            }
        }
        location(e.at, label, id, e.guid, e.pos, player);
        return;
    }
    auto* row = findId(e.id);
    if (e.kind == Begin) {
        line("%llu BEGIN_INSTANCE guid=%016llX:%016llX result=%u hasResult=%d id=%u readId=%d mission=%d",
            e.at, e.guid[0], e.guid[1], e.value, int(e.hasResult), e.id, int(e.readId), mission);
        if (!e.hasResult || e.value == 3 || !e.readId || !e.id) return;
        if (!row) row = &insert(e.id, e.at);
        *row = {e.id, e.guid, {}, e.at};
        needsQuery = true;
        return;
    }
    if (e.kind == State && row && row->hasState && row->state == e.value) return;
    if (e.kind == Init && row && row->initialized) return;
    const Pair guid = row ? row->guid : Pair{};
    line("%llu %s id=%u value=%u mission=%d guid=%016llX:%016llX", e.at, label, e.id, e.value,
        mission, guid[0], guid[1]);
    if (!e.id) return;
    if (e.kind == Destroy) {
        if (row) *row = {};
        forget(e.id);
        return;
    }
    if (e.kind == Outcome) {
        if (!alertsEnabled || (!row && e.value != 12)) return;
        if (!row) row = &insert(e.id, e.at);
        if (row->signal.accept(e.value)) {
            row->queried = false;
            needsQuery = true;
        }
        return;
    }
    if (!row) row = &insert(e.id, e.at);
    row->seen = e.at;
    if (e.kind == Init) { row->initialized = true; row->queried = false; }
    if (e.kind == State) { row->hasState = true; row->state = e.value; }
    if (!row->queried) needsQuery = true;
}

inline void tryAlert(Instance& row, Cell now, Pair player, U type, U outcome) {
    if (type != 2) {
        line("%llu ALERT_SKIP id=%u guidType=%u", now, row.id, type);
        return;
    }
    if (alreadyShown(row.id, row.guid)) {
        row.signal.notified = true;
        return;
    }
    const double distance = distanceTo(row.pos, player);
    if (distance < 0) {
        line("%llu ALERT_SKIP id=%u invalid-position", now, row.id);
        return;
    }
    const int index = bearing(player, row.pos);
    notify(row.id, row.guid, distance, index, now);
    row.signal.notified = true;
    line("%llu ALERT id=%u guid=%016llX:%016llX guidType=2 distance=%.1f direction=%s posAt=%llu mission=%d sequence=12->%u",
        now, row.id, row.guid[0], row.guid[1], distance, index < 0 ? "unknown" : DIRECTIONS[index].en,
        row.posAt, mission, outcome);
}

// 仅在游戏脚本线程查询。先反查 GUID，避免将复用的实例 ID 关联到旧事件。
inline void describe(Instance& row, Cell now, Pair player) {
    row.queried = true;
    row.guidType = 0;
    const U matched = std::exchange(row.signal.matched, 0u);
    const U id = row.id;
    if (!U(headlights::call(VALID, {id})[0])) {
        line("%llu INVALID id=%u", now, id);
        return;
    }
    const Pair guid = headlights::call(GUID_OF, {id});
    if (guid == Pair{} || (row.guid != Pair{} && guid != row.guid)) {
        line("%llu GUID_MISMATCH id=%u actual=%016llX:%016llX", now, id, guid[0], guid[1]);
        return;
    }
    row.guid = guid;
    readItems(row, now);
    const auto type = headlights::call(TYPE, {guid[0], guid[1]});
    row.guidType = U(type[0]);
    const auto name = headlights::call(NAME, {guid[0], guid[1]});
    const auto managed = headlights::call(MANAGED, {id});
    line("%llu META id=%u guid=%016llX:%016llX guidType=%u managed=%u nameHash=%08X mission=%d",
        now, id, guid[0], guid[1], U(type[0]), U(managed[0]), U(name[0]), mission);
    if (canLocate && (!row.posAt || (matched && now > row.posAt + 1000))) {
        const Pair pos = headlights::call(TRANSFORM, {guid[0], guid[1]});
        if (headlights::positionValid(pos)) {
            row.pos = pos;
            row.posAt = now;
            location(now, "TRANSFORM", id, guid, pos, player);
        }
    }
    if (matched) tryAlert(row, now, player, U(type[0]), matched);
}

inline void enrich(Cell now, Pair player) {
    if (!canQuery || !needsQuery) return;
    U budget = 2;
    for (size_t i=0; i<live.size() && budget; ++i) {
        auto& row = live[cursor];
        cursor = (cursor + 1) % live.size();
        if (!row.id || row.queried) continue;
        describe(row, now, player);
        --budget;
    }
    needsQuery = budget == 0;
}

inline void snapshot(Cell now, Pair player) {
    line("%llu USER_MARK #%u mission=%d", now, ++marks, mission);
    location(now, "PLAYER", 0, {}, player, {});
    for (const auto& row : live) if (row.id) {
        line("  observed id=%u seen=%llu init=%d stateKnown=%d state=%u posAt=%llu",
            row.id, row.seen, int(row.initialized), int(row.hasState), row.state, row.posAt);
        location(now, "SNAPSHOT", row.id, row.guid, row.pos, player);
    }
}
}
