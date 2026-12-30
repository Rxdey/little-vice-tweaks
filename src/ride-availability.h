#pragma once

namespace availability {
enum class Reason { Available, Wanted, Restricted, Suspended, Busy };
constexpr Cell WANTED = 0xF6740262543ACD06, MODE = 0x336FF3B161B9577A;
constexpr Cell INDEX = 0x26A8372BB81C7A4F, CHARACTER = 0x6BB683FC651CCE47;
Cell observeUntil{}, nextPoll{};

Reason check(const orderProbe::Snapshot* state) {
    // 与订单脚本 2698cf 的条件一致，部分通缉模式仍允许使用服务。
    const auto ped = headlights::call(headlights::PLAYER);
    if (!ped[0] && !ped[1]) return Reason::Restricted;
    const int level = int(headlights::call(WANTED,{ped[0],ped[1]})[0]);
    const U mode = level > 0 ? U(headlights::call(MODE,{ped[0],ped[1],0,0})[0]) : 0;
    if (rideInput::wantedRestriction(level,mode)) return Reason::Wanted;
    if (!state) return Reason::Available;

    Cell profile{};
    U mask{};
    const Cell service = orderProbe::object + orderProbe::HEADER;
    const bool known = meditation::copyField(service + 0x100,profile) && orderProbe::pointer(profile) &&
        meditation::copyField(profile + orderProbe::HEADER + 0x20,mask);
    const U character = U(headlights::call(CHARACTER,{headlights::call(INDEX)[0]})[0]);
    if (known && rideInput::suspended(character,mask)) return Reason::Suspended;
    if (state->flags & 3u) return Reason::Restricted;
    // 原生入口会在限制解除时把状态 1 刷回 0，不能永久沿用旧的禁用值。
    if (rideInput::idle(state->request,state->status==1 ? 0 : state->status,state->state,state->vehicle))
        return Reason::Available;
    if (state->state==1 && (state->kind==1 || state->kind==2) &&
        (state->status==2 || state->status==4)) return Reason::Available;
    return Reason::Busy;
}

void poll(Cell now) {
    if (now < nextPoll) return;
    const bool observing = now < observeUntil;
    nextPoll = now + (observing ? 150 : 500);
    orderProbe::Snapshot state{};
    const bool valid = orderProbe::valid(orderProbe::object,state);
    const Reason reason = check(valid ? &state : nullptr);
    pauseMonitor::blocked = reason != Reason::Available;
}
}
