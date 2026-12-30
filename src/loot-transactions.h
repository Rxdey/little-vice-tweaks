#pragma once
namespace lootProbe::transactions {
using One=Cell(*)(Cell);
inline One originalCommit{};
inline Three originalTxAdd{};
inline bool peek(Cell address,void* out,size_t size) {
    if (address<65536) return false;
    SIZE_T copied{};
    return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),out,size,&copied) &&
        copied==size;
}
template<class T> inline T peekOr(Cell address,T fallback={}) {
    T value{};
    return peek(address,&value,sizeof value) ? value : fallback;
}

constexpr U POOL_POINTER=0x7ed15d8;
constexpr U SLOTS=0x98f7370, SLOT_COUNT=15, BATCH_TABLE=0x6394710;

#include "loot-deferred.h"
inline thread_local bool jewelryAdded{};
// 只在当前展柜的脚本事务内读取描述。其他物品操作直接转发。
inline Cell addTx(Cell tx,Cell desc,Cell flag) {
    if (!routingTx || routingTx!=tx || Cell(_ReturnAddress())-caseLink::base!=0x3ead82d ||
        BYTE(flag)!=4 || peekOr<U>(desc+0x10)!=JEWEL_REASON)
        return originalTxAdd(tx,desc,flag);
    const U before=peekOr<U>(tx+0x16c,~0u);
    if (collecting && before<=BATCH_SIZE && saveOp(*collecting,desc)) return 0;
    const Cell result=originalTxAdd(tx,desc,flag);
    jewelryAdded=BYTE(result) && before<BATCH_SIZE && peekOr<U>(tx+0x16c)==before+1;
    return result;
}
inline Cell submit(Cell slot) { return originalCommit(slot); }
#include "loot-split.h"
}
