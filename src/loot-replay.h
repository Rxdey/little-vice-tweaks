#pragma once
// 只在脚本线程发起原版创建 native。回调借用其库存锁，创建、追加和提交均在同一次调用内。
struct Replay {
    Deferred* job{};
    U amount{},error{};
    bool called{},submitted{},cancelled{};
    Cell result{};
};
inline thread_local Replay* replay{};
inline void fill(Replay& attempt,U slot) {
    attempt.called=true;
    auto& job=*attempt.job;
    if (slot>=SLOT_COUNT) { attempt.error=ERROR_BUSY; return; }
    const Cell tx=slotTx(slot);
    if (!tx || peekOr<Cell>(tx)!=caseLink::base+BATCH_TABLE ||
        peekOr<U>(tx+0x16c,~0u) || !idlePool()) {
        attempt.cancelled=BYTE(originalCancel(slot))!=0;
        attempt.error=ERROR_NOT_READY;
        return;
    }
    for (U i=0;i<attempt.amount;++i) {
        auto& op=job.ops[job.sent+i];
        Descriptor desc{caseLink::base+0x655d180,op.value,job.reason,op.flags,op.target,
            op.count,op.count,op.count ? Cell(op.children) : 0};
        if (!BYTE(originalTxAdd(tx,Cell(&desc),4)) || peekOr<U>(tx+0x16c)!=i+1) {
            attempt.cancelled=BYTE(originalCancel(slot))!=0;
            attempt.error=ERROR_INVALID_DATA;
            return;
        }
    }
    // 一旦交给游戏就不再重试，避免回执不明确时重复入包。
    attempt.submitted=true;
    attempt.result=submit(slot);
    if (U(attempt.result)==~0u) attempt.error=ERROR_WRITE_FAULT;
}
inline bool sameInventory(U inv) {
    const auto ped=headlights::call(headlights::PLAYER);
    return ped[0] && U(headlights::call(bags::INVENTORY,{ped[0],ped[1]})[0])==inv;
}
inline void advance(Cell now) {
    const U index=consumed.load();
    if (index==produced.load()) return;
    auto& job=queue[index%QUEUE_SIZE];
    if (now<=job.started || now<job.retryAt) return;
    // 等待对象池回收不消耗重试次数，暂停或低帧率期间也不会丢弃尾批。
    if (!idlePool()) { job.retryAt=now+16; return; }
    if (!sameInventory(job.inv)) {
        job.retryAt=now+100;
        if (++job.inventoryMisses<30) return;
        line("Inventory changed inv=%u remaining=%u",job.inv,job.count-job.sent);
        showNotification(ui::text("背包已切换，分批拾取中断","Inventory changed. Loot batch stopped."));
        consumed=index+1;
        return;
    }
    job.inventoryMisses=0;
    Replay attempt{&job,std::min(BATCH_SIZE,job.count-job.sent)};
    replay=&attempt;
    headlights::call(CREATE_NATIVE,{job.inv,job.reason,job.mode});
    replay=nullptr;
    if (!attempt.called || attempt.error) {
        if (!attempt.submitted && (attempt.error==ERROR_BUSY || attempt.cancelled) &&
            ++job.failures<=3) {
            job.retryAt=now+100;
            line("Retry batch attempt=%u error=%u remaining=%u",job.failures,attempt.error,job.count-job.sent);
            return;
        }
        line("Deferred submit failed count=%u result=%08X error=%u",attempt.amount,U(attempt.result),attempt.error);
        showNotification(ui::text("分批拾取失败，请检查日志","Loot batch failed"));
        consumed=index+1;
        return;
    }
    job.failures=0;
    job.sent+=attempt.amount;
    if (job.sent==job.count) consumed=index+1;
}
