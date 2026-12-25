#pragma once

namespace mirror {
// 只改已核对的标量，不重跑构造函数，也不保存或回写托管对象引用。
struct SalonField {
    Cell address{},home{},store{};
    bool exchange(Cell from,Cell to) const {
        MEMORY_BASIC_INFORMATION page{};
        if ((address&7) || !VirtualQuery(reinterpret_cast<void*>(address),&page,sizeof page) ||
            page.State!=MEM_COMMIT || page.Protect!=PAGE_READWRITE) return false;
        __try {
            return Cell(InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(address),
                LONG64(to),LONG64(from)))==from;
        } __except(EXCEPTION_EXECUTE_HANDLER) {
            trace("salon access error=%08X address=%llX",U(GetExceptionCode()),address);
            return false;
        }
    }
};

struct LiveBinding {
    Cell owner{},scene{},model{},page{},manager{},transaction{},service{},callback{};
    Cell homeConfig{},homeKind{};
    SalonField fields[5]{};
    U applied{};

    bool matches(const ControllerView& view,const TradeSnapshot& tx) const {
        return view.slots[32]==scene && view.slots[13]==model && view.slots[14]==page &&
            view.slots[28]==manager && view.slots[48]==service && view.slots[21]==callback &&
            tx.belongs(view) && tx.fields[6]==service && tx.fields[3]==callback;
    }

    bool prepare(Cell self,Cell object,const ControllerView& view,Destination target={}) {
        TradeSnapshot tx{};
        Cell key{};
        Cell inventory{};
        if (!homeCatalog(target.home) || target.index>=SHOP_COUNT ||
            !view.bound(true) || !meditation::copyField(view.slots[28]+16,inventory) ||
            inventory!=target.home || !tx.read(object) || !tx.belongs(view) ||
            tx.fields[1]!=view.slots[45] || tx.fields[2]!=view.slots[46] ||
            selectionType(view.slots[13])!=0x1451 || selectionType(view.slots[14])!=0x1892 ||
            !meditation::copyField(view.slots[13]+16,key) || U(key)!=target.home) return false;
        owner=self;
        transaction=object;
        scene=view.slots[32];
        model=view.slots[13];
        page=view.slots[14];
        manager=view.slots[28];
        service=view.slots[48];
        callback=view.slots[21];
        homeConfig=view.slots[45];
        homeKind=view.slots[46];
        if (!matches(view,tx)) return false;
        // 8c223d 创建页面时按家庭目录注册，651e4c 用模型目录查找分类回调。
        // 保留模型和返回栈的家庭目录，只有库存、控制器与交易使用门店配置。
        fields[0]={manager+16,target.home,target.inventory()};
        fields[1]={owner+8+0x168,homeConfig,target.config()};
        fields[2]={owner+8+0x170,homeKind,target.kind()};
        fields[3]={transaction+16,homeConfig,target.config()};
        fields[4]={transaction+24,homeKind,target.kind()};
        return true;
    }

    // 解绑后控制器可能已清空。逐个核对对象和原写入值，避免覆盖新会话。
    bool restore() {
        TradeSnapshot tx{};
        ControllerView view{};
        MenuFields menu{};
        const bool sameOwner=view.read(owner) && view.slots[32]==scene && view.slots[28]==manager;
        const bool sameTrade=tx.read(transaction) && tx.fields[7]==scene && tx.fields[8]==model &&
            tx.fields[14]==manager && tx.fields[6]==service && tx.fields[3]==callback;
        const bool sameManager=selectionType(manager)==0xD79 && meditation::copyField(manager+8,menu) &&
            menu.service==service && menu.callback==callback;
        bool ok=true;
        while (applied) {
            const U i=--applied;
            const bool valid=i>=3 ? sameTrade : i>=1 ? sameOwner :
                sameManager && (sameTrade || sameOwner || view.slots[28]==manager);
            const auto& field=fields[i];
            if (!valid || !field.exchange(field.store,field.home)) {
                trace("live restore skipped field=%u identity=%d",i,int(valid));
                ok=false;
            }
        }
        trace("live restore ok=%d scene=%llX",int(ok),scene);
        return ok;
    }

    bool apply() {
        while (applied<std::size(fields)) {
            const auto& field=fields[applied];
            if (!field.exchange(field.home,field.store)) {
                trace("live compare failed field=%u",applied);
                restore();
                return false;
            }
            ++applied;
        }
        return true;
    }
};

// 85f4ae 让游戏异步重新查库存。只清完成位，代次和任务引用由游戏维护。
struct LiveQuery {
    U generation{};
    static U status(const MenuFields& menu) { return U(menu.fields[5]>>32); }
    static bool ready(const MenuFields& menu) {
        return menu.fields[0] && !menu.fields[6] && !U(menu.fields[5]) && (status(menu)&11)==1;
    }
    bool start(Cell manager,const MenuFields& menu) {
        if (!ready(menu)) return false;
        generation=menu.padding;
        const Cell state=menu.fields[5];
        const SalonField flag{manager+8+0x38,state,state&~(Cell(1)<<32)};
        if (!flag.exchange(flag.home,flag.store)) {
            trace("live completion flag changed");
            return false;
        }
        const Cell args[]{manager,0};
        Cell result{};
        const BOOL ok=runtime::callScript(SALON_MODULE,0x85F4AE,args,2,&result,1);
        trace("live query manager=%llX generation=%u ok=%d result=%llX",manager,generation,int(ok),result);
        if (ok && result) return true;
        MenuFields after{};
        if (selectionType(manager)!=0xD79 || !meditation::copyField(manager+8,after) ||
            after.padding!=generation || after.fields[6] || !flag.exchange(flag.store,flag.home))
            trace("live query state rollback skipped");
        return false;
    }
    bool done(const MenuFields& menu) const {
        return menu.padding==generation+1 && !menu.fields[6] && (status(menu)&3)==1;
    }
};
}
