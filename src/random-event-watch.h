#pragma once
#include <array>
#include <atomic>

namespace randomProbe {
using Pair = headlights::Pair;
enum Kind : U { Select, Begin, Init, State, Position, Outcome, Destroy, Mission,
    BindThread, SonarPoint, SonarEntity, Count };
struct Spec { Cell hash; const char* label; int argc; };
// 1.0.2.1 VISE 接口表，参数数量按脚本 VM 槽计。
constexpr Spec SPECS[]{
    {0xDA34BB10F77B476C, "SELECT", 3},
    {0x03029916C19AE4B1, "BEGIN_INSTANCE", 6},
    {0x9EBFC4FFDE6EFF9F, "INIT", 1},
    {0xDC187D6CAD049810, "STATE", 2},
    {0x2018D503E01EC7B9, "POSITION", 4},
    {0xB485741871C710D6, "OUTCOME", 2},
    {0x527947B6825C609A, "DESTROY", 1},
    {0x37A6A63FE57FA549, "MISSION", 1},
    {0x2387008DF9672C78, "THREAD_BIND", 4},
    {0xC3203F118D22BCD0, "SONAR_POINT", 4},
    {0x5A3B2836F385DD76, "SONAR_ENTITY", 4}
};
static_assert(std::size(SPECS) == Count);

struct Event {
    Cell at{};
    Kind kind{};
    U id{}, value{};
    Pair guid{}, pos{};
    bool hasResult{}, readId{};
};
struct Stats {
    std::array<Cell, Count> calls{};
    U malformed{}, dropped{}, limited{};
};
inline std::atomic_bool active{}, toggle{}, mark{};
inline SRWLOCK lock = SRWLOCK_INIT;
inline Stats stats{};
inline std::array<Event, 512> queue{};
inline size_t used{};
struct Stamp { Pair guid{}; Cell at{}; };
inline std::array<Stamp, 256> stamps{};
inline std::array<Event, 128> sonarStamps{};

// 同来源、同类型的波纹每秒最多保留一次，不与实例位置共用限频槽。
inline bool sonarRepeated(const Event& e) {
    auto& last = sonarStamps[(e.pos[0] ^ (e.pos[0] >> 32) ^ e.pos[1] ^ e.value) % sonarStamps.size()];
    if (last.kind == e.kind && last.value == e.value && last.pos == e.pos && e.at - last.at < 1000)
        return true;
    last = e;
    return false;
}

// 按完整 GUID 限频。哈希碰撞只会放行额外样本，不会把两个事件合并。
inline bool tooSoon(const Event& event) {
    const auto [lo, hi] = event.guid;
    auto& slot = stamps[(lo ^ hi ^ (lo >> 32) ^ (hi >> 32)) % stamps.size()];
    if (slot.at && slot.guid == event.guid && event.at - slot.at < 1000) return true;
    slot = {event.guid, event.at};
    return false;
}

inline void observe(Cell hash, const Cell* args, int argc, const Cell* result) {
    if (!active.load(std::memory_order_relaxed)) return;
    U i{};
    while (i < Count && SPECS[i].hash != hash) ++i;
    if (i == Count) return;
    const bool valid = args && argc == SPECS[i].argc;
    Event e{GetTickCount64(), Kind(i)};
    if (valid) {
        if (i == Begin || i == Position) e.guid = {args[0], args[1]};
        if (i == Begin) {
            // 输出地址只在回调期间读取，不跨帧保存。返回码 3 的分支没有有效实例。
            e.hasResult = result != nullptr;
            if (result) e.value = U(result[0]);
            if (result && e.value != 3 && args[2])
                e.readId = memRead(reinterpret_cast<const void*>(args[2]), &e.id, sizeof e.id) != FALSE;
        } else if (i == Position) e.pos = {args[2], args[3]};
        else if (i == BindThread) {
            e.id = U(args[0]);
            e.guid = {args[1], args[2]};
            e.value = U(args[3]);
        } else if (i == SonarPoint || i == SonarEntity) {
            // 坐标向量和实体句柄都占两个 VM 槽，末槽为附加参数。
            e.value = U(args[0]);
            e.pos = {args[1], args[2]};
            e.id = U(args[3]);
        } else if (i == Mission || i == Select) e.value = U(args[0]);
        else {
            e.id = U(args[0]);
            if (i == State || i == Outcome) e.value = U(args[1]);
        }
    }
    // 工作线程不调用游戏 native、不分配字符串、不写磁盘。
    AcquireSRWLockExclusive(&lock);
    if (active.load(std::memory_order_relaxed)) {
        ++stats.calls[i];
        if (!valid) ++stats.malformed;
        else if (i == Position && tooSoon(e)) ++stats.limited;
        else if ((i == SonarPoint || i == SonarEntity) && sonarRepeated(e)) ++stats.limited;
        else if (used == queue.size() || ((i == Position || i >= BindThread) && used >= queue.size() - 64)) ++stats.dropped;
        else queue[used++] = e;
    }
    ReleaseSRWLockExclusive(&lock);
}

inline size_t take(Event* batch, Stats& totals) {
    AcquireSRWLockExclusive(&lock);
    const auto n = used;
    std::copy_n(queue.begin(), n, batch);
    used = 0;
    totals = stats;
    ReleaseSRWLockExclusive(&lock);
    return n;
}
}
