#pragma once
#include "tag-state.h"

namespace tagDelta {
using Entity = tagRoster::Entity;
using Sample = tagState::Sample;
constexpr Cell AIM_CAM = 0x46F61F889670BA90, FIRST_PERSON = 0xB4913DED09CECB3A;
constexpr Cell REFRESH_MS = 900, BATCH_MS = 32, RESAMPLE_MS = 500;
constexpr U BUDGET = 8;
constexpr U ROWS_MAX = tagRoster::LIMIT + 2;
constexpr Cell ROTATE_MS = ((ROWS_MAX + BUDGET - 1) / BUDGET) * BATCH_MS;
// 基线有效期必须覆盖“重采阈值 + 满员轮转一圈”，并给低帧率与刷新对齐留余量，
// 否则非准星目标在轮转间隙会被误判为缺少前态。
constexpr Cell MAX_AGE = RESAMPLE_MS + ROTATE_MS + 700;
struct Entry {
    Sample latest{};
    void update(Sample s) {
        latest = s;
    }
    Sample baseline(Cell at) const {
        if (latest.value == tagState::UNKNOWN || !latest.at || latest.at >= at) return {};
        return at - latest.at <= MAX_AGE ? latest : Sample{};
    }
};

struct Cache {
    std::array<Entry, tagRoster::LIMIT + 2> rows{};
    U size{}, cursor{};
    Cell refresh{}, batch{}, sightUntil{}, physicalAt{};
    void clear() {
        size = cursor = 0;
        refresh = batch = sightUntil = physicalAt = 0;
    }
    Entry* find(Entity e) {
        for (U i = 0; i < size; ++i)
            if (rows[i].latest.ped == e) return &rows[i];
        return nullptr;
    }
    void add(Entity e) {
        if (e == Entity{} || size == rows.size() || find(e)) return;
        rows[size] = {};
        rows[size++].latest.ped = e;
    }
};
inline Cache cache{};
inline bool aimCam{}, firstPerson{};
inline Cell cutoff{};

inline void collect(Cell now, Entity center) {
    static Cache next;
    next.clear();
    std::string status;
    const bool ok = tagRoster::nearby(center, status, [](Entity e) { next.add(e); });
    cache.refresh = now + REFRESH_MS;
    if (!ok) return;
    // 保留跨轮次的前态，避免刷新列表的那一帧刚好按键时丢失证据。
    for (U i = 0; i < next.size; ++i) {
        auto& row = next.rows[i];
        if (const auto* old = cache.find(row.latest.ped)) row = *old;
    }
    const U resume = cache.cursor;
    std::copy_n(next.rows.begin(), next.size, cache.rows.begin());
    cache.size = next.size;
    // 刷新不重置游标，否则人数接近上限时排在后面的 NPC 永远轮不到采样。
    cache.cursor = cache.size ? resume % cache.size : 0;
}

inline void track(Cell now, Entity aim, Entity locked, bool scope) {
    const bool aimed = tagRoster::isPed(aim), focused = tagRoster::isPed(locked);
    const Entity target = focused ? locked : aimed ? aim : Entity{};
    if (scope || target != Entity{} || (aimCam && U(headlights::call(AIM_CAM)[0])) ||
        (firstPerson && U(headlights::call(FIRST_PERSON)[0]))) cache.sightUntil = now + 600;
    if (now >= cache.sightUntil) { cache.clear(); return; }
    if (now >= cache.refresh) {
        const auto center = target != Entity{} ? target : headlights::call(headlights::PLAYER);
        if (tagRoster::isPed(center)) collect(now, center);
    }
    // 准星目标优先补样，其他目标分帧查询。
    for (const auto& e : {target, aimed && focused && aim != locked ? aim : Entity{}}) {
        if (e == Entity{}) continue;
        cache.add(e);
        if (auto* row = cache.find(e)) row->update({now, e, tagState::query(e)});
    }
}

inline void tick(Cell now) {
    if (now < cache.batch || now >= cache.sightUntil || !cache.size) return;
    cache.batch = now + BATCH_MS;
    for (U i = 0; i < std::min(cache.size, BUDGET); ++i) {
        auto& row = cache.rows[cache.cursor++];
        if (cache.cursor == cache.size) cache.cursor = 0;
        if (row.latest.at && now - row.latest.at < RESAMPLE_MS) continue;
        const Entity e = row.latest.ped;
        row.update({now, e, tagState::query(e)});
    }
}

inline bool waiting(Cell now) {
    return cache.physicalAt && now - cache.physicalAt <= 200;
}

inline void freeze(Cell now) {
    cutoff = waiting(now) ? cache.physicalAt : now;
}

inline Sample resolve(Cell now, std::string& log) {
    Sample match{};
    U compared{}, changed{};
    for (U i = 0; i < cache.size; ++i) {
        const auto prior = cache.rows[i].baseline(cutoff);
        if (!prior.at) continue;
        const int state = tagState::query(prior.ped);
        if (state == tagState::UNKNOWN) continue;
        ++compared;
        if (state == prior.value) continue;
        ++changed;
        match = prior;
        tagState::record(log, "delta-before", prior);
        tagState::record(log, "delta-after", {now, prior.ped, state});
    }
    log += "delta compared=" + std::to_string(compared) + " changed=" + std::to_string(changed) + "\n";
    // 多个变化可能来自任务事件，不能凭准星猜测。
    return changed == 1 ? match : Sample{};
}
}
