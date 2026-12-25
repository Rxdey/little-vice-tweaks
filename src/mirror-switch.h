#pragma once

namespace mirror {
// 已打开的露西亚镜子。只保存标量字段，托管对象地址仅用于核对会话身份。
using ShopConfig=std::array<Cell,2>;
constexpr ShopConfig PIONEER{0x13FDB2E70F223451ULL,0x48627A1200000004ULL};
constexpr Cell PIONEER_ITEMS=(0x0F223451ULL<<32)|SALON;
constexpr U BUILD_TREE=0x87458E, REFRESH_VIEW=0x13BE01;
struct LiveShop {
    Cell owner{},scene{},manager{},model{},view{},source{};
    ShopConfig config{};
    Cell items{},modelKey{};
    bool same(const LiveShop& b) const {
        return owner==b.owner && scene==b.scene && manager==b.manager &&
            model==b.model && view==b.view && source==b.source;
    }
    bool read(Cell self) {
        U type{},mt{},vt{},dt{};
        Cell data[0x180/8]{};
        if (!self || !shopType(self,type) || type!=0x2B93 ||
            !meditation::copyField(self+8,data)) return false;
        owner=self;
        scene=data[0x100/8];
        manager=data[0xE0/8];
        model=data[0x68/8];
        view=data[0x70/8];
        source=data[0xB0/8];
        config={data[0x168/8],data[0x170/8]};
        Cell linked{},provider{};
        if (!scene || !source || !(data[0x88/8]&255) ||
            !manager || !shopType(manager,dt) || dt!=0xD79 ||
            !model || !shopType(model,mt) || mt!=0x1451 ||
            !view || !shopType(view,vt) || vt!=0x1892 ||
            !meditation::copyField(view+8,linked) || linked!=model ||
            !meditation::copyField(model+8,provider) || provider!=source ||
            !meditation::copyField(manager+16,items) ||
            !meditation::copyField(model+16,modelKey)) {
            trace("C2 invalid owner=%llX scene=%llX manager=%llX/%X model=%llX/%X view=%llX/%X linked=%llX source=%llX provider=%llX",
                self,scene,manager,dt,model,mt,view,vt,linked,source,provider);
            return false;
        }
        return true;
    }
};

template<class T> inline bool putValue(Cell address,const T& value) {
    SIZE_T bytes{};
    if (WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(address),&value,sizeof value,&bytes) &&
        bytes==sizeof value) return true;
    trace("C2 write failed error=%u bytes=%llu",U(GetLastError()),Cell(bytes));
    return false;
}

struct SwitchTrial {
    LiveShop home{};
    bool changed{};
    // 仅回写本次改过的标量。退出后不再调用已经解绑的视图。
    bool restoreValues() {
        if (!changed) return true;
        U type{};
        Cell manager{},items{};
        ShopConfig cfg{};
        if (!shopType(home.owner,type) || type!=0x2B93 ||
            !meditation::copyField(home.owner+8+0xE0,manager) ||
            !meditation::copyField(home.owner+8+0x168,cfg) ||
            (manager && manager!=home.manager)) {
            trace("C2 session changed, skip writes");
            return false;
        }
        bool ok=true;
        if (cfg==PIONEER) ok=putValue(home.owner+8+0x168,home.config);
        if (manager && shopType(manager,type) && type==0xD79 &&
            meditation::copyField(manager+16,items) && items==PIONEER_ITEMS)
            ok=putValue(manager+16,home.items) && ok;
        trace("C2 restore values ok=%d",int(ok));
        if (ok) changed=false;
        return ok;
    }
    bool rebuild(U key) {
        // 用游戏构造函数重建原有目录对象内的分类索引，保持视图引用和场景不变。
        const Cell args[]{home.model,key,home.source};
        Cell ignored{};
        trace("C2 rebuild key=%08X model=%llX view=%llX",key,home.model,home.view);
        if (captureFile && std::fflush(captureFile)) trace("C2 flush failed");
        if (!runtime::callScript(SALON_MODULE,BUILD_TREE,args,3,&ignored,0)) {
            trace("C2 build failed");
            return false;
        }
        LiveShop after{};
        if (!after.read(home.owner) || !home.same(after) || U(after.modelKey)!=key ||
            U(after.items)!=key) {
            trace("C2 verification failed key=%llX items=%llX",after.modelKey,after.items);
            return false;
        }
        if (!runtime::callScript(SALON_MODULE,REFRESH_VIEW,&after.view,1,&ignored,0)) {
            trace("C2 refresh failed");
            return false;
        }
        trace("C2 refresh returned key=%08X scene=%llX",key,after.scene);
        return true;
    }
    void toggleShop(Cell owner,bool allowed) {
        LiveShop current{};
        if (!allowed || callFailed || !salonHost() || !current.read(owner) ||
            (changed ? (!home.same(current) || current.config!=PIONEER || current.items!=PIONEER_ITEMS) :
            (current.items!=LUCIA || U(current.modelKey)!=LUCIA || (U(current.config[1])&0x32)!=0x32))) {
            trace("C2 skipped allowed=%d owner=%llX items=%llX model=%llX flags=%llX",
                int(allowed),owner,current.items,current.modelKey,current.config[1]);
            showNotification(ui::text("请在镜子主列表重试","Retry at the mirror main list"));
            return;
        }
        const bool entering=!changed;
        bool ok{};
        if (entering) {
            home=current;
            changed=true;
            ok=putValue(owner+8+0x168,PIONEER) && putValue(home.manager+16,PIONEER_ITEMS);
        } else ok=restoreValues();
        if (!ok || !rebuild(entering ? SALON : LUCIA)) {
            callFailed=true;
            restoreValues();
            showNotification(ui::text("目录实验失败，请重启游戏","Catalog trial failed, restart game"));
            return;
        }
        showNotification(entering ? ui::text("先锋时尚 · Alt+8 恢复","Salon · Alt+8 to restore") :
            ui::text("已请求恢复镜子目录","Mirror catalog requested"));
    }
};
inline SwitchTrial trialSwitch{};
}
