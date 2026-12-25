#pragma once
#include <array>
#include <bit>
#include <chrono>
#include "mirror-catalog.h"
#include "mirror-trial.h"
#include <cstring>

namespace mirror {
constexpr Cell ENTRIES = 0x5A40EA054C33F259, TREE = 0xFFE079C8E451C6C2;
constexpr Cell BIND = 0x6798EC4CB000A1CB, UNBIND = 0xEA985A67AAF84F7A;
constexpr Cell CONTROLLER = 0xA6F162820AC173A1, APP = 0x89ED4E3CEB6ADDBD;
constexpr U SHOP = 0x4CE02008, SHOP_CONTROLLER = 0x37A25411;
constexpr U NAIL_SALON = 0x817A7937;
constexpr Cell ITEM_TAG=0xA52A97A900A04A9F, ITEM_INFO=0x4023EC4D016F5443;
constexpr Cell ITEM_QUERY=0x7F60561B4C0BEB25, ITEM_FILTER=0xCD3C022E858E82B5;
constexpr U EXTRA_LIMIT=1800, MAX_EVENTS=12000;
}
#include "mirror-context.h"
namespace mirror {
constexpr Cell CAMERA_CREATE = 0x15B993B9A8320786, CAMERA_PARAMS = 0xD81D29F467466460;
constexpr Cell CAMERA_ACTIVE = 0x9EC7FF3778D6A435, CAMERA_INTERP = 0x783E537074EA51D6;
constexpr Cell CAMERA_RENDER = 0x1B6BD1B0CCD7EE98, CAMERA_DESTROY = 0x2802AEBAB1981F49;
constexpr Cell GAMEPLAY_CAM = 0xB7CB1BED799F158E, FINAL_COORD = 0x13D4BE90ACAD1FDA;
constexpr Cell CAPTURE_MS = 180000, CAMERA_SAMPLE_MS = 200;
struct Event {
    Cell tick;
    const char* name;
    U key,value,thread;
    Cell id,args[8],results[2];
    int argc,retc;
};
inline SRWLOCK lock = SRWLOCK_INIT;
inline std::atomic<bool> active{}, pending{};
inline std::atomic<Cell> lastQuery{}, detailUntil{};
inline Event queue[2048]{};
inline U stockEvents{},listKeys[32]{},listKeyCount{};
inline U count{}, lost{}, total{}, extra{}, suppressed{}, dropped{}, bindings{}, routes{}, catalogEvents{};
inline WORD previous{};
inline bool available{}, toggle{}, cameraAvailable{}, sawCatalog{}, sawRoute{};
inline Cell captureStart{}, nextCameraSample{}, nextFlush{};

// 监听独立于 Alt+9。关闭菜单后仍会预取目录，必须同时看到 SHOP 绑定。
inline std::atomic<Cell> shopStarted{};
inline std::atomic<U> shopEpoch{},unboundEpoch{},storeChecks{},storeHits{};

inline std::atomic<Cell> watchedStock{},lastHomeQuery{};
inline std::atomic<Cell> lastTickAt{};
inline bool sessionWatches{};
inline Cell nowUs() {
    return Cell(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}
inline void observeShop(Cell id,U key,U,Cell now) {
    if (key!=SHOP) return;
    if (id==UNBIND) { unboundEpoch=shopEpoch.load(); shopStarted=0; }
    if (id==BIND) {
        ++shopEpoch;
        shopStarted=now;
        trace("open bind epoch=%u",U(shopEpoch.load()));
    }
}

// 对照本机 data.rpf 的 shops_main 流程与脚本 08d17348:13be01。
inline const char* routeName(U key) {
    switch (key) {
    case 0x8407A6EC: return "to_list_view";
    case 0xE7B8062F: return "to_grid_view";
    case 0x66DB07CA: return "to_row_view";
    case 0x07B46012: return "to_point_view";
    case 0xEFD9668A: return "to_row_switch_view";
    default: return "other_route";
    }
}

// 工作线程只复制参数槽。高频商品查询单独限流，始终给菜单、镜头和退出事件留位置。
inline void record(const char* name,U key,U value=0,Cell id=0,const Cell* args=nullptr,
                   int argc=0,const Cell* ret=nullptr,bool detail=false) {
    if (!active || argc<0 || (argc && !args)) return;
    Event event{GetTickCount64(),name,key,value,GetCurrentThreadId(),id,{},{},argc,0};
    if (argc) std::copy_n(args,std::min(argc,8),event.args);
    if (ret) {
        // 8759e0 的 entries 返回两个槽，其他监听点仅复制首槽。
        event.retc=id==ENTRIES ? 2 : 1;
        std::copy_n(ret,event.retc,event.results);
    }
    AcquireSRWLockExclusive(&lock);
    if (active) {
        const bool stock=id==SOURCE_LIST || id==SOURCE_MEMBER;
        bool skip=false;
        if (id==SOURCE_LIST) {
            skip=listKeyCount==std::size(listKeys) ||
                std::find(listKeys,listKeys+listKeyCount,key)!=listKeys+listKeyCount;
            if (!skip) listKeys[listKeyCount++]=key;
        }
        if (skip || (stock && (stockEvents>=1024 || count>=1536)) ||
            (detail && (extra>=EXTRA_LIMIT || count>=128))) ++suppressed;
        else if (count<std::size(queue)) {
            queue[count++]=event;
            if (stock) ++stockEvents;
            if (detail) ++extra;
            pending=true;
        } else ++lost;
    }
    ReleaseSRWLockExclusive(&lock);
}

inline void observe(Cell id,const Cell* args,int argc,const Cell* ret) {
    if (!args || argc<1) return;
    const U key=U(args[0]);
    const U value=argc>1 ? U(args[1]) : 0;
    // 在调试日志开关之前采集。只在锁内传递门店编号，不在回调里做文件操作。
    if (tracking.load() && (id==BIND || id==UNBIND || id==ENTRIES || id==TREE || id==SOURCE_MEMBER)) {
        AcquireSRWLockExclusive(&visitLock);
        const Cell now=GetTickCount64();
        if (id==UNBIND && key==SHOP) {
            if (signals.bound) {
                visitSummary=signals;
                summaryReady=true;
            }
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
    if (!active) return;
    if (id==SOURCE_LIST || id==SOURCE_MEMBER) {
        if (id==SOURCE_MEMBER && (argc!=5 || (value!=SALON && value!=BARBER))) return;
        record(id==SOURCE_LIST ? "stock-list" : "stock-member",key,value,id,args,argc,ret);
        return;
    }
    const char* name=nullptr;
    if (id==ITEM_TAG || id==ITEM_INFO || id==ITEM_QUERY || id==ITEM_FILTER) {
        if (GetTickCount64()<=detailUntil)
            record(id==ITEM_TAG ? "tag" : id==ITEM_INFO ? "info" : id==ITEM_QUERY ? "query" : "filter",
                key,value,id,args,argc,ret,true);
        return;
    }
    if ((id==ENTRIES || id==TREE) && argc==3 && catalogKey(key))
        name=id==ENTRIES ? "entries" : "subsets";
    else if (id==CONTROLLER && argc==2 && key==SHOP_CONTROLLER) name="controller";
    else if (id==CAMERA_CREATE || id==CAMERA_PARAMS) name="camera-create";
    else if (id==CAMERA_ACTIVE) name="camera-active";
    else if (id==CAMERA_INTERP) name="camera-interp";
    else if (id==CAMERA_RENDER) name="camera-render";
    else if (id==CAMERA_DESTROY) name="camera-destroy";
    else if (key==SHOP) {
        if (id==BIND && argc==2) name="bind";
        if (id==UNBIND && argc==2) name="unbind";
        if (id==APP && argc==1) {
            const Cell now=GetTickCount64();
            const Cell before=lastQuery.exchange(now);
            if (!before || now>before+500) name="app";
        }
    }
    if (!name) return;
    if (id==BIND || id==TREE || id==ENTRIES) detailUntil=GetTickCount64()+12000;
    record(name,key,value,id,args,argc,ret);
}

using Link = bool(*)(U,U);
inline Link originalLink{};
inline bool link(U app,U route) {
    const bool accepted = originalLink(app,route);
    if (app==SHOP) {
        const Cell args[]{app,route},result=Cell(accepted);
        if (tracking.load() && accepted) {
            AcquireSRWLockExclusive(&visitLock);
            signals.route=route;
            if (route==0x8407A6EC && !watchedStock.load()) queueVisit(signals.opened(GetTickCount64()));
            ReleaseSRWLockExclusive(&visitLock);
        }
        record(routeName(route),route,U(accepted),0,args,2,&result);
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
inline void drain() {
    static Event batch[std::size(queue)];
    AcquireSRWLockExclusive(&lock);
    const U n = count;
    std::copy_n(queue,n,batch);
    count = 0;
    pending = false;
    const U skipped = lost;
    lost = 0;
    ReleaseSRWLockExclusive(&lock);
    dropped+=skipped;
    if (skipped) trace("dropped=%u",skipped);
    for (U i=0;i<n;++i) {
        const auto& e=batch[i];
        if ((!e.id && (e.argc==2 || !e.argc)) ||
            (e.id==ENTRIES && homeCatalog(e.key) && shopIndex(e.value)<SHOP_COUNT))
            selection.trigger(e.tick);
        if (!e.id && !e.argc) {
            const bool pad=std::strcmp(e.name,"pad")==0;
            const bool keyboard=std::strcmp(e.name,"navigation")==0;
            if (pad || keyboard) selection.nav.input(e.tick,
                pad ? (e.key&XINPUT_GAMEPAD_A)!=0 : e.key==VK_RETURN,
                pad ? (e.key&XINPUT_GAMEPAD_B)!=0 : e.key==VK_BACK || e.key==VK_ESCAPE);
        }
        if (e.id==TREE || e.id==ENTRIES) {
            ++catalogEvents;
            sawCatalog=true;
        }
        if (e.id==BIND) ++bindings;
        if (!e.id && e.argc==2 && e.value) {
            ++routes;
            sawRoute=true;
        }
        char slots[8*17+1]{};
        for (int j=0;j<std::min(e.argc,8);++j)
            std::snprintf(slots+j*17,18," %016llX",e.args[j]);
        trace("at=%llu tid=%u %s key=%08X value=%08X id=%016llX argc=%d args=%s retc=%d ret=%016llX %016llX",
            e.tick,e.thread,e.name,e.key,e.value,e.id,e.argc,slots,e.retc,e.results[0],e.results[1]);
    }
    total+=n;
}

inline void stop() {
    AcquireSRWLockExclusive(&lock);
    active=false;
    ReleaseSRWLockExclusive(&lock);
}

// 在短时采样内记录实际出画位置，用来与门店位置和镜头切换事件对照。
inline void cameraSample(Cell now) {
    if (!cameraAvailable || now<nextCameraSample) return;
    nextCameraSample=now+CAMERA_SAMPLE_MS;
    nativeInit(GAMEPLAY_CAM);
    const Cell* gameplay=nativeCall();
    const int mode=gameplay ? int(U(gameplay[0])!=0) : -1;
    nativeInit(FINAL_COORD);
    const Cell* position=nativeCall();
    if (!position) {
        trace("camera sample failed");
        cameraAvailable=false;
        return;
    }
    const auto coords=std::bit_cast<std::array<float,4>>(std::array<Cell,2>{position[0],position[1]});
    trace("camera-sample gameplay=%d x=%.2f y=%.2f z=%.2f",mode,coords[0],coords[1],coords[2]);
}

inline void finish(const char* reason) {
    // 手动采样的生命周期独立于镜子和交易。
    stop();
    if (pending) drain();
    trace("trade summary home=%d store=%d",int(trade.completed&1),int((trade.completed>>1)&1));
    trace("navigation summary entered=%u returned=%u inside=%d",selection.nav.entered,
        selection.nav.returned,int(selection.nav.inside));
    trace("selection summary samples=%u changes=%u errors=%u",selection.samples,selection.changes,selection.errors);
    trace("salon capture %s events=%u catalogs=%u binds=%u routes=%u dropped=%u details=%u suppressed=%u rounds=%u unfinished=%d",
        reason,total,catalogEvents,bindings,routes,dropped,extra,suppressed,context.rounds,int(context.running));
    closeCapture();
    showNotification(catalogEvents || bindings || routes ? ui::text("沙龙采样已结束","Salon capture ended") :
        ui::text("采样结束，未检测到菜单","Capture ended without menu events"));
}

inline void unloadCapture() {
    if (liveSalon.busy()) liveSalon.reset("unload");
    detachCatalog();
    stop();
    closeCapture();
}

inline void start(HMODULE module) {
    const Cell base=Cell(getGameBase());
    if (getGameVersion()!=1794606036 || !base) {
        trace("unsupported build");
        return;
    }
    if (settings::current.visitedOnly) visits.load();
    tracking=settings::current.visitedOnly;
    unloadHandlerRegister(module,unloadCapture);
    // NMVI 的商店跳转入口，先由 ViceHook 校验 1.0.2.1 函数头。失败仍可采集脚本事件。
    constexpr BYTE PREFIX[]{0x56,0x57,0x53,0x48,0x83,0xEC,0x40,0x89,0xD6,0x89,0xCF,0xE8};
    const bool hooked=runtime::installHook(module,reinterpret_cast<void*>(base+0x44D0A50),reinterpret_cast<void*>(link),
        reinterpret_cast<void**>(&originalLink),PREFIX,sizeof PREFIX)>0;
    U watches{};
    sessionWatches=true;
    for (Cell id : {ENTRIES,TREE,BIND,UNBIND,CONTROLLER,APP,CAMERA_CREATE,CAMERA_PARAMS,
        CAMERA_ACTIVE,CAMERA_INTERP,CAMERA_RENDER,CAMERA_DESTROY,ITEM_TAG,ITEM_INFO,ITEM_QUERY,ITEM_FILTER,
        SOURCE_LIST,SOURCE_MEMBER}) {
        if (nativeExists(id) && runtime::watchNative(id,observe)) ++watches;
        else {
            if (id==BIND || id==UNBIND || id==TREE || id==ENTRIES || id==SOURCE_MEMBER) sessionWatches=false;
            trace("watch failed id=%016llX",id);
        }
    }
    cameraAvailable=nativeExists(GAMEPLAY_CAM) && nativeExists(FINAL_COORD);
    available=hooked || watches!=0;
    trace("salon capture ready v23.1 link=%d watches=%u camera=%d",int(hooked),watches,int(cameraAvailable));
}

// 仅在手动采样窗口内记录导航键，供页面事件对时。
inline void navigation(DWORD key) {
    if (!active) return;
    if (key==VK_RETURN || key==VK_ESCAPE || key==VK_BACK || (key>=VK_LEFT && key<=VK_DOWN))
        record("navigation",key);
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
        selection={};
        runningEpoch=current;
        ControllerView cached{};
        if (lastController && cached.read(lastController) && cached.bound(true))
            context.controller=lastController;
        else context.request();
    }
    const Cell beforeWork=nowUs();
    trade.step(now);
    if (!trade.confirmed && context.running) context.step();
    if (trade.confirmed) lastController=context.controller;
    if (active) selection.sample(now);
    const Cell beforeLive=nowUs();
    liveSalon.step(now,blocked);
    const Cell afterLive=nowUs();
    if (afterLive-beforeWork>=4000)
        trace("open work=%lluus context=%lluus live=%lluus contextRunning=%d busy=%d",
            afterLive-beforeWork,beforeLive-beforeWork,afterLive-beforeLive,
            int(context.running),int(liveSalon.busy()));
    if (!blocked && liveSalon.deadline && liveSalon.phase!=LivePhase::Shopping &&
        liveSalon.epoch==current) {
        drawRect(.745f,.895f,.217f,.052f,0x14111EED);
        drawText(ui::text("正在加载…","Loading..."),.765f,.907f,.021f,0xFFFFFFFF,0);
        drawRect(.745f,.945f,.217f*float(now%750)/750.f,.003f,0xFF719FFF);
    }
}

inline void updateAccess() {
    static bool dirty{};
    reportVisit();
    // 功能关闭时等镜子关闭后还原家庭目录并清除标签。
    if (!settings::current.salonEnabled && (trial || jasonTrial) &&
        !shopStarted && !liveSalon.busy()) {
        detachCatalog();
        trace("salon detached");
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

inline void step(Cell now,WORD buttons,bool blocked=false) {
    const Cell prior=lastTickAt.exchange(now);
    if (prior && now>=prior && now-prior>=70)
        trace("open gap=%llums at=%llu",now-prior,now);
    updateAccess();
    const U launch=launchKey.exchange(0);
    if (sessionWatches && !shopStarted && !catalogSettled() && !blocked) {
        static Cell nextInstall{};
        if (now>=nextInstall) {
            nextInstall=now+1000;
            if (salonHost()) installCatalog(now,false);
        }
    }
    if (toggle) {
        toggle=false;
        if (!available) showNotification(ui::text("沙龙采样不可用","Salon capture unavailable"));
        else if (active) finish("ended");
        else {
            captureStart=now;
            nextCameraSample=0;
            nextFlush=now+1000;
            detailUntil=0;
            selection={};
            invokedAt=0;
            sawCatalog=sawRoute=false;
            total=extra=suppressed=dropped=bindings=routes=catalogEvents=stockEvents=listKeyCount=0;
            previous=buttons;
            lastQuery=0;
            openCapture();
            trace("salon capture started v23.1 lucia=%d jason=%d sessionWatches=%d",
                int(trial!=nullptr),int(jasonTrial!=nullptr),int(sessionWatches));
            active=true;
            showNotification(ui::text("v23.1 沙龙日志已开启","v23.1 salon logging enabled"));
        }
    }
    if (active && pending) drain();
    runMirror(now,blocked);
    if (launch) showNotification(ui::text("请直接照镜子选择门店","Select a store in the mirror"));
    if (!active) return;
    if (!liveSalon.busy() && !shopStarted && (total>=MAX_EVENTS || (captureStart && now-captureStart>=CAPTURE_MS))) {
        finish("limit or timeout");
        return;
    }
    if (invokedAt && now-invokedAt>=15000) {
        trace("launch after 15s binds=%u routes=%u catalogs=%u",bindings,routes,catalogEvents);
        invokedAt=0;
    }
    if (captureFile && now>=nextFlush) {
        nextFlush=now+1000;
        if (std::fflush(captureFile)) {
            logLine("[Mirror] capture flush failed");
            closeCapture();
        }
    }
    cameraSample(now);
    const WORD edge=WORD(buttons & ~previous & (XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B |
        XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN | XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT));
    previous=buttons;
    if (edge) record("pad",U(edge));
}
}
