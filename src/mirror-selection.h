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
