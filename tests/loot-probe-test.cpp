#include <Windows.h>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <fstream>
using Cell=std::uint64_t;
using U=std::uint32_t;
namespace settings {
inline std::wstring dataDirectory=L".";
struct Options { bool caseLinkEnabled{}; int caseInterval=100,jewelryMode=0; };
inline Options current;
}
namespace ui { const char* text(const char*,const char* en) { return en; } }
void logLine(const char* s) { puts(s); }
void showNotification(const char* s) { puts(s); }
U getGameVersion() { return 1794606036; }
void* getGameBase() { return nullptr; }
bool nativeExists(Cell) { return true; }
void unloadHandlerRegister(HMODULE,void(*)()) {}
namespace runtime {
int installHook(HMODULE,void*,void*,void**,const void*,int) { return 0; }
bool watchNative(Cell,void(*)(Cell,const Cell*,int,const Cell*)) { return true; }
}
namespace headlights {
constexpr Cell PLAYER=1;
using Pair=std::array<Cell,2>;
Pair call(Cell,std::initializer_list<Cell> args={});
}
#include "case-link.h"
#include "loot-probe.h"

namespace lp=lootProbe;
namespace bag=lp::bags;
U nativeCalls{},quantity{};
headlights::Pair headlights::call(Cell id,std::initializer_list<Cell> args) {
    ++nativeCalls;
    const Cell* a=args.begin();
    if (id==lp::transactions::CREATE_NATIVE) return {lp::transactions::createFor(0x3e89ccf,a[0],a[1],a[2]),0};
    if (id==PLAYER || id==bag::INVENTORY) return {1,0};
    if (id==bag::FIND) {
        if (a[3]!=bag::CHAR_SLOTS[0]) return {};
        *reinterpret_cast<bag::Guid*>(a[4])={1};
    } else if (id==bag::TAG) {
        *reinterpret_cast<U*>(a[3])=a[0]==0x7777 ? 4 : 5;
    } else {
        assert(id==bag::GET || id==bag::CHILD);
        const U key=(*reinterpret_cast<const bag::Guid*>(a[1]))[0];
        auto& out=*reinterpret_cast<bag::Record*>(a[id==bag::GET ? 2 : 3]);
        const U child=key==9 ? 7+U(a[2]) : key==1 ? 2 : key==2 ? 3+U(a[2]) : key+2;
        const U record=id==bag::GET ? key : child;
        out.id[0]=record;
        out.item=record==2 ? bag::CARRIED : record>=5 ? 0x961EDE90 : 0;
        out.kids=record==2 ? 2 : record>=5 ? 0 : 1;
        if (record>=5) {
            out.slot=bag::LOOT;
            out.quantity=record==5 ? quantity : 11;
            if (record==7) { out.item=0x7777; out.quantity=10; }
        }
    }
    return {1,0};
}

namespace tx=lp::transactions;
#include "loot-split-test.h"
#include "loot-shop-test.h"

int main() {
    lp::active=true;
    assert(bag::supported());
    lp::step(1000);
    assert(!nativeCalls && lp::mode==0);
    quantity=52;
    bag::snapshot(1100);
    assert(lp::shop::available(1100)==41);
    bag::Record mixed{};
    mixed.id[0]=9;
    mixed.kids=2;
    U budget=10;
    assert(bag::inspect(1,mixed,budget)==36); // 10×1000 + 11×1900，余量 69100。
    testShop();
    testSplit();
    lp::unload();
    assert(!lp::active);
    puts("Jewelry modes, isolation, capacity and deferred pickup tests passed");
}
