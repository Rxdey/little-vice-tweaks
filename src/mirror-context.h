#pragma once

namespace mirror {
inline bool catalogKey(U key) {
    return key==LUCIA || key==HOME_ALT || key==SALON || key==BARBER || key==NAIL_SALON;
}

// 与冥想相同的 GC 类型表校验。只从已验证的脚本对象读取字段，不调用构造函数。
inline bool shopType(Cell object,U& type) {
    Cell header{},program{},table{};
    U module{};
    if (!meditation::copyField(object,header)) return false;
    const Cell record=header & 0x00FFFFFFFFFFFFFFULL;
    return record>=65536 && record<0x800000000000ULL &&
        meditation::copyField(record+0x50,program) && program>=65536 && program<0x800000000000ULL &&
        meditation::copyField(program+0x10,module) && module==0x08D17348 &&
        meditation::copyField(record+0x1C,type) && type<65536 &&
        meditation::copyField(program+0x30,table) && table>=65536 && table<0x800000000000ULL &&
        table+type*0x88ULL==record;
}

struct MenuFields {
    Cell service;
    U catalog, store;
    Cell fields[9];
    U flags, padding;
    Cell callback;
};
static_assert(offsetof(MenuFields,flags)==0x58 && offsetof(MenuFields,callback)==0x60);

struct Context {
    struct Range { Cell base,bytes; };
    Range ranges[2]{};
    Cell menus[16]{},cursor{};
    static constexpr U MAX_ROUNDS=12;
    Cell trades[32]{};
    U tradeCount{};
    bool tradeOverflow{};
    Cell controller{};
    bool searched{};
    U space{},found{},owners{},rounds{},errors{},controllers{};
    bool running{},reverse{},again{},failed{},matched{},controllerPass{},initial{};

    void request() {
        if (failed || rounds>=MAX_ROUNDS) return;
        if (running) { again=true; return; }
        // 仅在采样中发生目录或绑定事件后分帧读取两个脚本堆，范围同 instance-search.h。
        const Cell image=Cell(getGameBase());
        ranges[0]={0,2*1024*1024};
        ranges[1]={0,16*1024*1024};
        if (getGameVersion()!=1794606036 || !image || image>=0x800000000000ULL-0xABCE200 ||
            !meditation::copyField(image+0xABCE178,ranges[0].base) ||
            !meditation::copyField(image+0xABCE1E8,ranges[1].base)) {
            failed=true;
            trace("context heap unavailable");
            return;
        }
        for (auto r:ranges) if (r.base<65536 || r.base>=0x800000000000ULL-r.bytes || (r.base&7)) {
            failed=true;
            trace("context invalid heap");
            return;
        }
        tradeCount=0;
        tradeOverflow=false;
        running=true;
        reverse=again=controllerPass=false;
        space=found=owners=errors=controllers=0;
        cursor=0;
        trace("context round=%u",++rounds);
    }

    // 08d17348:85f28c 保存 arg1/2/5/4/3。flags 可能已经被构造函数修改。
    void menuAt(Cell object) {
        U type{};
        MenuFields m{};
        if (found>=std::size(menus) || !shopType(object,type) ||
            !meditation::copyField(object+8,m) || !catalogKey(m.catalog)) return;
        if (type==0x1451) {
            trace("catalog-model obj=%llX catalog=%08X arg2=%llX",object,m.catalog,m.service);
            return;
        }
        trace("menu-candidate obj=%llX type=%X service=%llX catalog=%08X field0C=%08X flags=%08X callback=%llX",
            object,type,m.service,m.catalog,m.store,m.flags,m.callback);
        if (type==0xD79) menus[found++]=object;
    }

    // 8c1e2a 将构造结果放入上层对象 +E0。通过反向引用补齐上下文及第六个参数。
    void ownerAt(Cell object,Cell menu) {
        U type{},childType{};
        MenuFields current{};
        Cell child{},data[0x188/8]{};
        if (!shopType(object,type) || !shopType(menu,childType) || childType!=0xD79 ||
            !meditation::copyField(menu+8,current) || !catalogKey(current.catalog) ||
            !meditation::copyField(object+8,data) || data[0xE0/8]!=menu ||
            !meditation::copyField(object+8+0xE0,child) || child!=menu) return;
        ++owners;
        // 比较构造时传入的字段与当前子对象，保留不吻合的样本用于判断对象是否已切换。
        const bool consistent=current.service==data[0x180/8] && current.callback==data[0xA8/8] &&
            current.store==U(data[0x168/8]);
        matched|=consistent;
        if (consistent && type==0x2B93 && data[32] &&
            (current.catalog==LUCIA || current.catalog==HOME_ALT || current.catalog==SALON || current.catalog==BARBER)) controller=object;
        trace("owner-check menu=%llX catalog=%08X consistent=%d",menu,current.catalog,int(consistent));
        trace("owner obj=%llX type=%X menu=%llX arg1=%llX arg3=%llX arg6=%llX field168=%08X",
            object,type,menu,data[0x180/8],data[0xA8/8],data[0xB0/8],U(data[0x168/8]));
        for (U i=0x110/8;i<0x170/8;i+=4)
            trace("owner=%llX +%03X %016llX %016llX %016llX %016llX",
                object,i*8,data[i],data[i+1],data[i+2],data[i+3]);
        trace("owner=%llX +170 %016llX",object,data[0x170/8]);
    }

    void chunk() {
        static Cell words[1024*1024/8];
        const auto r=ranges[space];
        const Cell start=r.base+cursor;
        MEMORY_BASIC_INFORMATION region{};
        if (!VirtualQuery(reinterpret_cast<void*>(start),&region,sizeof region)) {
            trace("context query error=%u",U(GetLastError()));
            ++errors;
            cursor=r.bytes;
            return;
        }
        const Cell end=Cell(region.BaseAddress)+region.RegionSize;
        const Cell size=std::min<Cell>({controllerPass ? 65536ULL : sizeof words,r.bytes-cursor,end-start});
        cursor+=size;
        if (region.State!=MEM_COMMIT || (region.Protect&(PAGE_NOACCESS|PAGE_GUARD))) return;
        SIZE_T copied{};
        if (!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(start),words,size,&copied) || copied!=size) {
            trace("context read failed error=%u bytes=%llu",U(GetLastError()),Cell(copied));
            ++errors;
        }
        if (controllerPass) {
            for (Cell i=0;i<copied/8;++i) {
                const Cell header=words[i] & 0x00FFFFFFFFFFFFFFULL;
                if (header<65536 || header>=0x800000000000ULL || (header&7)) continue;
                const Cell obj=start+i*8;
                U type{};
                if (!shopType(obj,type) || type!=0x2B93) continue;
                Cell data[0x188/8]{}, typeData[0x88/8]{};
                if (obj+8+sizeof data>r.base+r.bytes || !meditation::copyField(obj+8,data) ||
                    !meditation::copyField(header,typeData)) {
                    trace("controller read failed obj=%llX",obj);
                    continue;
                }
                ++controllers;
                controller=obj;
                trace("controller obj=%llX type=%X record=%llX menu=%llX service=%llX config=%016llX %016llX",
                    obj,type,header,data[0xE0/8],data[0x180/8],data[0x168/8],data[0x170/8]);
                for (U j=0;j<std::size(typeData);j+=4) {
                    const U remain=U(std::size(typeData))-j;
                    trace("type-record +%02X %016llX %016llX %016llX %016llX",
                        j*8,typeData[j],remain>1?typeData[j+1]:0,remain>2?typeData[j+2]:0,remain>3?typeData[j+3]:0);
                }
            }
            return;
        }
        const Cell offset=reverse ? 0xE8 : 0x10;
        for (Cell i=0;i<copied/8;++i) {
            const Cell v=words[i];
            if (reverse ? (v<65536 || v>=0x800000000000ULL || (v&7) ||
                std::find(menus,menus+found,v)==menus+found) : !catalogKey(U(v))) continue;
            // 同一轮反向扫描同时定位引用该管理器的 535D，避免额外全堆扫描。
            if (reverse && start+8*i>=r.base+0x78) {
                const Cell tradeObject=start+8*i-0x78;
                U type{};
                if (tradeObject+0xC8<=r.base+r.bytes && shopType(tradeObject,type) && type==0x535D) {
                    if (tradeCount<std::size(trades)) trades[tradeCount++]=tradeObject;
                    else if (!tradeOverflow) {
                        tradeOverflow=true;
                        trace("trade candidate limit reached");
                    }
                }
            }
            if (start+8*i<r.base+offset) continue;
            const Cell obj=start+8*i-offset;
            if (obj+(reverse ? 0x190 : 8+sizeof(MenuFields))>r.base+r.bytes) continue;
            if (reverse) ownerAt(obj,v);
            else menuAt(obj);
        }
    }

    void step() {
        if (!running) return;
        chunk();
        if (cursor<ranges[space].bytes) return;
        cursor=0;
        if (++space<2) return;
        space=0;
        if (controllerPass) {
            searched=true;
            trace("controller search done count=%u readErrors=%u",controllers,errors);
            running=false;
            if (again) request();
            return;
        }
        if (!reverse && found) { reverse=true; return; }
        if (initial) {
            initial=false;
            controllerPass=true;
            trace("controller search started");
            return;
        }
        trace("context done menus=%u owners=%u readErrors=%u",found,owners,errors);
        running=false;
        if (again) request();
    }
};
inline Context context{};
}
