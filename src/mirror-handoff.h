#pragma once

namespace mirror {
// 控制器对象 +0x168 配置、+0x170 类型。门店由 Destination 精确匹配；
// 家庭镜子按原生 8c1ff4 的判定 (kind & 0x32) == 0x32，兼容两位角色各自的名称哈希。
struct ControllerView {
    Cell slots[0x188/8]{};
    bool read(Cell self) {
        U type{};
        return self && shopType(self,type) && type==0x2B93 &&
            meditation::copyField(self+8,slots);
    }
    bool matches(bool home,Destination target={}) const {
        if (home) return (U(slots[46])&0x32u)==0x32u;
        return slots[45]==target.config() && slots[46]==target.kind();
    }
    bool managerMatches(bool home,Destination target={}) const {
        const Cell menu=slots[0xE0/8];
        U type{};
        MenuFields fields{};
        return menu && shopType(menu,type) && type==0xD79 &&
            meditation::copyField(menu+8,fields) &&
            (home ? homeCatalog(fields.catalog) && fields.store==0 : fields.catalog==target.catalog() && fields.store==target.stock()) &&
            fields.callback==slots[0xA8/8];
    }
    bool bound(bool home,Destination target={}) const {
        if (!matches(home,target) || !slots[32] || !managerMatches(home,target)) return false;
        Cell service{};
        return meditation::copyField(slots[28]+8,service) && service==slots[48];
    }
};
}
