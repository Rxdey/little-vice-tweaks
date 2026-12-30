#pragma once
namespace caseLink::group {
constexpr Cell TABLE=0x637C510, RESOLVE=0x546B8E0;
constexpr U ACTION=0xF09C5E86, LIMIT=128;
using Resolve=Cell(*)(Cell);
inline Resolve resolve{};
inline Cell playerSlot{};
inline Cell player() {
    Cell actor{};
    U error{};
    if (!playerSlot || !copyData(playerSlot,&actor,sizeof actor,error)) return 0;
    return actor;
}
inline void (*breakPanes)(Cell){};
inline BYTE (*checkPanes)(Cell){};

// 当前版本由原版计算各玻璃部件的命中点，再经 +0x258 提交给 0x390D650。
template<size_t N>
inline bool matches(U offset,const BYTE (&expected)[N]) {
    BYTE actual[N]{};
    U error{};
    if (copyData(base+offset,actual,N,error) && !std::memcmp(actual,expected,N)) return true;
    reportLine("[CaseLink] Physics mismatch rva=%X err=%u",offset,error);
    return false;
}
inline void bindPhysics() {
    playerSlot=0;
    breakPanes=nullptr;
    checkPanes=nullptr;
    Cell submitter{};
    U error{};
    if (!copyData(base+TABLE+0x258,&submitter,sizeof submitter,error) || submitter!=base+0x2ddf440) {
        reportLine("[CaseLink] Submitter mismatch target=%llX err=%u",submitter,error);
        return;
    }
    if (!matches(0x2ddf630,{0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0x48,1,0,0}) ||
        !matches(0x2de1e20,{0x56,0x57,0x53,0x48,0x83,0xec,0x20,0x48,0x89,0xcf,0xe8,0x41,0xdc,0xff,0xff}) ||
        !matches(0x2ddf9e4,{0xff,0x90,0x58,2,0,0}) ||
        !matches(0x2ddf613,{0xe8,0x38,0xe0,0xb2,0}) ||
        !matches(0x390d650,{0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xec,0xe8,1,0,0})) return;
    if (!matches(0x517294b,{0x48,0x8b,0x0d,0xe6,0x44,0x9e,0x05})) return;
    playerSlot=base+0xab56e38;
    breakPanes=reinterpret_cast<decltype(breakPanes)>(base+0x2ddf630);
    checkPanes=reinterpret_cast<decltype(checkPanes)>(base+0x2de1e20);
}
inline std::atomic_flag busy{};
inline SRWLOCK lock=SRWLOCK_INIT;

struct Cabinet {
    Cell table{},parent{};
    U handle{},index{},state{},bits{};
    float pos[4]{};
};
struct List {
    Cell data{};
    unsigned short count{},capacity{};
};
struct Trigger {
    U session{};
    Cell time{},self{},actor{};
};
struct Target {
    Cell self{};
    Cabinet before{};
    U error{};
    bool queued{};
    bool pre{},post{},requested{},impact{};
    const char* status="skip";
};
struct Report {
    Cell time{},parent{},source{},actor{},extra{};
    float amount{};
    U session{},key{},error{},queued{},size{},sourceHandle{};
    List list{};
    const char* status="invalid";
    std::array<Target,LIMIT> rows{};
};
inline Trigger trigger{};
inline Report result{};
inline bool waiting{};
inline U lost{};

inline bool readCabinet(Cell ptr,Cabinet& c,U& error) {
    BYTE data[0x12c]{};
    if (!ptr || !copyData(ptr,data,sizeof data,error)) return false;
    auto get=[&](size_t offset,auto& field){std::memcpy(&field,data+offset,sizeof field);};
    get(0,c.table);
    get(0x10,c.parent);
    get(0x38,c.handle);
    get(0x58,c.index);
    get(0x80,c.pos);
    get(0xc0,c.state);
    get(0x128,c.bits);
    return c.table==base+TABLE && c.parent && (c.handle&0x1ffff)!=0x1ffff;
}

inline bool enabled() {
    return playerSlot && resolve && breakPanes && checkPanes && originalImpact && originalEvent && !faulted;
}
inline void reset() {
    AcquireSRWLockExclusive(&lock);
    trigger={};
    waiting=false;
    lost=0;
    ReleaseSRWLockExclusive(&lock);
}

// 交互通知与受击运行在不同线程，只匹配同一次会话中同柜、同角色的操作。
inline void action(U token,Cell self,Cell actor,U code) {
    if (!token || code!=ACTION || !actor || !enabled() || busy.test() || actor!=player()) return;
    AcquireSRWLockExclusive(&lock);
    if (token==session.load()) trigger={token,GetTickCount64(),self,actor};
    ReleaseSRWLockExclusive(&lock);
}
inline bool consume(U token,Cell self,Cell actor) {
    if (!token || !enabled() || busy.test()) return false;
    const Cell now=GetTickCount64();
    if (!actor || actor!=player()) return false;
    AcquireSRWLockExclusive(&lock);
    const bool match=trigger.session==token && trigger.self==self && trigger.actor==actor &&
        now-trigger.time<=2600 && token==session.load();
    if (match) trigger={};
    ReleaseSRWLockExclusive(&lock);
    return match;
}

// 原版先解析实体句柄。目标未加载时不尝试创建或激活它。
inline bool invoke(Target& t,Cell actor,Cell extra,float amount,U token) {
    alignas(16) float hit[4]{t.before.pos[0],t.before.pos[1],t.before.pos[2],0};
    __try {
        const Cell entity=resolve(t.self);
        if (!entity) { t.status="unloaded"; return false; }
        t.pre=checkPanes(t.self)!=0;
        if (!t.pre) {
            t.requested=true;
            breakPanes(t.self);
        }
        // 若原版已完成切换，或物理任务尚未完成，均不重复发受击。
        Cabinet current{};
        if (!readCabinet(t.self,current,t.error) || current.handle!=t.before.handle ||
            current.parent!=t.before.parent || current.index!=t.before.index ||
            token!=session.load() || resolve(t.self)!=entity) {
            t.status="stale";
            return false;
        }
        t.post=checkPanes(t.self)!=0;
        if (current.state) t.status="native-state";
        else if (!t.post) t.status="physics-not-ready";
        else {
            t.impact=true;
            originalImpact(t.self,actor,reinterpret_cast<Cell>(hit),extra,amount);
            t.status="impact";
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        t.error=GetExceptionCode();
        t.status="exception";
        faulted=true;
        return false;
    }
    return true;
}

inline bool sameList(Report& r) {
    List current{};
    return copyData(r.parent+0xe0,&current,sizeof current,r.error) &&
        current.data==r.list.data && current.count==r.list.count && current.capacity==r.list.capacity;
}

// 初次触发校验来源柜，补查时只使用本帧从注册表取回的分组。
inline void enumerateMembers(Report& r,U sourceIndex) {
    if (!copyData(r.parent+0xe0,&r.list,sizeof r.list,r.error) ||
        !copyData(r.parent+0x184,&r.key,sizeof r.key,r.error)) return;
    const auto& list=r.list;
    if (!list.data || list.count>LIMIT || list.count>list.capacity || (r.source && sourceIndex>=list.count)) return;
    std::array<Cell,LIMIT> addresses{};
    if (!copyData(list.data,addresses.data(),sizeof(Cell)*list.count,r.error) ||
        (r.source && addresses[sourceIndex]!=r.source)) return;
    r.status="complete";
    for (U i=0;i<list.count;++i) {
        if (r.session!=session.load() || faulted || !sameList(r)) { r.status="aborted"; break; }
        auto& t=r.rows[r.size++];
        t.self=addresses[i];
        if (!t.self) { t.status="empty"; continue; }
        if (t.self==r.source) { t.status="source"; continue; }
        Cell current{};
        if (!copyData(list.data+i*sizeof(Cell),&current,sizeof current,t.error) ||
            current!=t.self || !readCabinet(current,t.before,t.error)) continue;
        const auto& c=t.before;
        if (c.parent!=r.parent || c.index!=i || c.handle==r.sourceHandle) { t.status="mismatch"; continue; }
        if (c.state) { t.status="not-intact"; continue; }
        if (!std::isfinite(c.pos[0]) || !std::isfinite(c.pos[1]) || !std::isfinite(c.pos[2]) ||
            (!c.pos[0] && !c.pos[1] && !c.pos[2])) { t.status="no-position"; continue; }
        t.queued=true;
        t.status="queued";
        ++r.queued;
    }
}

inline void enumerateGroup(Report& r) {
    Cabinet src{};
    if (!readCabinet(r.source,src,r.error) || src.state!=1) return;
    r.parent=src.parent;
    r.sourceHandle=src.handle;
    enumerateMembers(r,src.index);
}

// 受击回调仅采集同组目标。执行时按组标识、索引和句柄重新查找。
inline void run(U token,Cell self,Cell actor,Cell extra,float amount) {
    if (!token || token!=session.load() || !enabled() || !actor || actor!=player() ||
        !std::isfinite(amount) || amount<=.15f || busy.test_and_set()) return;
    Report report{};
    report.time=GetTickCount64();
    report.session=token;
    report.source=self;
    report.actor=actor;
    report.amount=amount;
    report.extra=extra;
    enumerateGroup(report);
    AcquireSRWLockExclusive(&lock);
    if (session.load()==token) {
        if (waiting) ++lost;
        result=report;
        waiting=true;
    }
    ReleaseSRWLockExclusive(&lock);
    busy.clear();
}

inline bool drain(Report& out) {
    AcquireSRWLockExclusive(&lock);
    const bool have=waiting;
    const U missed=lost;
    if (have) out=result;
    waiting=false;
    lost=0;
    ReleaseSRWLockExclusive(&lock);
    if (missed) reportLine("[CaseLink] Report overwritten lost=%u",missed);
    return have;
}
}
