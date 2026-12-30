#pragma once
// 包含于 lootProbe::transactions。只在库存 native 持有的原版锁内操作槽位。
inline Three originalCreate{};
inline Two originalRoute{};
inline One originalCancel{};
struct Split {
    Cell first{},deadline{};
    U expected{},added{},slot{},firstLimit{};
    Deferred job{};
};
inline Split split{};
inline Cell slotTx(U slot) {
    return slot<SLOT_COUNT ? peekOr<Cell>(caseLink::base+SLOTS+Cell(slot)*16+8) : 0;
}
#include "loot-replay.h"
inline bool owns(U slot,Cell tx) {
    return tx && slotTx(slot)==tx && peekOr<Cell>(tx)==caseLink::base+BATCH_TABLE &&
        peekOr<U>(caseLink::base+SLOTS+Cell(slot)*16)==split.job.inv;
}
inline void splitEvent(U error) {
    if (error) line("Split error=%u added=%u expected=%u deferred=%u",error,split.added,split.expected,split.job.count);
}
inline Cell createFor(Cell caller,Cell inv,Cell reason,Cell txMode) {
    const Cell slot=originalCreate(inv,reason,txMode);
    if (replay && !replay->called && U(inv)==replay->job->inv && U(reason)==JEWEL_REASON) {
        fill(*replay,U(slot));
        return slot;
    }
    const U index=U(slot);
    if (!active || !splitCandidate.load() || caller!=0x3e89ccf || index>=SLOT_COUNT ||
        U(reason)!=JEWEL_REASON || U(txMode)!=~0u || U(inv)!=bags::inventory.load()) return slot;
    const Cell tx=slotTx(index);
    if (!tx || peekOr<Cell>(tx)!=caseLink::base+BATCH_TABLE) return slot;
    const Cell now=GetTickCount64();
    if (split.first && now>split.deadline) {
        splitEvent(ERROR_TIMEOUT);
        split={};
    }
    if (split.first) return slot;
    const Cell stamp=splitCandidate.exchange(0);
    const U n=U(stamp&255);
    if (stamp && now-(stamp>>8)<1200 && n>BATCH_SIZE && n<=SAFE_LIMIT) {
        split.first=tx;
        split.deadline=now+1500;
        split.expected=n;
        // 共享池可能已有其他操作占位，首批按实际空槽缩小，剩余项沿用尾批队列。
        split.firstLimit=BATCH_SIZE;
        const Cell pool=peekOr<Cell>(caseLink::base+POOL_POINTER);
        if (pool && peekOr<U>(pool+8)==0x1f0) {
            const U capacity=peekOr<U>(pool+0xc), used=peekOr<U>(pool+0x10,~0u);
            if (capacity>used) split.firstLimit=std::min(BATCH_SIZE,capacity-used);
        }
        split.slot=index;
        split.job.inv=U(inv);
        split.job.reason=U(reason);
        split.job.mode=U(txMode);
    }
    return slot;
}
inline Cell create(Cell inv,Cell reason,Cell txMode) {
    return createFor(Cell(_ReturnAddress())-caseLink::base,inv,reason,txMode);
}
// 同一动作仅接受原版已识别的展柜入包调用，其他库存操作照常执行。
inline Cell routeFor(Cell caller,Cell slot,Cell item) {
    if (caller!=0x3e89ae8 || !split.first || U(slot)!=split.slot || !owns(split.slot,split.first))
        return originalRoute(slot,item);
    if (!active || GetTickCount64()>split.deadline || split.added>=split.expected ||
        peekOr<U>(split.first+0x16c,~0u)!=std::min(split.added,split.firstLimit)) {
        splitEvent(ERROR_NOT_READY);
        return originalRoute(slot,item);
    }
    const bool tail=split.added>=split.firstLimit;
    const U saved=split.job.count;
    jewelryAdded=false;
    routingTx=split.first;
    if (tail) collecting=&split.job;
    const Cell result=originalRoute(slot,item);
    collecting=nullptr;
    routingTx=0;
    if (tail ? split.job.count==saved : (U(result)!=split.added || !jewelryAdded)) {
        splitEvent(ERROR_INVALID_DATA);
        return result;
    }
    return split.added++;
}
inline Cell route(Cell slot,Cell item) {
    return routeFor(Cell(_ReturnAddress())-caseLink::base,slot,item);
}
inline Cell commit(Cell slot) {
    if (!split.first || U(slot)!=split.slot || !owns(split.slot,split.first))
        return originalCommit(slot);
    const Cell result=submit(slot);
    U error=split.added==split.expected ? 0 : ERROR_INVALID_DATA;
    split.job.started=GetTickCount64();
    shop::refreshAfter=split.job.started+100;
    if (U(result)==~0u) error=ERROR_WRITE_FAULT;
    else if (split.job.count && !enqueue(split.job)) error=ERROR_BUFFER_OVERFLOW;
    splitEvent(error);
    split={};
    return result;
}
inline Cell cancel(Cell slot) {
    if (split.first && U(slot)==split.slot && owns(split.slot,split.first)) split={};
    return originalCancel(slot);
}
