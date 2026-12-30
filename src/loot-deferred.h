
inline thread_local Cell routingTx{};
#pragma once
// 仅在 transactions 内使用。原版 2ED9060 读取描述的值字段和子项数组。
// 跨帧只保存值，脚本对象、临时描述、事务及子项指针均不进入队列。
constexpr Cell CREATE_NATIVE=0x63DA4F4BDF9233AA;
constexpr U JEWEL_REASON=0xc53cd33b;
struct Descriptor {
    Cell table{},value{};
    U reason{},flags{};
    Cell target{};
    U capacity{},count{};
    Cell children{};
};
static_assert(sizeof(Descriptor)==0x30 && offsetof(Descriptor,children)==0x28);
struct SavedOp {
    Cell value{},target{};
    U flags{},count{},children[MAX_ITEMS]{};
};
struct Deferred {
    U inv{},reason{},mode{},count{},sent{};
    Cell started{},retryAt{};
    U failures{},inventoryMisses{};
    SavedOp ops[MAX_ITEMS]{};
};
inline thread_local Deferred* collecting{};
inline bool saveOp(Deferred& batchData,Cell address) {
    Descriptor source{};
    if (batchData.count>=MAX_ITEMS || !peek(address,&source,sizeof source) ||
        source.reason!=JEWEL_REASON || source.count>MAX_ITEMS || source.count>source.capacity)
        return false;
    auto& dest=batchData.ops[batchData.count];
    if (source.count && !peek(source.children,dest.children,source.count*sizeof(U))) return false;
    dest.value=source.value;
    dest.target=source.target;
    dest.flags=source.flags;
    dest.count=source.count;
    ++batchData.count;
    return true;
}
// 入队由原版库存锁串行化，消费仅在脚本 tick。提交期间不持有队列锁。
constexpr U QUEUE_SIZE=4;
inline Deferred queue[QUEUE_SIZE]{};
inline std::atomic<U> produced{},consumed{};
inline bool enqueue(const Deferred& batchData) {
    const U next=produced.load();
    if (next-consumed.load()>=QUEUE_SIZE) return false;
    queue[next%QUEUE_SIZE]=batchData;
    produced=next+1;
    return true;
}
inline void reportPending() {
    const U remaining=produced.load()-consumed.load();
    if (remaining) line("%llu ASYNC unload pending=%u",GetTickCount64(),remaining);
}
inline bool idlePool() {
    const Cell pool=peekOr<Cell>(caseLink::base+POOL_POINTER);
    return pool && peekOr<U>(pool+8)==0x1f0 && peekOr<U>(pool+0xc)>=BATCH_SIZE &&
        peekOr<U>(pool+0x10,~0u)==0 && peekOr<U>(pool+0x20,~0u)<peekOr<U>(pool+0xc);
}
