#pragma once
#include <new>
#include "mirror-stock.h"
#include "mirror-home-query.h"
#include "mirror-visits.h"
namespace mirror {
// 同一角色的全部门店引用同一份商品数据，避免重复分类键命中第一家店的库存副本。
struct Trial {
    Cell groups[3+SHOP_COUNT]{},branches[SHOP_COUNT][32]{};
    Node home{},entries[SHOP_COUNT]{},homeRows[3]{};
    Cell slot{},original{};
    HomeQueryTree compact{};

    static bool readNode(List list,U i,Cell& link,Node& node) {
        return list.data && i<list.count && meditation::copyField(list.data+i*sizeof(Cell),link) &&
            link && meditation::copyField(link,node) && node.hash;
    }

    bool prepareHome(List roots,Destination target) {
        if (roots.count!=1 || roots.data%8 || !readNode(roots,0,original,home) ||
            home.hash!=target.root() || home.kind!=LIST_KIND || home.items.count ||
            home.children.count!=(target.home==LUCIA ? 2 : 3)) return false;
        U seen{};
        for (U i=0;i<home.children.count;++i) {
            auto& row=homeRows[i];
            if (!readNode(home.children,i,groups[i],row) ||
                // 杰森体毛使用独立的原生类型，保留其原有交互。
                row.kind!=((target.home==HOME_ALT && row.hash==BODY_HAIR) ? BODY_HAIR_KIND : ROW_KIND) ||
                row.children.count || !row.items.count || !row.items.data) return false;
            const U alias=row.hash==HAIR ? 2 : row.hash==MAKEUP ? 1 :
                row.hash==BEARD ? 3 : row.hash==BODY_HAIR ? 4 : 0;
            if (!alias || (seen&(1u<<alias))) return false;
            seen|=1u<<alias;
            if (!nativeLabels) row.hash=LABELS[alias];
            groups[i]=Cell(&row);
        }
        slot=roots.data;
        return seen==(target.home==LUCIA ? 0x06u : 0x1Cu);
    }

    // 预判创意造型是否有在售商品。失败时保留入口交给原生刷新。
    static bool hasCreative(const Node& row,Destination target) {
        StoreTree probe{};
        probe.target=target;
        if (!nativeExists(SOURCE_MEMBER) || !probe.copyNode(row,probe.root,0)) {
            trace("creative stock unavailable store=%08X",target.stock());
            return true;
        }
        return probe.itemCount!=0 || !probe.removed;
    }

    bool prepare(const Sources& src,U actor=LUCIA) {
        Destination target{actor};
        if (!homeCatalog(actor) || !prepareHome(actor==LUCIA ? src.home : src.jason,target)) return false;
        const List roots=actor==LUCIA ? src.salon : src.barber;
        Cell rootPtr{},links[32]{};
        Node shop{},rows[32]{};
        if (roots.count!=1 || !readNode(roots,0,rootPtr,shop) || shop.hash!=target.root() ||
            !shop.children.count || shop.children.count>std::size(links)) return false;
        for (U i=0;i<shop.children.count;++i)
            if (!readNode(shop.children,i,links[i],rows[i]) || rows[i].hash==home.hash) return false;
        const U offset=home.children.count;
        for (U s=0;s<SHOP_COUNT;++s) {
            auto& entry=entries[s];
            entry=home;
            entry.hash=entryKey(s);
            target.index=s;
            WORD kept{};
            for (U i=0;i<shop.children.count;++i) {
                if (rows[i].hash==CREATIVE && !hasCreative(rows[i],target)) continue;
                branches[s][kept++]=links[i];
            }
            if (!kept) return false;
            entry.children={Cell(branches[s]),kept,kept};
            groups[offset+s]=Cell(&entry);
        }
        const WORD length=WORD(offset+SHOP_COUNT);
        home.children={Cell(groups),length,length};
        return true;
    }

    U position(U index) const {
        if (index<SHOP_COUNT) {
            for (U i=home.hash==ROOT ? 2u : 3u;i<home.children.count;++i)
                if (groups[i]==Cell(&entries[index])) return i;
        }
        return ~0u;
    }

    void arrange() {
        U ids[SHOP_COUNT]{};
        const U visible=visits.arrange(ids,settings::current.visitedOnly);
        const U baseRows=home.hash==ROOT ? 2u : 3u;
        for (U i=0;i<SHOP_COUNT;++i)
            groups[baseRows+i]=i<visible ? Cell(&entries[ids[i]]) : 0;
        home.children.count=home.children.capacity=WORD(baseRows+visible);
        compact.ready=false;
        if (visible && !compact.build(home,groups,entries))
            trace("sorted compact unavailable actor=%08X",home.hash);
        trace("salon order root=%08X visible=%u limited=%d",home.hash,visible,
            int(settings::current.visitedOnly));
    }

    // 完整构建后一次替换根引用。
    bool swap(bool install) {
        return install ? exchangeRoot(original,Cell(&home)) : exchangeRoot(Cell(&home),original);
    }

    bool exchangeRoot(Cell expected,Cell next) const {
        MEMORY_BASIC_INFORMATION page{};
        if (!slot || !VirtualQuery(reinterpret_cast<void*>(slot),&page,sizeof page) ||
            page.State!=MEM_COMMIT || page.Protect!=PAGE_READWRITE) return false;
        __try {
            return Cell(InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(slot),
                LONG64(next),LONG64(expected)))==expected;
        } __except(EXCEPTION_EXECUTE_HANDLER) {
            trace("root exchange failed code=%08X",U(GetExceptionCode()));
            return false;
        }
    }
};

inline Trial *trial{},*jasonTrial{};
inline Cell refusedLucia{},refusedJason{};
inline bool catalogSettled() {
    return (trial || refusedLucia) && (jasonTrial || refusedJason);
}
inline U installedLabels{};
constexpr U LABEL_COUNT=U(std::size(LABELS))+SHOP_COUNT-1;
inline U labelAt(U i) {
    return i<std::size(LABELS) ? LABELS[i] : entryKey(i-U(std::size(LABELS))+1);
}
inline void clearLabels() {
    while (installedLabels) textLabelClear(labelAt(--installedLabels));
}

inline bool installLabels() {
    if (installedLabels) return installedLabels==LABEL_COUNT;
    for (U i=0;i<LABEL_COUNT;++i) {
        const U key=labelAt(i);
        char current[512]{},name[512]{};
        const char* title{};
        if (i<std::size(LABELS)) title=TITLES[i].get();
        else {
            const auto& store=STORES[shopIndex(key)];
            title=textLabelGet(store.label,name,sizeof name)>0 && name[0] ? name : store.fallback;
        }
        if (textLabelGet(key,current,sizeof current)!=0 || !textLabelSet(key,title)) {
            trace("label unavailable key=%08X",key);
            clearLabels();
            return false;
        }
        ++installedLabels;
    }
    return true;
}

inline bool enableTrial(const Sources& src,U actor=LUCIA) {
    auto& installed=actor==LUCIA ? trial : jasonTrial;
    if (installed) return true;
    auto* memory=HeapAlloc(GetProcessHeap(),0,sizeof(Trial));
    if (!memory) { trace("trial allocation failed"); return false; }
    auto* next=new(memory) Trial{};
    const bool prepared=next->prepare(src,actor);
    if (prepared) next->arrange();
    if (!prepared || (!nativeLabels && !installLabels()) || !next->swap(true)) {
        if (!trial && !jasonTrial) clearLabels();
        trace("salon installation refused actor=%08X root=%08X kind=%08X rows=%u",
            actor,next->home.hash,next->home.kind,U(next->home.children.count));
        if (!HeapFree(GetProcessHeap(),0,memory)) trace("trial free failed error=%lu",GetLastError());
        return false;
    }
    installed=next;
    trace("salon installed actor=%08X rows=%u",actor,U(next->home.children.count));
    return true;
}

inline void installCatalog(Cell now,bool retry) {
    static Cell nextCheck{};
    if ((trial && jasonTrial) || getGameVersion()!=1794606036 || (!retry && now<nextCheck)) return;
    nextCheck=now+((trial || jasonTrial)?15000:1500);
    Cell manager{};
    List list{};
    Sources src{};
    const Cell base=Cell(getGameBase());
    if (!base || !meditation::copyField(base+MANAGER,manager) || !manager ||
        !meditation::copyField(manager+0x10,list) || !src.find(list)) {
        if (retry) trace("home catalog unavailable");
        return;
    }
    if (!settings::current.salonEnabled) {
        if (refusedLucia!=~Cell(0) || refusedJason!=~Cell(0)) {
            refusedLucia=refusedJason=~Cell(0);
            trace("salon disabled");
        }
        return;
    }
    if (!trial && src.home.data && src.salon.data && refusedLucia!=src.home.data) {
        if (!enableTrial(src,LUCIA)) refusedLucia=src.home.data;
    }
    if (!jasonTrial && src.jason.data && src.barber.data && refusedJason!=src.jason.data) {
        if (!enableTrial(src,HOME_ALT)) refusedJason=src.jason.data;
    }
}

inline void detachCatalog() {
    // 游戏可能缓存已发布的节点，卸载时只还原入口。
    for (auto** installed:{&trial,&jasonTrial}) {
        if (*installed && !(*installed)->swap(false)) trace("mirror root changed before unload");
        *installed=nullptr;
    }
    refusedLucia=refusedJason=0;
    clearLabels();
}
}
