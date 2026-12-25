#pragma once
#include "mirror-live.h"
#include "runtime/input-block.h"

namespace mirror {
enum class LivePhase { Idle, Loading, Shopping, Returning, Restoring };
struct LiveSalon {
    LiveBinding binding{};
    Destination target{};
    LiveQuery query{};
    LivePhase phase{};
    U epoch{},failedEpoch{},checks{},hits{};
    Cell deadline{},next{};

    Trial* queryOwner{};
    Cell homeStarted{},storeStarted{};
    bool usedCompact{};

    bool releaseHomeTree() {
        if (!queryOwner) return true;
        auto* owner=queryOwner;
        if (!owner->exchangeRoot(Cell(&owner->compact.root),Cell(&owner->home))) {
            trace("home compact restore conflict slot=%llX",owner->slot);
            owner->compact.ready=false;
            queryOwner=nullptr;
            return false;
        }
        queryOwner=nullptr;
        return true;
    }

    Trial* activeTrial() const { return target.home==LUCIA ? trial : jasonTrial; }
    U expectedRows() const { return activeTrial() ? activeTrial()->home.children.count : 0; }

    bool startHome(Cell now,const MenuFields& menu) {
        homeStarted=now;
        usedCompact=false;
        if (auto* owner=activeTrial(); owner && owner->compact.ready) {
            if (!owner->exchangeRoot(Cell(&owner->home),Cell(&owner->compact.root))) {
                trace("home compact install conflict slot=%llX",owner->slot);
                return false;
            }
            queryOwner=owner;
            usedCompact=true;
        }
        trace("home query compact=%d reduced=%u",int(usedCompact),queryOwner?queryOwner->compact.repeats:0u);
        if (!query.start(binding.manager,menu)) return false;
        phase=LivePhase::Restoring;
        return true;
    }

    // 64531B 将可选商品行的索引写入模型 +30。跨模块泛型列表按原生长度字段读取。
    U homeRowCount() const {
        Cell rows{};
        U length{};
        if (!meditation::copyField(binding.model+8+0x30,rows) || !rows || (rows&7) ||
            rows>=0x800000000000ULL || !meditation::copyField(rows+16,length) || length>65535) {
            trace("home row count unavailable model=%llX",binding.model);
            return 0;
        }
        trace("home rows=%u expected=%u compact=%d",length,expectedRows(),int(usedCompact));
        return length;
    }

    // 仅在家庭列表完整时定位。先同步模型，再让原生页面处理高亮和滚动。
    void restoreHomeFocus() const {
        constexpr U SELECT_ROW=0x78577E, PAGE_FOCUS=0x13BDC4;
        auto* owner=activeTrial();
        const U row=owner ? owner->position(target.index) : ~0u;
        if (!owner || row>=expectedRows() || target.index>=SHOP_COUNT || owner->entries[target.index].hash!=entryKey(target.index) ||
            owner->groups[row]!=Cell(&owner->entries[target.index])) {
            trace("home focus invalid store=%u",target.index);
            return;
        }
        const Cell select[]{binding.model,row};
        Cell ignored{};
        SelectionSnapshot selected{};
        if (!runtime::callScript(SALON_MODULE,SELECT_ROW,select,2,&ignored,0) ||
            epoch!=shopEpoch || !shopStarted || unboundEpoch==epoch ||
            !readSelectionModel(binding.model,selected) || selected.key!=target.root() ||
            selected.catalog!=target.home || selected.indexB!=row || selected.indexA!=0 ||
            selectionType(binding.page)!=0x1892) {
            trace("home focus selection failed row=%u actual=%u",row,selected.indexB);
            return;
        }
        // 主页只有一个分类，第二个位置参数为 0，与原生返回回调顺序一致。
        const Cell focus[]{binding.page,row,0};
        const BOOL ok=runtime::callScript(SALON_MODULE,PAGE_FOCUS,focus,3,&ignored,0);
        trace("home focus store=%08X row=%u pageOk=%d",entryKey(target.index),row,int(ok));
    }

    // 只复用完整的普通分类页。带动态分类、行数异常或无法读取时照常重建。
    bool canKeepCategories(const SelectionSnapshot& state) const {
        auto* owner=activeTrial();
        if (!owner || target.index>=SHOP_COUNT || !state.node || state.extra ||
            state.key!=entryKey(target.index) || state.catalog!=target.home) return false;
        const auto& entry=owner->entries[target.index];
        const U rowCount=entry.children.count;
        if (!rowCount || rowCount>32 || entry.hash!=state.key || state.indexB>=rowCount ||
            entry.children.data!=Cell(owner->branches[target.index])) return false;
        Cell list{};
        U length{};
        if (!meditation::copyField(state.model+8+0x30,list) || !list || (list&7) ||
            !meditation::copyField(list+16,length) || length!=rowCount) return false;
        for (U i=0;i<rowCount;++i) {
            Node row{};
            if (!meditation::copyField(owner->branches[target.index][i],row) ||
                row.kind!=ROW_KIND || row.hash==CREATIVE) return false;
        }
        return true;
    }

    bool busy() const { return phase!=LivePhase::Idle; }

    // 78567D(model,1) 经 64531B 重筛当前节点，跳过额外的光标回调。
    // 不替换节点或重建控制器，保留原生返回栈。
    bool rebuild(bool home,const SelectionSnapshot& state,const MenuFields& menu) const {
        constexpr U REBUILD_CURRENT=0x78567D;
        U route{};
        if (state.nodeType!=0x2E1C || state.key!=(home?target.root():entryKey(target.index)) || state.extra ||
            state.catalog!=target.home || menu.catalog!=(home?target.home:target.catalog()) ||
            menu.store!=(home?0u:target.stock()) ||
            menu.service!=binding.service || menu.callback!=binding.callback ||
            selectionType(binding.page)!=0x1892 ||
            !meditation::copyField(binding.page+8+0x48,route) || route!=LIST_ROUTE ||
            epoch!=shopEpoch || !shopStarted || unboundEpoch==epoch) {
            trace("live rebuild refused home=%d key=%08X route=%08X catalog=%08X store=%08X",
                int(home),state.key,route,menu.catalog,menu.store);
            return false;
        }
        if (!home && canKeepCategories(state)) {
            trace("store keep categories key=%08X rows=%u generation=%u",state.key,
                U(activeTrial()->entries[target.index].children.count),menu.padding);
            return true;
        }
        const Cell args[]{binding.model,1};
        Cell ignored{};
        const BOOL ok=runtime::callScript(SALON_MODULE,REBUILD_CURRENT,args,2,&ignored,0);
        SelectionSnapshot after{};
        const bool same=ok && epoch==shopEpoch && shopStarted && unboundEpoch!=epoch &&
            readSelectionModel(binding.model,after) && after.catalog==state.catalog &&
            after.node==state.node && after.key==state.key;
        trace("live rebuild home=%d generation=%u ok=%d same=%d key=%08X index=%u/%u -> %u/%u",
            int(home),menu.padding,int(ok),int(same),after.key,state.indexA,state.indexB,
            after.indexA,after.indexB);
        return same;
    }

    void reset(const char* reason,bool failed=false) {
        trace("live end phase=%u epoch=%u reason=%s",U(phase),epoch,reason);
        if (!releaseHomeTree()) failed=true;
        usedCompact=false;
        if (binding.applied && !binding.restore()) failed=true;
        if (failed) {
            failedEpoch=epoch;
            showNotification(ui::text("切换未完成，请退出镜子","Switch incomplete. Exit mirror"));
        }
        watchedStock=0;
        phase=LivePhase::Idle;
        binding={};
        deadline=0;
    }

    void enter(Cell now) {
        const U current=shopEpoch.load();
        if ((!trial && !jasonTrial) || failedEpoch==current ||
            !sessionWatches || !shopStarted) return;
        ControllerView view{};
        SelectionSnapshot state{};
        if (!view.read(context.controller) || !view.bound(true) ||
            !readSelectionModel(view.slots[13],state) || !homeCatalog(state.catalog) ||
            !(state.catalog==LUCIA ? trial : jasonTrial) ||
            state.nodeType!=0x2E1C || shopIndex(state.key)>=SHOP_COUNT || state.extra ||
            !meditation::copyField(view.slots[14]+8+0x48,state.route) || state.route!=LIST_ROUTE) return;
        target={state.catalog,shopIndex(state.key)};
        if (activeTrial()->position(target.index)==~0u) return;
        epoch=current;
        if (!deadline) deadline=now+10000;
        next=0;
        if (now>=deadline) return reset("entry not ready",true);
        runtime::blockGameInput(3);
        if (!trade.confirmed || trade.epoch!=current) return;
        MenuFields menu{};
        if (!meditation::copyField(view.slots[28]+8,menu) || !LiveQuery::ready(menu) || !salonHost()) return;
        if (!binding.prepare(context.controller,trade.candidate,view,target) ||
            !readSelectionModel(binding.model,state) || state.key!=entryKey(target.index) || state.catalog!=target.home ||
            epoch!=shopEpoch || !shopStarted || !binding.apply()) return reset("entry changed",true);
        trace("live enter epoch=%u scene=%llX model=%llX manager=%llX trade=%llX",epoch,
            binding.scene,binding.model,binding.manager,binding.transaction);
        storeStarted=now;
        watchedStock=target.inventory();
        checks=storeChecks.load();
        hits=storeHits.load();
        if (!query.start(binding.manager,menu)) return reset("store query failed",true);
        phase=LivePhase::Loading;
        deadline=now+6000;
    }

    void step(Cell now,bool blocked) {
        if (!busy()) {
            if (!blocked && now>=next) {
                next=now+(trade.confirmed ? 0 : 35);
                if (epoch!=shopEpoch) deadline=0;
                enter(now);
            }
            return;
        }
        if (!shopStarted || epoch!=shopEpoch || unboundEpoch==epoch) return reset("detached");
        const bool home=phase==LivePhase::Returning || phase==LivePhase::Restoring;
        ControllerView view{};
        TradeSnapshot tx{};
        MenuFields menu{};
        SelectionSnapshot state{};
        if (!view.read(binding.owner) || !view.bound(home,target) || !tx.read(binding.transaction) ||
            !binding.matches(view,tx) || tx.fields[1]!=view.slots[45] || tx.fields[2]!=view.slots[46] ||
            !meditation::copyField(binding.manager+8,menu) ||
            !readSelectionModel(binding.model,state))
            return reset("live identity changed",true);
        if (state.catalog!=target.home || (home && menu.catalog!=target.home)) return reset("unexpected page catalog",true);
        // 模型始终保留家庭目录，按当前节点识别返回。
        const bool returning=!home && state.nodeType==0x2E1C && state.key==target.root() && !state.extra;
        if (returning) {
            trace("live root epoch=%u catalog=%08X phase=%u",epoch,state.catalog,U(phase));
            if (!blocked) runtime::blockGameInput(3);
            if (phase==LivePhase::Loading && !query.done(menu)) {
                if (now>=deadline) reset("return during query timeout",true);
                return;
            }
            if (!binding.restore()) return reset("restore conflict",true);
            phase=LivePhase::Returning;
            deadline=now+6000;
            return;
        }
        if (phase==LivePhase::Shopping) return;
        if (now>=deadline) return reset("query timeout",true);
        if (!blocked) runtime::blockGameInput(3);
        if (phase==LivePhase::Returning) {
            if (blocked || !LiveQuery::ready(menu) || !salonHost()) return;
            if (state.key!=target.root() || state.extra || !startHome(now,menu))
                return reset("home query failed",true);
            return;
        }
        if (!query.done(menu)) return;
        // 查询一完成即恢复完整目录，即使宿主暂停，也不能把精简目录带入页面重建。
        if (!releaseHomeTree()) return reset("home restore conflict",true);
        if (blocked || !salonHost()) return;
        trace("live ready home=%d scene=%llX node=%08X generation=%u bit02=%d",
            int(home),binding.scene,state.key,menu.padding,int((tx.fields[2]&2)!=0));
        if (!home) {
            const U tested=storeChecks.load()-checks,accepted=storeHits.load()-hits;
            trace("live inventory store=%08X checks=%u allowed=%u elapsed=%llums",target.stock(),tested,accepted,now-storeStarted);
            if (!tested || !accepted) return reset("no verified stock",true);
        }
        if (!rebuild(home,state,menu)) return reset("menu rebuild failed",true);
        if (home) {
            trace("home elapsed=%llums compact=%d",now-homeStarted,int(usedCompact));
            const U rows=homeRowCount();
            if (usedCompact && rows<expectedRows()) {
                // 本次加载期间禁用精简路径，下一帧用完整目录重新查询，最多补救一次。
                if (auto* owner=activeTrial()) owner->compact.ready=false;
                trace("home compact incomplete, retry full");
                phase=LivePhase::Returning;
                deadline=now+6000;
                return;
            }
            if (rows==expectedRows()) restoreHomeFocus();
            return reset("home ready");
        }
        phase=LivePhase::Shopping;
    }
};
inline LiveSalon liveSalon{};
}
