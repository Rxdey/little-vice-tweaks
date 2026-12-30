#pragma once
#include <array>
#include <bit>
#include "mirror-catalog.h"
#include "mirror-trial.h"
#include <cstring>

namespace mirror {
constexpr Cell ENTRIES = 0x5A40EA054C33F259, TREE = 0xFFE079C8E451C6C2;
constexpr Cell BIND = 0x6798EC4CB000A1CB, UNBIND = 0xEA985A67AAF84F7A;
constexpr U SHOP = 0x4CE02008;
constexpr U NAIL_SALON = 0x817A7937;
}
#include "mirror-context.h"
namespace mirror {
// 预取也会触发目录查询，必须同时看到 SHOP 绑定。
inline std::atomic<Cell> shopStarted{};
inline std::atomic<U> shopEpoch{},unboundEpoch{},storeChecks{},storeHits{};

inline std::atomic<Cell> watchedStock{},lastHomeQuery{};
inline bool sessionWatches{};
inline void observeShop(Cell id,U key,U,Cell now) {
    if (key!=SHOP) return;
    if (id==UNBIND) { unboundEpoch=shopEpoch.load(); shopStarted=0; }
    if (id==BIND) {
        ++shopEpoch;
        shopStarted=now;
    }
}
inline void observe(Cell id,const Cell* args,int argc,const Cell* ret) {
    if (!args || argc<1) return;
    const U key=U(args[0]);
    const U value=argc>1 ? U(args[1]) : 0;
    // 回调内只传递门店编号，保存操作留给脚本线程。
    if (tracking.load() && (id==BIND || id==UNBIND || id==ENTRIES || id==TREE || id==SOURCE_MEMBER)) {
        AcquireSRWLockExclusive(&visitLock);
        const Cell now=GetTickCount64();
        if (id==UNBIND && key==SHOP) {
            signals={};
        } else if (id==BIND && key==SHOP) signals.bind(now);
        else if (id==ENTRIES || id==TREE) {
            if (homeCatalog(key)) {
                signals.homeAt=now;
                if (signals.bound) signals.mirrorSession=true;
            } else if (key==SALON || key==BARBER) {
                signals.catalog=key;
                signals.catalogAt=now;
            }
        } else if (id==SOURCE_MEMBER && argc==5 && !watchedStock.load()) {
            signals.stock(value,U(args[2]),now);
        }
        ReleaseSRWLockExclusive(&visitLock);
    }
    if (id==BIND || id==UNBIND)
        observeShop(id,key,value,GetTickCount64());
    if ((id==TREE || id==ENTRIES) && homeCatalog(key)) lastHomeQuery=GetTickCount64();
    if (id==SOURCE_MEMBER && argc==5 && ret) {
        const Cell stock=watchedStock.load();
        if (stock && value==U(stock) && U(args[2])==U(stock>>32)) {
            ++storeChecks;
            if (U(ret[0])==1) ++storeHits;
        }
    }
}

using Link = bool(*)(U,U);
inline Link originalLink{};
inline bool link(U app,U route) {
    const bool accepted = originalLink(app,route);
    if (app==SHOP) {
        if (tracking.load() && accepted) {
            AcquireSRWLockExclusive(&visitLock);
            signals.route=route;
            if (route==0x8407A6EC && !watchedStock.load()) queueVisit(signals.opened(GetTickCount64()));
            ReleaseSRWLockExclusive(&visitLock);
        }
    }
    return accepted;
}

}
#include "mirror-launch.h"
#include "mirror-handoff.h"
#include "mirror-selection.h"
#include "mirror-trade.h"
#include "mirror-live-session.h"

namespace mirror {
inline void unloadSalon() {
    if (liveSalon.busy()) liveSalon.reset("unload");
    detachCatalog();
}

inline void start(HMODULE module) {
    const Cell base=Cell(getGameBase());
    if (getGameVersion()!=1794606036 || !base) {
        trace("unsupported build");
        return;
    }
    if (settings::current.visitedOnly) visits.load();
    tracking=settings::current.visitedOnly;
    unloadHandlerRegister(module,unloadSalon);
    // NMVI 的商店跳转入口，先由 ViceHook 校验 1.0.2.1 函数头。失败仍可采集脚本事件。
    constexpr BYTE PREFIX[]{0x56,0x57,0x53,0x48,0x83,0xEC,0x40,0x89,0xD6,0x89,0xCF,0xE8};
    const bool hooked=runtime::installHook(module,reinterpret_cast<void*>(base+0x44D0A50),reinterpret_cast<void*>(link),
        reinterpret_cast<void**>(&originalLink),PREFIX,sizeof PREFIX)>0;
    if (!hooked) trace("shop route hook unavailable");
    sessionWatches=true;
    for (Cell id : {ENTRIES,TREE,BIND,UNBIND,SOURCE_MEMBER}) {
        if (nativeExists(id) && runtime::watchNative(id,observe)) continue;
        sessionWatches=false;
        trace("watch failed id=%016llX",id);
    }
}


// 只在家庭目录查询和菜单绑定同时出现后查找控制器。跨会话重新校验。
inline void runMirror(Cell now,bool blocked) {
    static U runningEpoch{};
    static Cell lastController{};
    const U current=shopEpoch.load();
    if (liveSalon.busy() && (!shopStarted || current!=liveSalon.epoch))
        liveSalon.step(now,blocked);
    if (!shopStarted || !current || !sessionWatches || (!trial && !jasonTrial)) return;
    if (current!=runningEpoch) {
        const Cell hint=lastHomeQuery.load(),started=shopStarted.load();
        if (!hint || hint+10000<started || now>started+12000) return;
        context={};
        trade={};
        runningEpoch=current;
        ControllerView cached{};
        if (lastController && cached.read(lastController) && cached.bound(true))
            context.controller=lastController;
        else context.request();
    }
    trade.step(now);
    if (!trade.confirmed && context.running) context.step();
    if (trade.confirmed) lastController=context.controller;
    liveSalon.step(now,blocked);
    if (!blocked && liveSalon.deadline && liveSalon.phase!=LivePhase::Shopping &&
        liveSalon.epoch==current) {
        drawRect(.745f,.895f,.217f,.052f,0x14111EED);
        drawText(ui::text("正在加载…","Loading..."),.765f,.907f,.021f,0xFFFFFFFF,0);
        drawRect(.745f,.945f,.217f*float(now%750)/750.f,.003f,0xFF719FFF);
    }
}

inline void updateAccess() {
    static bool dirty{};
    // 功能关闭时等镜子关闭后还原家庭目录并清除标签。
    if (!settings::current.salonEnabled && (trial || jasonTrial) &&
        !shopStarted && !liveSalon.busy()) {
        detachCatalog();
        return;
    }
    // 列表先到时等待库存批次结束，避免多家预取被当成第一家访问。
    if (tracking.load() && shopStarted && !watchedStock.load()) {
        AcquireSRWLockExclusive(&visitLock);
        const Cell now=GetTickCount64();
        if (signals.listAt && now-signals.stockAt>=150) queueVisit(signals.take(now));
        ReleaseSRWLockExclusive(&visitLock);
    }
    const bool limited=settings::current.visitedOnly;
    const bool changed=tracking.load()!=limited;
    if (!changed && !dirty && pendingVisit.load()==SHOP_COUNT) return;
    if (changed) {
        AcquireSRWLockExclusive(&visitLock);
        signals={};
        tracking=limited;
        ReleaseSRWLockExclusive(&visitLock);
        if (limited) visits.load();
        dirty=true;
    }
    const U index=pendingVisit.exchange(SHOP_COUNT);
    if (limited && index<SHOP_COUNT && visits.remember(index)) {
        dirty=true;
        showNotification(ui::text("家庭镜子已解锁新沙龙","New salon unlocked at home"));
    }
    // 等原生页面解绑，再撤下目录、调整顺序并重新发布。
    if (!dirty || shopStarted || liveSalon.busy()) return;
    dirty=false;
    for (auto* owner:{trial,jasonTrial}) {
        if (!owner) continue;
        if (!owner->swap(false)) { trace("salon reorder refused"); continue; }
        owner->arrange();
        if (!owner->swap(true)) trace("salon reorder publish failed");
    }
}

inline void step(Cell now,bool blocked=false) {
    updateAccess();
    if (sessionWatches && !shopStarted && !catalogSettled() && !blocked) {
        static Cell nextInstall{};
        if (now>=nextInstall) {
            nextInstall=now+1000;
            if (salonHost()) installCatalog(now,false);
        }
    }
    runMirror(now,blocked);
}
}
