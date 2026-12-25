#pragma once

namespace mirror {
// 08d17348:0feeb9、0feed5、0feef1、0fef18、0fef3f。
// 先记录原始值，避免把预取或焦点变化当成确认动作。
struct SelectionSnapshot {
    Cell model{},page{},manager{},node{},aux{},pageBinding{};
    U catalog{},key{},route{},indexA{},indexB{},cursor{},extra{},auxType{};
    std::array<U,3> sizes{};
    U valid{},nodeType{},childType{},rawKey{},visibleGroups{~0u};
    bool operator==(const SelectionSnapshot&) const = default;
};

inline U selectionType(Cell object) {
    U type{};
    return object && !(object&7) && shopType(object,type) ? type : 0;
}

// 0feeb9 只读取模型 +28 的列表长度。泛型列表可能跨模块，单独采样，
// 不把类型校验失败当成零分类，也不将采样结果用于写入或导航。
inline void sampleGroups(SelectionSnapshot& state) {
    Cell list{};
    U groupCount{};
    if (state.page && !meditation::copyField(state.page+8+0x38,state.pageBinding))
        trace("page binding read failed page=%llX",state.page);
    if (state.valid&1) groupCount=state.sizes[0];
    else if (!meditation::copyField(state.model+8+0x28,list) ||
        (list && ((list&7) || list<65536 || list>=0x800000000000ULL ||
            !meditation::copyField(list+8+8,groupCount)))) {
        trace("group count read failed model=%llX list=%llX",state.model,list);
        return;
    }
    if (groupCount<=65535) state.visibleGroups=groupCount;
}

inline bool readSelectionModel(Cell model,SelectionSnapshot& out) {
    Cell fields[13]{};
    if (selectionType(model)!=0x1451 || !meditation::copyField(model+8,fields)) return false;
    out.model=model;
    out.catalog=U(fields[1]);
    out.node=fields[2];
    out.indexA=U(fields[3]);
    out.indexB=U(fields[3]>>32);
    out.extra=U(fields[8]);
    out.cursor=U(fields[8]>>32);
    out.aux=fields[12];
    out.auxType=selectionType(out.aux);
    constexpr U TYPES[]{0xAF58,0xAF58,0x4173};
    for (U i=0;i<std::size(TYPES);++i) {
        const Cell list=fields[5+i];
        if (selectionType(list)==TYPES[i] && meditation::copyField(list+8+8,out.sizes[i]))
            out.valid|=1u<<i;
    }
    // VM 对象含 8 字节头。只读两个字段，不遍历可变长度数组。
    Cell child{};
    out.nodeType=selectionType(out.node);
    // 87614e/876151 读取分类键。跨模块对象不一定通过本模块的类型表检查。
    if (!(out.node&7) && out.node>=65536 && out.node<0x800000000000ULL &&
        meditation::copyField(out.node+16,child) && child>=65536 &&
        child<0x800000000000ULL && !(child&7)) {
        out.childType=selectionType(child);
        if (meditation::copyField(child+8,out.rawKey) &&
            ((out.nodeType && out.childType) || out.rawKey==ROOT || out.rawKey==BARBER_ROOT || shopIndex(out.rawKey)<SHOP_COUNT)) {
            out.key=out.rawKey;
            out.valid|=8;
        }
    }
    return true;
}

}
#include "mirror-navigation.h"

namespace mirror {
struct SelectionProbe {
    MirrorNavigation nav{};
    Cell next{},until{};
    U epoch{},samples{},changes{},errors{};
    SelectionSnapshot last{};

    void trigger(Cell tick) {
        next=0;
        until=tick+550;
    }

    // 对照绑定、进入和返回时的服务及缓存引用，避免直接改写活动对象。
    void traceService(const ControllerView& view,U current,const char* event) const {
        MenuFields info{};
        if (!meditation::copyField(view.slots[28]+8,info)) {
            trace("navigation service read failed epoch=%u",current);
            return;
        }
        trace("navigation service=%s epoch=%u catalog=%08X store=%08X flags=%X cache=%llX task=%llX service=%llX callback=%llX owner=%llX scene=%llX",
            event,current,info.catalog,info.store,info.flags,info.fields[1],info.fields[2],
            info.service,info.callback,view.slots[12],view.slots[32]);
    }

    void sample(Cell now) {
        if (!active || !shopStarted || now<next) return;
        if (samples>=1200) return;
        next=now+(now<until?60:350);
        ControllerView view{};
        const U current=shopEpoch.load();
        if (!view.read(context.controller) || (!view.bound(true) && !view.bound(false) && !watchedStock.load())) return;
        ++samples;
        SelectionSnapshot state{};
        state.manager=view.slots[0xE0/8];
        state.page=view.slots[0x70/8];
        Cell model=view.slots[0x68/8];
        const U pageType=selectionType(state.page);
        if (pageType==0x1892 && meditation::copyField(state.page+8+0x48,state.route))
            state.valid|=16;
        // 789e8b 保存模型引用。仅在直接路径不可用时检查已验证的页面对象。
        if (!readSelectionModel(model,state) && !(pageType==0x1892 &&
            meditation::copyField(state.page+8,model) && readSelectionModel(model,state))) {

            if (++errors<=4) trace("selection missing epoch=%u types=%X/%X/%X",
                current,selectionType(view.slots[12]),selectionType(view.slots[13]),pageType);
            return;
        }
        if (current!=shopEpoch || !shopStarted) return;
        if (pageType==0x1892) sampleGroups(state);
        if (epoch!=current || last.manager!=state.manager) traceService(view,current,"bound");
        const auto move=nav.observe(current,now,state);
        if (move!=MirrorMove::None) {
            traceService(view,current,move==MirrorMove::Enter?"enter":"return");
            trace("navigation move=%s via=%s epoch=%u node=%llX key=%08X manager=%llX scene=%llX service=%llX callback=%llX",
                move==MirrorMove::Enter?"enter":"return",nav.byKey?"key":"input",current,state.node,
                state.key,state.manager,view.slots[32],view.slots[48],view.slots[21]);
        }
        if (epoch==current && last==state) return;
        last=state;
        epoch=current;
        if (++changes>240) return;
        if (state.rawKey==HAIR || state.rawKey==LABELS[2])
            trace("hair page catalog=%08X binding=%08X handler=%08X groups=%d selected=%u",
                state.catalog,U(state.pageBinding),U(state.pageBinding>>32),int(state.visibleGroups),state.indexA);
        trace("selection epoch=%u model=%llX page=%llX manager=%llX catalog=%08X node=%llX key=%08X route=%08X i18=%u i1c=%u v40=%X i44=%u sizes=%u/%u/%u aux=%llX type=%X valid=%X nodeType=%X childType=%X raw=%08X",
            current,state.model,state.page,state.manager,state.catalog,state.node,state.key,state.route,
            state.indexA,state.indexB,state.extra,state.cursor,state.sizes[0],state.sizes[1],state.sizes[2],
            state.aux,state.auxType,state.valid,state.nodeType,state.childType,state.rawKey);
    }
};
inline SelectionProbe selection{};
}
