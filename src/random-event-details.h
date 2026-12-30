#pragma once
#include "random-event-record.h"

namespace randomProbe {
constexpr Cell FLAGS = 0xC2FB115B1654CE7E, ITEM_HASH = 0x15A1B2441A62C3A7,
    DATABASE_KEY = 0xD5EB6B16E95E5493, THREAD_ACTIVE = 0x27059BE8B91651C9,
    THREAD_GUID = 0x6FBAC3921B05138F, THREAD_NAME = 0xCA4D7C2F8DB34762,
    ENTITY_EXISTS = 0xD1F0E9882BD42914;
inline bool hasFlags{}, hasHash{}, hasKey{}, hasActive{}, hasGuid{}, hasName{}, hasEntity{};

inline void initDetails() {
    hasFlags = nativeExists(FLAGS) != FALSE;
    hasHash = nativeExists(ITEM_HASH) != FALSE;
    hasKey = nativeExists(DATABASE_KEY) != FALSE;
    hasActive = nativeExists(THREAD_ACTIVE) != FALSE;
    hasGuid = nativeExists(THREAD_GUID) != FALSE;
    hasName = nativeExists(THREAD_NAME) != FALSE;
    hasEntity = nativeExists(ENTITY_EXISTS) && nativeExists(COORDS);
    line("  flags=%d itemHash=%d databaseKey=%d threadActive=%d threadGuid=%d threadName=%d entityCoords=%d",
        hasFlags, hasHash, hasKey, hasActive, hasGuid, hasName, hasEntity);
}

// 复用已有的有效性及 GUID 校验，每个实例只在首次成功反查时读取。
inline void readItems(Instance& row, Cell now) {
    if (row.itemsRead) return;
    row.itemsRead = true;
    const auto [lo, hi] = row.guid;
    const U flags = hasFlags ? U(headlights::call(FLAGS, {lo, hi})[0]) : 0;
    const U hash = hasHash ? U(headlights::call(ITEM_HASH, {row.id})[0]) : 0;
    const U key = hasKey ? U(headlights::call(DATABASE_KEY, {row.id})[0]) : 0;
    line("%llu ITEMS id=%u guid=%016llX:%016llX contentFlags=%08X itemHash=%08X databaseKey=%08X",
        now, row.id, lo, hi, flags, hash, key);
}

// 先记录原始绑定，再限量反查。线程 GUID 和实例 GUID 是否相同留给日志验证。
inline void binding(const Event& e, U& budget) {
    line("%llu THREAD_BIND thread=%u guid=%016llX:%016llX arg3=%08X mission=%d",
        e.at, e.id, e.guid[0], e.guid[1], e.value, mission);
    if (!budget || !hasActive || !e.id || e.id == UINT32_MAX) return;
    --budget;
    const bool running = U(headlights::call(THREAD_ACTIVE, {e.id, 0})[0]) != 0;
    const Pair guid = running && hasGuid ? headlights::call(THREAD_GUID, {e.id}) : Pair{};
    // 两份接口表对返回类型描述不同，只记数值，不解引用或当作已确认的程序 ID。
    const Cell raw = running && hasName ? headlights::call(THREAD_NAME, {e.id})[0] : 0;
    line("%llu THREAD_CHECK thread=%u active=%d threadGuid=%016llX:%016llX match=%d nameRaw=%016llX",
        e.at, e.id, running, guid[0], guid[1], guid != Pair{} && guid == e.guid, raw);
}

inline void sonar(const Event& e, Pair player, U& budget) {
    const bool entity = e.kind == SonarEntity;
    const Pair handle = entity ? e.pos : Pair{};
    Pair pos = entity ? Pair{} : e.pos;
    if (entity && budget && hasEntity && handle != Pair{}) {
        --budget;
        if (U(headlights::call(ENTITY_EXISTS, {handle[0], handle[1]})[0]))
            pos = headlights::call(COORDS, {handle[0], handle[1], 0});
    }
    const auto xyz = std::bit_cast<Vector>(pos);
    line("%llu %s typeHash=%08X entity=%016llX:%016llX arg3=%08X xyz=%.2f,%.2f,%.2f distance=%.1f mission=%d",
        e.at, SPECS[e.kind].label, e.value, handle[0], handle[1], e.id,
        xyz[0], xyz[1], xyz[2], distanceTo(pos, player), mission);
}
}
