#pragma once
#include <atomic>
#include <array>
#include <bit>
#include <cmath>

namespace rideInput {
constexpr Cell REQUEST_MS = 8000;
using Waypoint = std::array<Cell, 2>;

inline bool timely(Cell now, Cell sent) {
    return sent && now >= sent && now - sent <= REQUEST_MS;
}

inline Cell consume(std::atomic<Cell>& pending, bool resumed) {
    return resumed ? pending.exchange(0) : 0;
}

enum class Outcome { Failed, Unconfirmed, Submitted };

template<class Call>
Outcome submit(Call call, const std::array<Cell, 6>& args, Cell& result) {
    if (!call(0x0E8E47D1u, 0x2698A4u, args.data(), int(args.size()), &result, 1))
        return Outcome::Failed;
    return U(result) == 1 ? Outcome::Submitted : Outcome::Unconfirmed;
}

inline bool validPoint(bool active, Waypoint point) {
    if (!active) return false;
    const auto xyz = std::bit_cast<std::array<float, 4>>(point);
    return (xyz[0] != 0 || xyz[1] != 0) && std::isfinite(xyz[0]) &&
        std::isfinite(xyz[1]) && std::isfinite(xyz[2]);
}

inline bool idle(U request, U status, BYTE state, bool vehicle) {
    return !request && !status && (state == 0 || state == 255) && !vehicle;
}

// 17ca1d94:247d38 传入普通车型 1，0e8e47d1:b0542 对两名主角分别检查最低两位。
inline bool suspended(U character, U mask) {
    return (character == 0x072B3FF4 && (mask & 1u)) ||
           (character == 0xD058819F && (mask & 2u));
}

inline bool wantedRestriction(int level, U mode) {
    return level > 0 && mode != 0 && mode != 2 && mode != 3;
}

inline bool awaitingPickup(U kind, U status, BYTE state, bool vehicle) {
    // 只处理在接驾状态且已分配车辆的订单。车内行程与下车阶段走原版操作。
    return (kind == 1 || kind == 2) && (status == 2 || status == 4) && state == 1 && vehicle;
}

// 17ca1d94:031539。接收对象、四槽目的地结构、普通车型。第四个向量分量清零。
inline std::array<Cell, 6> orderArgs(Cell object, Waypoint point) {
    return {object, 1, 0, point[0], Cell(U(point[1])), 1};
}

// 复用冥想的一秒长按。改点、取消、设备切换后要松手再按。
struct MapHold {
    Cell pin{};
    meditation::HoldInput input{};
    bool update(Cell now, Cell current, meditation::Device source, bool key, bool pad, bool cancel) {
        if (!current || current!=pin || cancel || (key && pad)) input = {};
        pin = current;
        return current && !cancel && !(key && pad) && input.update(now,source,key || pad);
    }
};
}
