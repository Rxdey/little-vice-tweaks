#pragma once
#include <atomic>
#include "mirror-stores.h"

namespace mirror {
// 共享店名键，首次访问顺序跨角色、跨存档保留。设置重置不影响记录文件。
struct VisitBook {
    U order[SHOP_COUNT]{},last{};
    wchar_t path[MAX_PATH]{};

    static void name(U index,wchar_t (&key)[12]) {
        swprintf_s(key,L"%08X",STORES[index].label);
    }

    void load() {
        if (settings::dataDirectory.empty() ||
            _snwprintf_s(path,MAX_PATH,_TRUNCATE,L"%ls\\salon.ini",settings::dataDirectory.c_str())<0) {
            path[0]=0;
            trace("invalid salon visit path");
            return;
        }
        readOrders();
    }

    void readOrders() {
        last=0;
        for (U i=0;i<SHOP_COUNT;++i) {
            wchar_t key[12]{};
            name(i,key);
            U value=GetPrivateProfileIntW(L"Visited",key,0,path);
            if (value>SHOP_COUNT) { trace("invalid visit order store=%u",i); value=0; }
            order[i]=value;
            last=std::max(last,value);
        }
    }

    bool remember(U index) {
        if (index>=SHOP_COUNT || order[index] || !path[0]) return false;
        wchar_t key[12]{},value[16]{};
        name(index,key);
        swprintf_s(value,L"%u",last+1);
        if (last>=SHOP_COUNT || !WritePrivateProfileStringW(L"Visited",key,value,path)) {
            trace("visit save failed store=%u error=%lu",index,GetLastError());
            return false;
        }
        order[index]=++last;
        trace("visit saved label=%08X order=%u",STORES[index].label,last);
        return true;
    }

    U arrange(U (&ids)[SHOP_COUNT],bool limited) const {
        U n{};
        std::wstring names[SHOP_COUNT];
        for (U i=0;i<SHOP_COUNT;++i) {
            if (limited && !order[i]) continue;
            ids[n++]=i;
            if (limited) continue;
            char label[512]{};
            const char* title=i==0 ? TITLES[0].get() :
                (textLabelGet(STORES[i].label,label,sizeof label)>0 && label[0] ? label : STORES[i].fallback);
            wchar_t wide[512]{};
            if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,title,-1,wide,512)) {
                trace("salon name conversion failed index=%u",i);
                const std::string fallback=STORES[i].fallback;
                names[i].assign(fallback.begin(),fallback.end());
            } else names[i]=wide;
        }
        std::sort(ids,ids+n,[&](U a,U b) {
            if (limited) return order[a]==order[b] ? a<b : order[a]<order[b];
            const int cmp=CompareStringEx(settings::current.english ? L"en-US" : L"zh-CN",
                NORM_IGNORECASE,names[a].c_str(),-1,names[b].c_str(),-1,nullptr,nullptr,0);
            if (!cmp) { trace("salon sort failed error=%lu",GetLastError()); return names[a]<names[b]; }
            return cmp==CSTR_EQUAL ? a<b : cmp==CSTR_LESS_THAN;
        });
        return n;
    }
};
inline VisitBook visits{};

// 实体店可能先绑定页面再查询库存。三个信号只在同一轮开店内组合。
struct VisitSignals {
    static constexpr Cell WINDOW=10000;
    U candidate=SHOP_COUNT,inventory{},catalog{},source{},route{};
    Cell stockAt{},homeAt{},boundAt{},catalogAt{},listAt{};
    bool mixed{},bound{},consumed{},mirrorSession{};
    void stock(U kind,U key,Cell now) {
        if (consumed || (kind!=SALON && kind!=BARBER) || !key) return;
        if (!bound && now-stockAt>2000) { candidate=SHOP_COUNT; mixed=false; }
        inventory=key;
        source=kind;
        for (U i=0;i<SHOP_COUNT;++i) {
            if ((kind==SALON ? STORES[i].female : STORES[i].male)!=key) continue;
            if (candidate!=SHOP_COUNT && candidate!=i) mixed=true;
            candidate=i;
            stockAt=now;
            return;
        }
    }
    void bind(Cell now) {
        if (bound) return;
        const bool fresh=catalogAt && now-catalogAt<=WINDOW && catalog==source;
        if (!stockAt || now-stockAt>(fresh ? WINDOW : 2000)) {
            candidate=SHOP_COUNT;
            mixed=false;
        }
        mirrorSession=homeAt && now-homeAt<=2000 && homeAt>=catalogAt;
        bound=true;
        boundAt=now;
    }
    U take(Cell now) {
        if (!bound || consumed || !listAt || mixed || mirrorSession || candidate>=SHOP_COUNT ||
            now-boundAt>WINDOW || (catalogAt && now-catalogAt<=WINDOW && catalog!=source)) return SHOP_COUNT;
        consumed=true;
        return candidate;
    }
    U opened(Cell now) {
        if (!bound) return SHOP_COUNT;
        listAt=now;
        return take(now);
    }
};
inline VisitSignals signals{},visitSummary{};
inline SRWLOCK visitLock=SRWLOCK_INIT;
inline std::atomic<bool> tracking{},summaryReady{};
inline std::atomic<U> pendingVisit{SHOP_COUNT};

// 原生监听来自不同线程。只在主线程输出诊断、写文件。
inline void queueVisit(U index) {
    if (index<SHOP_COUNT) pendingVisit=index;
}
inline void reportVisit() {
    if (!summaryReady.load()) return;
    AcquireSRWLockExclusive(&visitLock);
    const auto state=visitSummary;
    summaryReady=false;
    ReleaseSRWLockExclusive(&visitLock);
    const char* reason=state.consumed ? "matched" : state.mirrorSession ? "mirror" :
        !state.listAt ? "no list" : state.mixed ? "mixed" :
        state.candidate>=SHOP_COUNT ? "no matching inventory" : "catalog or timing";
    trace("visit end reason=%s catalog=%08X source=%08X inventory=%08X route=%08X stockAt=%llu bind=%llu list=%llu",
        reason,state.catalog,state.source,state.inventory,state.route,state.stockAt,state.boundAt,state.listAt);
}
}
