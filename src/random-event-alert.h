#pragma once
#include "random-event-watch.h"
#include <numbers>
#include <utility>

namespace randomProbe {
inline bool alertsEnabled{};
struct Signal {
    bool armed{}, notified{};
    U matched{};
    // 只看同一实例相邻的结果码，其他实例和普通状态更新不打断序列。
    bool accept(U value) {
        if (notified || matched) return false;
        // 追车样本直接从 12 进入 13，单独的 13 或收尾的 14 不触发。
        matched = armed && (value == 1 || value == 13) ? value : 0;
        armed = value == 12;
        return matched;
    }
};

// 暂停后采集快照会重建，已提示的实例仍按 ID 和完整 GUID 去重。
struct AlertKey { U id{}; Pair guid{}; };
inline std::array<AlertKey,256> notified{};
inline size_t nextKey{};
inline bool alreadyShown(U id, Pair guid) {
    for (const auto& key : notified)
        if (key.id == id && key.guid == guid) return true;
    return false;
}
inline void forget(U id) {
    for (auto& key : notified) if (key.id == id) key = {};
}

using Vector = lightStage::Vector;
constexpr ui::Label DIRECTIONS[]{
    {"前方","ahead"}, {"右前方","ahead right"}, {"右侧","right"}, {"右后方","behind right"},
    {"后方","behind"}, {"左后方","behind left"}, {"左侧","left"}, {"左前方","ahead left"},
    {"身边","nearby"}, {"上方","above"}, {"下方","below"}
};
inline int direction(Vector origin, Vector forward, Vector delta) {
    if (std::hypot(delta[0], delta[1]) < 1.f)
        return std::abs(delta[2]) < 1.f ? 8 : delta[2] > 0 ? 9 : 10;
    const double x = forward[0]-origin[0], y = forward[1]-origin[1];
    if (!std::isfinite(x) || !std::isfinite(y) || x*x+y*y < 0.01) return -1;
    const double right = y*delta[0]-x*delta[1], ahead = x*delta[0]+y*delta[1];
    return (int(std::round(std::atan2(right, ahead)*4/std::numbers::pi)) + 8) % 8;
}

// 仅命中候选时读取玩家局部前向。沿用补光已验证的实体偏移接口。
inline int bearing(Pair player, Pair pos) {
    if (!nativeExists(headlights::OFFSET)) return -1;
    const Pair ped = headlights::call(headlights::PLAYER);
    if (ped == Pair{}) return -1;
    const auto origin = headlights::offsetAt(ped, 0, 0);
    const auto forward = headlights::offsetAt(ped, 8, 0);
    if (!headlights::positionValid(std::bit_cast<Pair>(origin)) ||
        !headlights::positionValid(std::bit_cast<Pair>(forward))) return -1;
    const auto p = std::bit_cast<Vector>(pos), q = std::bit_cast<Vector>(player);
    return direction(origin, forward, {p[0]-q[0], p[1]-q[1], p[2]-q[2], 0});
}

inline char banner[192]{};
inline Cell bannerUntil{};
inline void notify(U id, Pair guid, double distance, int index, Cell now) {
    const auto suffix = index < 0 ? "" : DIRECTIONS[index].get();
    std::snprintf(banner, sizeof banner, ui::text("疑似随机事件 · %.0f 米%s%s", "Possible encounter · %.0f m%s%s"),
        distance, index < 0 ? "" : " · ", suffix);
    bannerUntil = now + 6000;
    showNotification(banner);
    notified[nextKey] = {id, guid};
    nextKey = (nextKey + 1) % notified.size();
}
}
