#pragma once

#include <array>
#include <intrin.h>

// 参考 Kerosene v0.14.5-alpha 的 native_wardrobe.cpp（许可证见 licenses/Kerosene.txt）。
// 只在当前剧情线程查询，每次调用重新读取模块，读档后不复用旧指针。
namespace story {
constexpr U BUILD = 1794606036, HOST = 0x5B5EEFFE;
constexpr U SALON = 0x08D17348, RIDE = 0x0E8E47D1;
struct Context {
    Cell thread{}, program{};
    U length{};
};
struct Import {
    Cell program;
    U hash, statics;
    Cell reserved;
};
static_assert(sizeof(Import) == 24);

template<class T>
inline T read(Cell address) {
    T value{};
    if (address < 0x10000 || !ReadProcessMemory(GetCurrentProcess(),
        reinterpret_cast<const void*>(address), &value, sizeof value, nullptr)) return {};
    return value;
}

// 仅接受当前版本的剧情宿主及其直接导入，避免把其他脚本的同名模块当成目标。
inline Context resolve(Cell thread, U module) {
    if (!thread || read<BYTE>(thread+0x10)!=1) return {};
    const Cell owner=read<Cell>(thread+8), root=read<Cell>(thread+0x20);
    if (!owner || !root || read<U>(owner+0x2B8)!=HOST || !read<Cell>(owner+0x2C0)) return {};
    const auto count=read<U>(root+0x144);
    const auto table=read<Cell>(root+0x148);
    std::array<Import,512> imports;
    if (!count || count>imports.size() || !table || !ReadProcessMemory(GetCurrentProcess(),
        reinterpret_cast<const void*>(table),imports.data(),count*sizeof(Import),nullptr)) return {};
    Cell shared{}, ride{};
    for (U i=0; i<count; ++i) {
        if (imports[i].hash==SALON) shared=imports[i].program;
        if (imports[i].hash==RIDE) ride=imports[i].program;
    }
    if (!shared || !ride || read<U>(shared+0x10)!=SALON || read<U>(shared+0x24)!=0x07AF8090 ||
        read<U>(shared+0xF8)!=0x009D2547 || read<U>(ride+0x10)!=RIDE) return {};
    const Cell target=module==SALON ? shared : module==RIDE ? ride : imports[0].program;
    if (!target || (module && module!=SALON && module!=RIDE)) return {};
    return {thread,target,read<U>(target+0xF8)};
}

inline Context current(U module) {
    const Cell slots=__readgsqword(0x58);
    if (!slots) return {};
    // 只缓存 TLS 下标，不缓存脚本地址。位置变化时重新查找。
    static thread_local unsigned last{};
    for (unsigned i=0; i<128; ++i) {
        const unsigned index=(last+i)%128;
        const Cell block=read<Cell>(slots+index*sizeof(Cell));
        if (!block) continue;
        const Context ctx=resolve(read<Cell>(block+0x1478),module);
        if (ctx.program) {
            last=index;
            return ctx;
        }
    }
    return {};
}
}
