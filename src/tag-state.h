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

inline Sample last{}, before{};
inline Entity anchor{};
inline tagRoster::Snapshot roster{};
inline Cell trigger{};
inline bool ready{};

inline void reset() {
    last = before = {};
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

inline const char* change(int from, int to) {
    if (from == UNKNOWN || to == UNKNOWN) return "unknown";
    if (from == to) return "unchanged";
    return to ? "0->1" : "1->0";
}

inline void record(std::string& log, const char* phase, const Sample& sample) {
    char line[180]{};
    std::snprintf(line, sizeof line, "%llu tag-state %s trigger=%llu ped=%016llX:%016llX tagged=%d\n",
        sample.at, phase, trigger, sample.ped[0], sample.ped[1], sample.value);
    log += line;
}

// 只复查此次按键时已经筛出的对象，转移准星或出现增援均不改变名单。
inline void members(Cell now, const char* phase, std::string& log) {
    for (U i = 0; i < roster.count; ++i) {
        const Entity e = roster.others[i];
        record(log, phase, {now, e, query(e)});
    }
}

inline void sample(Cell now, Entity target, bool pressed, bool after, bool end, std::string& log) {
    if (!ready) return;
    const Sample current{now, target, query(target)};
    if (pressed) {
        if (trigger) log += "tag-window interrupted=next-input\n";
        trigger = now;
        anchor = target;
        before = last.ped == target && last.at < now && now - last.at <= 250
            ? last : Sample{now, target, UNKNOWN};
        record(log, "before", before);
        record(log, "down", current);
        members(now, "candidate-down", log);
    } else if (trigger && (after || end)) {
        const Sample fixed{now, anchor, anchor == target ? current.value : query(anchor)};
        record(log, end ? "end" : "after", fixed);
        if (end) {
            members(now, "candidate-end", log);
            log += "tag-window trigger=" + std::to_string(trigger) + " change=" + change(before.value, fixed.value) + "\n";
            trigger = 0;
            roster.count = 0;
        }
    }
    last = current;
}
}
