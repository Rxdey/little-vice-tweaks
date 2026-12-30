#pragma once
namespace lootProbe::bags {
// 背包槽位、物品记录布局和体积标签参考 NaveeleaL/VItamins 的 Merge Da Bags。
// 只读随身容器，不访问车辆、衣柜，不用固定容量推断是否已满。
constexpr Cell INVENTORY=0x5C09919CEC2DCB5D, FIND=0xE7A37576779202C1,
    GET=0x3B546F7668FF1710, CHILD=0xD4C7C4BB3265B7A0, TAG=0x3B4847F6025E2FB2;
constexpr U CHARACTER=0x4F31C2D3, CARRIED=0xADD53A2D, LOOT=0xE2F17C38;
constexpr U CHAR_SLOTS[]={0xD07C7F8D,0xDEA71BFA};
constexpr U TAGS[]={0x58229D71,0xC4836E43,0xA26A31FF,0x3ECCEAC2,0x8D2B51EB,
    0x3F31C960,0xA2497C27,0x341B1FCC,0x57ADE6F1,0x645834EA,0xE8B60903,
    0x244693E3,0x3EB51C2C,0x907E0278,0x69C14280,0x1CCC1B16,0x598C1565,0xC53769A2,0xC656D24C};
using Guid=std::array<U,4>;
struct alignas(16) Record {
    Guid id{};
    U item{};
    Guid parent{};
    U slot{},reserved[2]{};
    Cell quantity{};
    U kids{};
    BYTE padding[196]{};
};
static_assert(sizeof(Record)==256 && offsetof(Record,quantity)==0x30 && offsetof(Record,kids)==0x38);
inline bool canTag{};
inline std::atomic<U> inventory{};
inline Guid carried[2]{};
inline U cachedInventory{};
inline Cell retryAt[2]{};

inline bool supported() {
    canTag=nativeExists(TAG)!=FALSE;
    for (Cell id:{headlights::PLAYER,INVENTORY,FIND,GET,CHILD})
        if (!nativeExists(id)) return false;
    return canTag;
}
inline bool fetch(U inv,const Guid& id,Record& out) {
    return BYTE(headlights::call(GET,{inv,Cell(id.data()),Cell(&out),0})[0]) && out.id==id;
}
inline bool child(U inv,const Guid& id,U index,Record& out) {
    return BYTE(headlights::call(CHILD,{inv,Cell(id.data()),index,Cell(&out)})[0]) && out.id!=Guid{};
}
// 第一次从角色节点有限向下查找，之后只使用已验证的随身容器 GUID。
inline bool locate(U inv,U slot,Record& found) {
    alignas(16) Guid empty{},id{};
    if (!BYTE(headlights::call(FIND,{inv,Cell(&empty),CHARACTER,slot,Cell(&id)})[0]) || id==Guid{}) {
        return false;
    }
    struct Node { Guid id; U kids; };
    Node queue[48]{};
    Record root{};
    if (!fetch(inv,id,root)) {
        line("  character=%08X invalid-record",slot);
        return false;
    }
    queue[0]={id,root.kids};
    U end=1,budget=192,errors{};
    for (U head=0;head<end && budget;++head) {
        const auto& node=queue[head];
        for (U k=0;k<node.kids && budget;++k) {
            --budget;
            Record r{};
            if (!child(inv,node.id,k,r)) { ++errors; continue; }
            if (r.item==CARRIED) {
                found=r;
                return true;
            }
            if (r.kids && r.item!=0x350BCC77 && r.item!=0x87C367A9 && end<std::size(queue))
                queue[end++]={r.id,r.kids};
        }
    }
    if (errors) line("character=%08X inventory read errors=%u",slot,errors);
    return false;
}
inline int category(U item) {
    if (!canTag) return -1;
    alignas(16) U out[4]{};
    const auto ok=headlights::call(TAG,{item,Cell(TAGS),std::size(TAGS),Cell(out),0});
    return BYTE(ok[0]) && out[0]<std::size(TAGS) ? int(out[0]) : -1;
}
// 原版 08d17348::0xe4d49 体积映射，只读随身容器。
constexpr U VOLUME[]={100,130,200,400,1000,1900,2000,3000,5000,6250,8000,10000,8333,
    8500,12500,15000,20000,30000,100000};
static_assert(std::size(VOLUME)==std::size(TAGS));
constexpr U FULL=98800, CAPACITY=100000;
inline U room(Cell volumeUsed) { return volumeUsed>=FULL ? 0 : CAPACITY-U(volumeUsed); }
constexpr U UNKNOWN=~0u;
inline U chooseRoom(U count,U first,U second) {
    if (!count) return CAPACITY/VOLUME[5];
    if (count>2 || first==UNKNOWN || (count==2 && second==UNKNOWN)) return 0;
    if (count==1) return first ? first : CAPACITY/VOLUME[5];
    if (first && second) return std::min(first,second);
    return first+second;
}
inline U inspect(U inv,const Record& bag,U& budget) {
    Cell volumeUsed{};
    bool known=bag.kids<=64 && bag.kids<=budget;
    for (U k=0;k<bag.kids && k<64 && budget;++k) {
        --budget;
        Record loot{};
        if (!child(inv,bag.id,k,loot)) { known=false; line("  child=%u read-failed",k); continue; }
        if (loot.slot==LOOT) {
            const int index=category(loot.item);
            if (index<0 || loot.quantity>CAPACITY) known=false;
            else volumeUsed+=loot.quantity*VOLUME[index];
        }
    }
    if (bag.kids>64 || !budget) line("  limited bag read");
    // 混合赃物可能只剩不足一件珠宝的空间。此时不能误判成已满并预支第二包。
    if (!known) return UNKNOWN;
    const U freeSpace=room(volumeUsed);
    return freeSpace && freeSpace<VOLUME[5] ? UNKNOWN : freeSpace/VOLUME[5];
}
inline void snapshot(Cell now) {
    U selected=UNKNOWN;
    const auto ped=headlights::call(headlights::PLAYER);
    const U inv=ped[0] ? U(headlights::call(INVENTORY,{ped[0],ped[1]})[0]) : 0;
    inventory=inv;
    if (inv!=cachedInventory) {
        cachedInventory=inv;
        for (auto& id:carried) id={};
        for (auto& at:retryAt) at=0;
    }
    if (!inv || inv==0xffffffff) {
        shop::publish(now,0);
        return;
    }
    for (U i=0;i<std::size(CHAR_SLOTS);++i) {
        Record parent{};
        if (carried[i]==Guid{} || !fetch(inv,carried[i],parent) || parent.item!=CARRIED) {
            carried[i]={};
            if (now<retryAt[i]) continue;
            if (!locate(inv,CHAR_SLOTS[i],parent)) { retryAt[i]=now+5000; continue; }
            carried[i]=parent.id;
        }
        U budget=160,rooms[2]{UNKNOWN,UNKNOWN};
        for (U k=0;k<parent.kids && k<16 && budget;++k) {
            Record bag{};
            if (child(inv,parent.id,k,bag)) {
                const U left=inspect(inv,bag,budget);
                if (k<2) rooms[k]=left;
            }
            else line("  container=%u read-failed",k);
        }
        const U remaining=chooseRoom(parent.kids,rooms[0],rooms[1]);
        selected=std::min(selected,remaining);
        if (parent.kids>16 || !budget) line("  limited carried read");
    }
    shop::publish(now,selected==UNKNOWN ? 0 : selected);
}
}
