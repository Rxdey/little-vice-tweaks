#pragma once
// 由 loot-capture.h 在 lootProbe 命名空间内引入。
namespace shop {
namespace g=caseLink::group;
inline std::atomic<Cell> allowance{},watchUntil{},refreshAfter{};
inline Three originalStart{},originalAdvance{};
using Primary=Cell(*)(Cell);
inline Primary primary{};
struct Context { Cell self{},task{}; bool partial{}; };
inline thread_local Context context{};
struct Targets { U capacity=MAX_ITEMS,count{},ids[MAX_ITEMS]{}; };
struct Group { U count{},ids[MAX_ITEMS]{}; };
struct Plan {
    std::array<Group,g::LIMIT> groups{};
    U size{};
};
inline void publish(Cell now,U amount) {
    allowance.store((now<<8)|std::min(amount,MAX_ITEMS));
}
inline U available(Cell now) {
    const Cell token=allowance.load();
    const Cell at=token>>8;
    return at && at>=refreshAfter.load() && (now<=at || now-at<=1250) ? U(token&255) : 0;
}
// 仅原版交互真正构建拾取任务时绑定当前柜，提示查询不触发枚举。
inline Cell start(Cell owner,Cell actor,Cell task) {
    Cell self{};
    U error{};
    if (!active || !task || !caseLink::copyData(owner+0xee0,&self,sizeof self,error) || !self)
        return originalStart(owner,actor,task);
    const auto previous=context;
    context={self,task,false};
    const Cell result=originalStart(owner,actor,task);
    context=previous;
    return result;
}
inline Cell advanceGroup(Cell self,Cell next,Cell reset) {
    // 当前柜本身就超过余量时不推进到无效组，保留未取部分的原版交互。
    if (context.partial && self==context.self && BYTE(next) && !BYTE(reset) &&
        Cell(_ReturnAddress())-caseLink::base==0x36ec8ae) return 0;
    return originalAdvance(self,next,reset);
}
inline bool contains(const U* ids,U n,U id) {
    return std::find(ids,ids+n,id)!=ids+n;
}
// 读取原版单组，并核对它仍与可交互项目一一对应。缺失或失效的柜子不参与。
inline bool readGroup(Cell self,Group& out) {
    U error{},groups{},index{},count{};
    Cell data{},entriesData{};
    auto get=[&](U offset,auto& value) {
        return caseLink::copyData(self+offset,&value,sizeof value,error);
    };
    if (!get(0x14c,groups) || groups!=1 || !get(0x1f0,index) || index ||
        !get(0x154,out.count) || !out.count || out.count>MAX_ITEMS ||
        !get(0x158,data) || !data || !get(0x11c,count) || count!=out.count ||
        !get(0x120,entriesData) || !entriesData) return false;
    Cell pointers[MAX_ITEMS]{};
    if (!caseLink::copyData(data,out.ids,count*sizeof(U),error) ||
        !caseLink::copyData(entriesData,pointers,count*sizeof(Cell),error)) return false;
    U unclaimed[MAX_ITEMS]{},left{};
    for (U i=0;i<count;++i) {
        struct Entry { U handle,padding; BYTE flags; } entry{};
        if (!pointers[i] || !caseLink::copyData(pointers[i]+0x10,&entry,sizeof entry,error) ||
            !contains(out.ids,count,entry.handle) ||
            contains(out.ids,i,out.ids[i]) || (out.ids[i]&0x1ffff)==0x1ffff) return false;
        if (!(entry.flags&1)) unclaimed[left++]=entry.handle;
    }
    if (!left) return false;
    if (!primary || !primary(self)) return false;
    Targets extra{};
    originalGroup(self,Cell(&extra));
    if (extra.count>=MAX_ITEMS) return false;
    // 原主目标可能已取走。用未取集合减去原版附加目标，唯一差项才是当前主目标。
    U mainId{},missing{};
    for (U i=0;i<left;++i) {
        if (contains(extra.ids,extra.count,unclaimed[i])) continue;
        mainId=unclaimed[i];
        ++missing;
    }
    if (missing!=1) return false;
    out.ids[0]=mainId;
    out.count=1;
    for (U i=0;i<extra.count;++i) {
        const U id=extra.ids[i];
        if (contains(unclaimed,left,id) && !contains(out.ids,out.count,id)) out.ids[out.count++]=id;
    }
    return out.count==left;
}
inline bool collect(Sample& s,Plan& plan,const Group& source) {
    g::List list{};
    Cell slots[g::LIMIT]{};
    if (!read(s,s.parent+0xe0,list) || !list.data || list.count>g::LIMIT ||
        list.count>list.capacity || s.slot>=list.count ||
        !caseLink::copyData(list.data,slots,list.count*sizeof(Cell),s.error) || slots[s.slot]!=s.self) return false;
    for (U i=0;i<list.count;++i) {
        g::Cabinet c{};
        U error{};
        if (!slots[i] || i==s.slot || !g::readCabinet(slots[i],c,error) || c.parent!=s.parent ||
            c.index!=i || c.state!=1 || c.handle==s.handle) continue;
        auto& candidate=plan.groups[plan.size];
        if (!readGroup(slots[i],candidate)) continue;
        bool duplicate=false;
        for (U j=0;j<candidate.count && !duplicate;++j) {
            const U id=candidate.ids[j];
            duplicate=contains(source.ids,source.count,id);
            for (U k=0;k<plan.size && !duplicate;++k)
                duplicate=contains(plan.groups[k].ids,plan.groups[k].count,id);
        }
        if (!duplicate) ++plan.size;
    }
    g::List current{};
    return read(s,s.parent+0xe0,current) && current.data==list.data && current.count==list.count;
}
inline void append(Targets& output,const Group& group,U amount) {
    // 拆柜时从尾部取，保留该柜原来的主目标。
    std::copy_n(group.ids+group.count-amount,amount,output.ids+output.count);
    output.count+=amount;
}
// 当前柜优先，剩余容量用整柜子集尽量填满，只有凑不齐时才拆最后一个柜。
inline void select(Targets& output,const Plan& plan,U room) {
    struct Choice { U previous{},group{}; };
    Choice choices[MAX_ITEMS+1]{};
    bool picked[g::LIMIT]{};
    choices[0].group=~0u;
    for (U i=0;i<plan.size;++i) {
        const U size=plan.groups[i].count;
        if (!size) continue;
        for (U n=room;n>=size;--n)
            if (!choices[n].group && choices[n-size].group) choices[n]={n-size,i+1};
        if (choices[room].group) break;
    }
    U best=room;
    while (best && !choices[best].group) --best;
    for (U n=best;n;n=choices[n].previous) {
        const U i=choices[n].group-1;
        picked[i]=true;
        append(output,plan.groups[i],plan.groups[i].count);
    }
    if (best==room) return;
    for (U i=0;i<plan.size;++i) if (!picked[i] && plan.groups[i].count>room-best) {
        append(output,plan.groups[i],room-best);
        break;
    }
}
inline bool expand(Sample& s,Targets& output) {
    if (!mode.load() || s.caller!=0x36ec833 || context.task!=s.task || !context.self ||
        !cabinet(s,context.self) || s.before!=1 || s.error || s.extra>=MAX_ITEMS) return false;
    if (!s.actor || s.actor!=g::player()) return false;
    // 余量过期、未知或已满时只交给原版处理主目标，避免直接放行破碎时合并的整组。
    const U limit=std::max(1u,available(s.time));
    const U take=std::min(limit,s.extra+1);
    output.count=take-1;
    std::copy_n(s.targets,output.count,output.ids);
    if (take<s.extra+1) context.partial=true;
    if (mode.load()==2 && take<limit) {
        Group source{};
        if (!readGroup(s.self,source) || source.count!=take ||
            !std::equal(s.targets,s.targets+s.extra,source.ids+1)) return false;
        Plan plan{};
        if (!collect(s,plan,source)) return false;
        select(output,plan,limit-take);
    }
    return true;
}
}
