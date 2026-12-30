#pragma once
#include <array>
#include <atomic>

namespace lootProbe {
constexpr U MAX_ITEMS=64, BATCH_SIZE=16, SAFE_LIMIT=MAX_ITEMS;
struct Sample {
    Cell time{},self{},task{},actor{},parent{},caller{};
    U handle{},slot{},before{},count{},error{},extra{};
    U targets[MAX_ITEMS]{};
};
inline std::atomic_bool active{};
inline std::atomic<int> mode{};
inline std::atomic<Cell> splitCandidate{},expectedTask{};
inline std::atomic<Cell> taskActor{},taskParent{},taskExpiry{};
inline void line(const char* format,...) {
    char text[320]{};
    va_list args;
    va_start(args,format);
    std::vsnprintf(text,sizeof text,format,args);
    va_end(args);
    caseLink::reportLine("[Jewelry] %s",text);
}
template<class T>
inline bool read(Sample& s,Cell address,T& value) {
    return caseLink::copyData(address,&value,sizeof value,s.error);
}
inline bool cabinet(Sample& s,Cell self) {
    caseLink::group::Cabinet c{};
    if (!caseLink::group::readCabinet(self,c,s.error)) return false;
    s.self=self;
    s.parent=c.parent;
    s.slot=c.index;
    s.handle=c.handle;
    s.before=c.state;
    return true;
}
using Two=Cell(*)(Cell,Cell);
using Three=Cell(*)(Cell,Cell,Cell);
inline Two originalState{},originalDispatch{};
inline Three originalBuild{};
using CountGroups=U(*)(Cell);
inline CountGroups originalCount{};
inline Two originalGroup{};
#include "loot-shop.h"
inline constexpr U GROUP_CALLER=0x2de291b;

// 仅在新展柜破碎时改变分组。关闭模式保持原版分组。
inline U plan(Cell self,U requested,Cell caller) {
    if (!active || !mode.load() || caller!=GROUP_CALLER || requested<=1) return requested;
    Sample s{};
    if (!cabinet(s,self) || s.before!=1 || !read(s,self+0x11c,s.count)) return requested;
    return s.count>1 && s.count<=MAX_ITEMS ? 1 : requested;
}
inline U countGroups(Cell self) {
    const Cell caller=Cell(_ReturnAddress())-caseLink::base;
    return plan(self,originalCount(self),caller);
}
// 原版每帧查询提示。仅在切换柜子或低频刷新时通知脚本线程读取背包。
inline Cell group(Cell self,Cell list) {
    const Cell result=originalGroup(self,list);
    if (!active || !mode.load()) return result;
    static thread_local Cell last{},next{};
    const Cell now=GetTickCount64();
    if (last==self && now<next) return result;
    last=self;
    next=now+500;
    shop::watchUntil=now+1400;
    return result;
}
inline Cell state(Cell self,Cell next) {
    const Cell result=originalState(self,next);
    if (active && mode.load() && U(next)==1) shop::watchUntil=GetTickCount64()+2000;
    return result;
}
// 普通拾取不会进入展柜的 start 回调。任务、玩家、父对象和分发入口都要匹配。
inline Cell build(Cell task,Cell list,Cell flag) {
    if (!active || !task || !list || shop::context.task!=task ||
        Cell(_ReturnAddress())-caseLink::base!=0x36ec833) return originalBuild(task,list,flag);
    Sample s{};
    s.task=task;
    s.time=GetTickCount64();
    s.caller=0x36ec833;
    if (!cabinet(s,shop::context.self) || s.before!=1 || !read(s,task+0x28,s.actor) ||
        !s.actor || s.actor!=caseLink::group::player() || !read(s,list+4,s.extra) ||
        s.extra>=MAX_ITEMS || (s.extra && !caseLink::copyData(list+8,s.targets,s.extra*sizeof(U),s.error)))
        return originalBuild(task,list,flag);
    shop::watchUntil=s.time+1800;
    shop::Targets expanded{};
    const bool merged=shop::expand(s,expanded);
    // 长按连续交互时，上一动作完成前不复用同一份背包余量。
    if (merged && expanded.count) shop::refreshAfter=s.time+500;
    const Cell result=originalBuild(task,merged ? Cell(&expanded) : list,flag);
    U count{};
    // 已经按单组生成的柜子即使中途关闭开关，也要安全完成原有大组。
    if (read(s,task+0x230c,count) && count>=BATCH_SIZE && count<MAX_ITEMS) {
        taskParent=s.parent;
        taskActor=s.actor;
        taskExpiry=s.time+7000;
        expectedTask=task;
    }
    return result;
}
inline Cell dispatch(Cell self,Cell task) {
    if (active && task && task==expectedTask.load()) {
        Sample s{};
        const Cell now=GetTickCount64();
        Cell expected=task;
        if (now<=taskExpiry && cabinet(s,self) && s.before==1 && s.parent==taskParent &&
            read(s,task+0x28,s.actor) && s.actor==taskActor && s.actor==caseLink::group::player() &&
            read(s,task+0x230c,s.extra) && s.extra>=BATCH_SIZE && s.extra<MAX_ITEMS &&
            expectedTask.compare_exchange_strong(expected,0))
            splitCandidate=(now<<8)|(s.extra+1);
    }
    return originalDispatch(self,task);
}
}
