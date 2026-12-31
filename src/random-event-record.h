#pragma once
#include "random-event-alert.h"

namespace randomProbe {
constexpr Cell VALID = 0x7C9005E835A5EA6D, GUID_OF = 0xCF9E785D13044A44,
    TYPE = 0x5EDFE108B19BE3E9, TRANSFORM = 0x80FEFC7717285E68, COORDS = 0x6C660BB25792A0F9;
inline bool canQuery{}, canLocate{}, canPlayer{};
inline int mission = -1;
struct Instance {
    U id{};
    Pair guid{}, pos{};
    Cell seen{}, posAt{};
    U state{};
    bool hasState{}, initialized{}, queried{};
    Signal signal{};
    U guidType{};
};
inline std::array<Instance, 256> live{};
inline size_t cursor{};
inline bool needsQuery{};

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

// 只记录类型 2 实例的生命周期和提醒信号；其余实例仅做最小分类。
inline void record(const Event& e) {
    if (e.kind == Mission) {
        mission = int(e.value);
        return;
    }
    if (e.kind == Position) {
        if (e.guid != Pair{} && headlights::positionValid(e.pos)) {
            for (auto& row : live) if (row.id && row.guid == e.guid) {
                row.pos = e.pos;
                row.posAt = row.seen = e.at;
            }
        }
        return;
    }
    auto* row = findId(e.id);
    if (e.kind == Begin) {
        if (!e.hasResult || e.value == 3 || !e.readId || !e.id) return;
        if (!row) row = &insert(e.id, e.at);
        *row = {e.id, e.guid, {}, e.at};
        needsQuery = true;
        return;
    }
    if (e.kind == State && row && row->hasState && row->state == e.value) return;
    if (e.kind == Init && row && row->initialized) return;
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

inline void tryAlert(Instance& row, Cell now, Pair player, U type) {
    if (type != 2) return;
    if (alreadyShown(row.id, row.guid)) {
        row.signal.notified = true;
        return;
    }
    const double distance = distanceTo(row.pos, player);
    if (distance < 0) return;
    notify(row.id, row.guid, distance, bearing(player, row.pos), now);
    row.signal.notified = true;
}

// 仅在游戏脚本线程查询。先反查 GUID，避免将复用的实例 ID 关联到旧事件。
inline void describe(Instance& row, Cell now, Pair player) {
    row.queried = true;
    row.guidType = 0;
    const U matched = std::exchange(row.signal.matched, 0u);
    const U id = row.id;
    if (!U(headlights::call(VALID, {id})[0])) return;
    const Pair guid = headlights::call(GUID_OF, {id});
    if (guid == Pair{} || (row.guid != Pair{} && guid != row.guid)) return;
    row.guid = guid;
    row.guidType = U(headlights::call(TYPE, {guid[0], guid[1]})[0]);
    if (row.guidType != 2) return;
    if (canLocate && (!row.posAt || (matched && now > row.posAt + 1000))) {
        const Pair pos = headlights::call(TRANSFORM, {guid[0], guid[1]});
        if (headlights::positionValid(pos)) {
            row.pos = pos;
            row.posAt = now;
        }
    }
    if (matched && settings::current.eventNotify) tryAlert(row, now, player, row.guidType);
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
}
