#pragma once

namespace mirror {
// 08d17348:8e48fa → 9696ec。偏移相对对象数据区，外部读取还要跳过 8 字节 GC 头。
struct TradeSnapshot {
    Cell fields[0xC0/8]{};

    bool read(Cell object) {
        return selectionType(object)==0x535D && meditation::copyField(object+8,fields);
    }

    // 场景、模型和管理器共同确定归属。配置独立对照，不按预期值过滤掉异常样本。
    bool belongs(const ControllerView& view) const {
        return view.slots[32] && view.slots[13] && view.slots[28] &&
            fields[7]==view.slots[32] && fields[8]==view.slots[13] && fields[14]==view.slots[28];
    }

    void report(Cell object,const ControllerView& view,U epoch) const {
        trace("trade candidate epoch=%u obj=%llX scene=%llX model=%llX manager=%llX refs=%d config=%016llX %016llX configMatch=%d bit02=%d",
            epoch,object,fields[7],fields[8],fields[14],int(belongs(view)),fields[1],fields[2],
            int(fields[1]==view.slots[45] && fields[2]==view.slots[46]),int((fields[2]&2)!=0));
        trace("trade links obj=%llX service=%llX callback=%llX payment=%llX paymentType=%X flags=%08X exit=%llX",
            object,fields[6],fields[3],fields[10],selectionType(fields[10]),U(fields[20]>>32),fields[23]);
    }
};

struct TradeProbe {
    U epoch{},seen{},attempts{},completed{};
    Cell candidate{},since{},next{};
    bool confirmed{},warned{};
    Cell started{};

    void inspect(const ControllerView& view,Cell now) {
        Cell unique{};
        U matches{};
        for (U i=0;i<context.tradeCount;++i) {
            const Cell object=context.trades[i];
            TradeSnapshot sample{};
            if (!sample.read(object)) {
                trace("trade stale obj=%llX",object);
                continue;
            }
            sample.report(object,view,epoch);
            if (!sample.belongs(view)) continue;
            unique=object;
            ++matches;
        }
        trace("trade scan epoch=%u self=%llX scene=%llX model=%llX manager=%llX config=%016llX %016llX candidates=%u matches=%u errors=%u",
            epoch,context.controller,view.slots[32],view.slots[13],view.slots[28],view.slots[45],
            view.slots[46],context.tradeCount,matches,context.errors);
        candidate=matches==1 && !context.errors && !context.tradeOverflow ? unique : 0;
        since=now;
    }

    // 651ff2 / 652036 将页面处理对象保存到 +38 结构的 +8。
    bool fromPage(const ControllerView& view) {
        const Cell page=view.slots[14];
        Cell model{},object{};
        TradeSnapshot sample{};
        if (selectionType(page)!=0x1892 || !meditation::copyField(page+8,model) ||
            model!=view.slots[13] || selectionType(model)!=0x1451 ||
            !meditation::copyField(page+8+0x40,object) || !sample.read(object) ||
            !sample.belongs(view) || sample.fields[1]!=view.slots[45] || sample.fields[2]!=view.slots[46] ||
            sample.fields[6]!=view.slots[48] || sample.fields[3]!=view.slots[21] ||
            epoch!=shopEpoch || !shopStarted || unboundEpoch==epoch) return false;
        candidate=object;
        confirmed=true;
        completed|=1;
        context.running=context.again=false;
        trace("trade direct epoch=%u page=%llX object=%llX",epoch,page,object);
        return true;
    }

    void step(Cell now) {
        const U current=shopEpoch.load();
        if (!shopStarted || !current) return;
        if (epoch!=current) {
            epoch=current;
            seen=attempts=0;
            candidate=next=0;
            confirmed=warned=false;
            started=now;
        }
        if (confirmed || now<next) return;
        ControllerView view{};
        const bool read=view.read(context.controller);
        const bool home=read && view.bound(true);
        if (home && fromPage(view)) return;
        if (!warned && (context.failed || now>=started+10000)) {
            warned=true;
            trace("trade unresolved epoch=%u round=%u errors=%u",epoch,context.rounds,context.errors);
        }
        if (context.running || context.failed) return;
        next=now+100;
        if (!home && (!read || !view.bound(false))) {
            if (attempts<2 && now<started+8000) {
                ++attempts;
                context.request();
            }
            return;
        }
        if (seen!=context.rounds) {
            seen=context.rounds;
            inspect(view,now);
        }
        if (!candidate) {
            if (attempts<2 && context.rounds<Context::MAX_ROUNDS) {
                ++attempts;
                context.request();
            }
            return;
        }
        if (now<since+150) return;
        TradeSnapshot sample{};
        SelectionSnapshot state{};
        if (!sample.read(candidate) || !sample.belongs(view) ||
            !readSelectionModel(view.slots[13],state) || current!=shopEpoch || !shopStarted) {
            trace("trade changed before confirmation epoch=%u obj=%llX",epoch,candidate);
            candidate=0;
            return;
        }
        confirmed=true;
        completed|=home ? 1u : 2u;
        trace("trade confirmed epoch=%u side=%s obj=%llX catalog=%08X node=%08X config=%016llX %016llX bit02=%d",
            epoch,home?"home":"store",candidate,state.catalog,state.key,sample.fields[1],sample.fields[2],
            int((sample.fields[2]&2)!=0));

    }
};
inline TradeProbe trade{};
}
