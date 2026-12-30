#pragma once
#include <cstdarg>

namespace mirror {
constexpr U LUCIA = 0xF5244559, SALON = 0x1546FB62;
constexpr U HOME_ALT=0xE993EC0D, BARBER=0x50D3744E;
constexpr Cell MANAGER = 0x0ABB8E50;
inline void trace(const char* format, ...) {
    char body[480]{}, line[540]{};
    va_list args;
    va_start(args,format);
    std::vsnprintf(body,sizeof body,format,args);
    va_end(args);
    std::snprintf(line,sizeof line,"[Mirror] tick=%llu %s",GetTickCount64(),body);
    logLine(line);
}

// 1.0.2.1：按原始布局保留节点类型、标志和切换字段，名称由节点键查找。
struct List {
    Cell data;
    WORD count, capacity;
};
struct Node {
    U hash, kind;
    Cell flags, selector;
    List children, items;
};
struct Catalog {
    U id, reserved;
    List roots;
    Cell tail[2];
};
static_assert(sizeof(Catalog)==40 && sizeof(Node)==56 && offsetof(Node,children)==0x18 && offsetof(Node,items)==0x28);

struct Sources {
    List home{},salon{},jason{},barber{};
    bool find(List list) {
        home=salon=jason=barber={};
        if (!list.data || !list.count || list.count>4096) return false;
        for (U i=0; i<list.count; ++i) {
            Catalog cat{};
            if (!meditation::copyField(list.data+i*sizeof(Catalog),cat)) return false;
            if (cat.id==LUCIA) home=cat.roots;

            if (cat.id==SALON) salon=cat.roots;
            if (cat.id==HOME_ALT) jason=cat.roots;
            if (cat.id==BARBER) barber=cat.roots;
        }
        return (home.count==1 && home.data && salon.count==1 && salon.data) ||
            (jason.count==1 && jason.data && barber.count==1 && barber.data);
    }
};
}
