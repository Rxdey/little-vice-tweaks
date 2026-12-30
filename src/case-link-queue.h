#pragma once
namespace caseLink::queue {
namespace g=group;
struct Slot {
    U index{},handle{},retries{};
};
struct Batch {
    U session{},key{},round{},count{},cursor{},remaining{},changed{},total{};
    Cell due{},expires{},actor{},extra{},parent{};
    U sourceHandle{},initialCount{};
    bool rescan{};
    std::array<U,g::LIMIT> initialHandles{};
    float amount{};
    std::array<Slot,g::LIMIT> slots{};
};
inline Batch batch{};
inline Cell registry{},nextAllowed{},interval=100;

inline void reset() {
    batch={};
    registry=nextAllowed=0;
    if (base && g::matches(0x2e01e70,{0x48,0x8b,0x0d,0x09,0x4b,0xd7,0x07}) &&
        g::matches(0x2e01e7f,{0x66,0x44,0x89,0x05,0x01,0x4b,0xd7,0x07}))
        registry=base+0xab76980;
}

// 逆序排队。控制器地址不跨帧使用，角色地址只用于比对。
inline void schedule(const g::Report& report) {
    batch={};
    if (!registry || !report.key || !report.actor || report.error || faulted ||
        report.session!=session.load() || std::strcmp(report.status,"complete")) {
        reportLine("[CaseLink] Queue rejected key=%08X status=%s err=%u",report.key,report.status,report.error);
        return;
    }
    batch.session=report.session;
    batch.key=report.key;
    batch.parent=report.parent;
    batch.sourceHandle=report.sourceHandle;
    batch.due=std::max(report.time+interval,nextAllowed);
    batch.actor=report.actor;
    batch.extra=report.extra;
    batch.amount=report.amount;
    for (U i=report.size;i>0;--i) {
        const auto& t=report.rows[i-1];
        if (t.queued) batch.slots[batch.count++]={i-1,t.before.handle};
    }
    batch.initialCount=batch.total=batch.count;
    for (U i=0;i<batch.count;++i) batch.initialHandles[i]=batch.slots[i].handle;
    batch.rescan=!batch.count;
    if (batch.rescan) batch.due=std::max(batch.due,report.time+250);
    batch.expires=batch.due+3000+batch.count*interval*5;
}

inline Cell lookup(U& error) {
    g::List groups{};
    if (!copyData(registry,&groups,sizeof groups,error) || !groups.data || groups.count>48) return 0;
    struct Entry { U key,padding; Cell parent; };
    std::array<Entry,48> rows{};
    if (!groups.count || !copyData(groups.data,rows.data(),groups.count*sizeof(Entry),error)) return 0;
    for (U i=0;i<groups.count;++i) {
        if (rows[i].key!=batch.key || !rows[i].parent) continue;
        U key{};
        if (copyData(rows[i].parent+0x184,&key,sizeof key,error) && key==batch.key)
            return rows[i].parent;
    }
    return 0;
}

// 首轮后只补查一次。组内索引可能因加载而改变，用带代次的句柄去重。
inline void refresh(Cell parent,Cell now) {
    batch.rescan=false;
    g::Report fresh{};
    fresh.parent=parent;
    fresh.session=batch.session;
    fresh.sourceHandle=batch.sourceHandle;
    g::enumerateMembers(fresh,0);
    if (fresh.key!=batch.key || std::strcmp(fresh.status,"complete")) {
        reportLine("[CaseLink] Refresh failed group=%08X status=%s err=%u",batch.key,fresh.status,fresh.error);
        return;
    }
    const auto knownEnd=batch.initialHandles.begin()+batch.initialCount;
    U added{};
    for (U i=fresh.size;i>0;--i) {
        const auto& t=fresh.rows[i-1];
        if (!t.queued) continue;
        const U handle=t.before.handle;
        const auto end=batch.slots.begin()+batch.count;
        const auto existing=std::find_if(batch.slots.begin(),end,[handle](const Slot& s){return s.handle==handle;});
        if (existing!=end) {
            existing->index=i-1;
            continue;
        }
        if (std::find(batch.initialHandles.begin(),knownEnd,handle)!=knownEnd) continue;
        if (batch.count>=g::LIMIT) {
            reportLine("[CaseLink] Refresh full group=%08X",batch.key);
            break;
        }
        batch.slots[batch.count++]={i-1,handle};
        ++added;
    }
    if (added) {
        batch.total+=added;
        batch.expires=std::max(batch.expires,now+3000+batch.count*interval*5);
    }
}

inline bool attempt(Cell parent,const Slot& slot,Cell actor,U& error) {
    g::List list{};
    if (!copyData(parent+0xe0,&list,sizeof list,error) || !list.data || list.count>g::LIMIT ||
        list.count>list.capacity || slot.index>=list.count) return false;
    g::Target t{};
    if (!copyData(list.data+sizeof(Cell)*slot.index,&t.self,sizeof t.self,error) ||
        !g::readCabinet(t.self,t.before,error) || t.before.parent!=parent ||
        t.before.handle!=slot.handle || t.before.index!=slot.index || t.before.state) {
        reportLine("[CaseLink] Skip slot=%u expected=%08X actual=%08X state=%u err=%u",
            slot.index,slot.handle,t.before.handle,t.before.state,error);
        return false;
    }
    const bool ok=g::invoke(t,actor,batch.extra,batch.amount,batch.session);
    if (!ok && !std::strcmp(t.status,"unloaded")) {
        return true;
    }
    g::Cabinet after{};
    const bool valid=ok && g::readCabinet(t.self,after,error) && after.handle==slot.handle &&
        after.parent==parent && after.index==slot.index;
    if ((std::strcmp(t.status,"impact") && std::strcmp(t.status,"native-state")) || !valid)
        reportLine("[CaseLink] Slot %u status=%s valid=%d state=%u err=%08X",
            slot.index,t.status,int(valid),after.state,t.error?t.error:error);
    if (valid && after.state==1) ++batch.changed;
    return valid && !after.state;
}

// 每帧最多处理一柜，掉帧后从实际执行时间重新计时，不追赶过期任务。
inline bool step(Cell now) {
    if ((!batch.count && !batch.rescan) || now<batch.due) return false;
    const Cell actor=g::player();
    if (!g::enabled() || now>batch.expires || batch.session!=session.load() || actor!=batch.actor) {
        reportLine("[CaseLink] Queue cancelled group=%08X",batch.key);
        batch={};
        return true;
    }
    if (g::busy.test_and_set()) return false;
    U error{};
    const Cell parent=lookup(error);
    if (!parent || parent!=batch.parent) {
        g::busy.clear();
        reportLine("[CaseLink] Group unavailable key=%08X err=%u",batch.key,error);
        batch={};
        return true;
    }
    if (batch.rescan) refresh(parent,now);
    if (!batch.count) {
        if (batch.changed<batch.total)
            reportLine("[CaseLink] Incomplete group=%08X targets=%u changed=%u",batch.key,batch.total,batch.changed);
        g::busy.clear();
        return true;
    }
    Slot slot=batch.slots[batch.cursor++];
    const bool retry=attempt(parent,slot,actor,error);
    g::busy.clear();
    const Cell sent=std::max(now,GetTickCount64());
    nextAllowed=sent+interval;
    batch.due=nextAllowed;
    if (error || faulted) {
        reportLine("[CaseLink] Queue aborted group=%08X slot=%u err=%u",batch.key,slot.index,error);
        batch={};
        return true;
    }
    // 每个目标独立计数，晚注册的柜子也有两次补试机会。
    if (retry && slot.retries<2) {
        ++slot.retries;
        batch.slots[batch.remaining++]=slot;
    }
    if (batch.cursor==batch.count) {
        batch.rescan=batch.round==0;
        batch.count=batch.remaining;
        batch.cursor=batch.remaining=0;
        ++batch.round;
        batch.due=std::max(nextAllowed,sent+(batch.round==1?250:500));
        if (!batch.rescan && !batch.count && batch.changed<batch.total)
            reportLine("[CaseLink] Incomplete group=%08X targets=%u changed=%u rounds=%u",
                batch.key,batch.total,batch.changed,batch.round);
    }
    return true;
}
}
