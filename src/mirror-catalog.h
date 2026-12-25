#pragma once
#include <cstdarg>

namespace mirror {
constexpr U LUCIA = 0xF5244559, SALON = 0x1546FB62;
constexpr U HOME_ALT=0xE993EC0D, BARBER=0x50D3744E;
constexpr Cell MANAGER = 0x0ABB8E50;
inline FILE* captureFile{};

inline void closeCapture() {
    if (captureFile && std::fclose(captureFile)) logLine("[Mirror] capture close failed");
    captureFile=nullptr;
}

inline void openCapture() {
    closeCapture();
    wchar_t path[MAX_PATH]{};
    if (settings::dataDirectory.empty()) {
        logLine("[Mirror] missing data directory");
        return;
    }
    const auto logs=settings::dataDirectory+L"\\logs";
    if (!settings::ensureDirectory(logs)) return;
    SYSTEMTIME t{};
    GetLocalTime(&t);
    if (_snwprintf_s(path,MAX_PATH,_TRUNCATE,
        L"%ls\\LittleViceTweaks-salon-%04u%02u%02u-%02u%02u%02u-%03u.log",
        logs.c_str(),U(t.wYear),U(t.wMonth),U(t.wDay),
        U(t.wHour),U(t.wMinute),U(t.wSecond),U(t.wMilliseconds))<0) {
        logLine("[Mirror] invalid capture path");
        return;
    }
    const auto error=_wfopen_s(&captureFile,path,L"wb");
    if (error) {
        char message[90]{};
        std::snprintf(message,sizeof message,"[Mirror] capture open failed errno=%d",error);
        logLine(message);
    }
}

inline void trace(const char* format, ...) {
    char body[480]{}, line[540]{};
    va_list args;
    va_start(args,format);
    std::vsnprintf(body,sizeof body,format,args);
    va_end(args);
    std::snprintf(line,sizeof line,"[Mirror] tick=%llu %s",GetTickCount64(),body);
    logLine(line);
    if (captureFile && std::fprintf(captureFile,"%s\n",line)<0) {
        logLine("[Mirror] capture write failed");
        closeCapture();
    }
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

struct Snapshot {
    int remaining = 256;
    bool walk(List list, U parent, int depth) {
        if (!list.count) return true;
        if (depth > 8 || list.count > remaining || !list.data) return false;
        for (U i=0; i<list.count; ++i) {
            Cell ptr{};
            Node node{};
            if (remaining <= 0 || !meditation::copyField(list.data+i*sizeof(Cell),ptr) ||
                !meditation::copyField(ptr,node) || !node.hash || (node.items.count && !node.items.data)) return false;
            --remaining;
            trace("depth=%d parent=%08X index=%u set=%08X kind=%08X flags=%llX switch=%llX children=%u items=%u",
                depth,parent,i,node.hash,node.kind,node.flags,node.selector,U(node.children.count),U(node.items.count));
            if (!walk(node.children,node.hash,depth+1)) return false;
        }
        return true;
    }
};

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
