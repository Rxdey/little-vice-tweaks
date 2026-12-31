#pragma once
#include "random-event-hud.h"

namespace randomProbe {
inline std::atomic_bool preview{};
constexpr double PREVIEW_RADIUS = 1000.;
constexpr size_t PREVIEW_LIMIT = hud::LIMIT, VERIFY_LIMIT = 8;

inline double previewRadius() { return double(settings::current.eventRadius); }
inline size_t previewCount() {
    return size_t(std::clamp(settings::current.eventCount, settings::MIN_EVENT_COUNT, settings::MAX_EVENT_COUNT));
}
struct Candidate {
    const Instance* row{};
    double distance{};
};
using Candidates = std::array<Candidate, PREVIEW_LIMIT>;

// 只在按键时筛选现有缓存。保留尚未进入状态 1 的实例，方便提前前往。
inline size_t nearest(Pair player, Candidates& result, double radius = PREVIEW_RADIUS, size_t want = PREVIEW_LIMIT) {
    std::array<Candidate, live.size()> sorted{};
    size_t count{};
    for (const auto& row : live) {
        if (!row.id || row.guidType != 2 || row.guid == Pair{} || row.signal.notified) continue;
        const double distance = distanceTo(row.pos, player);
        if (distance >= 0 && distance <= radius) sorted[count++] = {&row, distance};
    }
    const size_t limit = std::min(count, VERIFY_LIMIT);
    std::partial_sort(sorted.begin(), sorted.begin()+limit, sorted.begin()+count,
        [](const Candidate& a, const Candidate& b) {
            return a.distance == b.distance ? a.row->id < b.row->id : a.distance < b.distance;
        });
    // 限制复查次数，排除已销毁、ID 被复用以及重复的 GUID。
    const size_t cap = std::min({want, result.size()});
    size_t shown{};
    for (size_t i=0; i<limit && shown<cap; ++i) {
        const auto& row = *sorted[i].row;
        if (alreadyShown(row.id, row.guid)) continue;
        if (std::any_of(result.begin(), result.begin()+shown,
            [&](const Candidate& c) { return c.row->guid == row.guid; })) continue;
        if (!U(headlights::call(VALID, {row.id})[0]) || headlights::call(GUID_OF, {row.id}) != row.guid) continue;
        result[shown++] = sorted[i];
    }
    return shown;
}

inline void showCandidates(Cell now, Pair player) {
    if (hud::expires) {
        hud::clear();
        showNotification(ui::text("已清除候选标记","Candidate pins cleared"));
        return;
    }
    if (!canQuery || !headlights::positionValid(player)) {
        showNotification(ui::text("暂时无法查询候选事件","Candidate lookup unavailable"));
        return;
    }
    Candidates candidates{};
    const double radius = previewRadius();
    const auto count = nearest(player, candidates, radius, previewCount());
    if (!count) {
        showNotification(ui::text("检索范围内暂无可定位的候选事件","No known candidates in range"));
        return;
    }
    hud::expires = now + hud::LIFETIME;
    hud::nextRead = now + 200;
    hud::projection = nativeExists(hud::PROJECT) != FALSE;
    for (size_t i=0; i<count; ++i) {
        const auto& [row, distance] = candidates[i];
        const int index = bearing(player, row->pos);
        hud::pins[i] = {row,row->id,row->guid,row->pos,distance,index};
    }
    char tip[128]{};
    if (settings::current.eventKey)
        std::snprintf(tip, sizeof tip, ui::text("候选标记显示 3 分钟 · %s 清除", "Candidate pins for 3 minutes · %s clear"),
            settings::label(settings::current.eventKey).c_str());
    else
        std::snprintf(tip, sizeof tip, "%s", ui::text("候选标记显示 3 分钟", "Candidate pins for 3 minutes"));
    showNotification(tip);
}
}
