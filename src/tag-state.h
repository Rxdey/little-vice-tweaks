#pragma once
#include "tag-roster.h"

namespace tagState {
using Entity = tagRoster::Entity;
constexpr Cell QUERY = 0xFB7F68BFFB948678;
constexpr int UNKNOWN = -1;

struct Sample {
    Cell at{};
    Entity ped{};
    int value{UNKNOWN};
};

inline Sample before{};
inline Entity anchor{};
inline tagRoster::Snapshot roster{};
inline Cell trigger{};
inline bool ready{};

inline void reset() {
    before = {};
    anchor = {};
    trigger = 0;
    roster.count = 0;
}

// 1.0.2.1 的查询接口读取完整实体双槽。失败不能当成未标记。
inline int query(Entity e) {
    if (!ready || !tagRoster::isPed(e)) return UNKNOWN;
    nativeInit(QUERY);
    nativePush64(e[0]);
    nativePush64(e[1]);
    const auto* result = nativeCall();
    if (!result || U(result[0]) > 1) {
        logLine("[TagProbe] invalid tag state result");
        return UNKNOWN;
    }
    return int(U(result[0]));
}

}
