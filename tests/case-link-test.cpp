#include <Windows.h>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>

using Cell = std::uint64_t;
using U = std::uint32_t;

namespace settings {
struct Options {
    bool caseLinkEnabled = true;
    int caseInterval = 100;
};
inline Options current;
}
void logLine(const char* s) { puts(s); }
U getGameVersion() { return 1794606036; }
void* gameBase{};
void* getGameBase() { return gameBase; }
Cell dummyImpact(Cell, Cell, Cell, Cell, float) { return 0; }
Cell dummyEvent(Cell, Cell, U) { return 0; }
namespace runtime {
int installHook(HMODULE,void*,void*,void**,const void*,int);
}
#include "case-link.h"

namespace runtime {
U hookCalls{};
int installHook(HMODULE,void* target,void* callback,void** original,const void* prefix,int bytes) {
    ++hookCalls;
    const Cell offset = reinterpret_cast<Cell>(target) - caseLink::base;
    if (offset == 0x2dde670) {
        static constexpr BYTE expected[]{0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x50,0xc5,0xf8,0x29,0x74,0x24,0x40};
        assert(bytes == int(sizeof expected) && !std::memcmp(prefix, expected, sizeof expected));
        assert(callback == reinterpret_cast<void*>(static_cast<Cell(*)(Cell,Cell,Cell,Cell,float)>(&caseLink::impact)));
        *original = reinterpret_cast<void*>(&dummyImpact);
        return 1;
    }
    if (offset == 0x2dde400) {
        static constexpr BYTE expected[]{0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x28,0x44,0x89,0xc6,0x48,0x89,0xd7};
        assert(bytes == int(sizeof expected) && !std::memcmp(prefix, expected, sizeof expected));
        assert(callback == reinterpret_cast<void*>(static_cast<Cell(*)(Cell,Cell,U)>(&caseLink::eventAction)));
        *original = reinterpret_cast<void*>(&dummyEvent);
        return 1;
    }
    assert(false);
    return 0;
}
}

namespace {
constexpr size_t FAKE_SIZE = 0xac00000;
BYTE* fake{};

template<class T>
void poke(size_t offset, const T& value) { std::memcpy(fake + offset, &value, sizeof value); }
void pokeBytes(size_t offset, std::initializer_list<BYTE> bytes) {
    size_t i = offset;
    for (const BYTE b : bytes) fake[i++] = b;
}

void buildFakeImage() {
    fake = static_cast<BYTE*>(VirtualAlloc(nullptr, FAKE_SIZE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    assert(fake);
    const Cell base = reinterpret_cast<Cell>(fake);
    namespace g = caseLink::group;
    poke(g::TABLE + 0x258, base + 0x2ddf440);
    poke(g::TABLE + 0x238, base + g::RESOLVE);
    poke(g::TABLE + 0x120, base + 0x2dde670);
    pokeBytes(0x2dde670, {0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x50,0xc5,0xf8,0x29,0x74,0x24,0x40});
    pokeBytes(0x2dde400, {0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x28,0x44,0x89,0xc6,0x48,0x89,0xd7});
    pokeBytes(0x2ddf630, {0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec,0x48,1,0,0});
    pokeBytes(0x2de1e20, {0x56,0x57,0x53,0x48,0x83,0xec,0x20,0x48,0x89,0xcf,0xe8,0x41,0xdc,0xff,0xff});
    pokeBytes(0x2ddf9e4, {0xff,0x90,0x58,2,0,0});
    pokeBytes(0x2ddf613, {0xe8,0x38,0xe0,0xb2,0});
    pokeBytes(0x390d650, {0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xec,0xe8,1,0,0});
    pokeBytes(0x517294b, {0x48,0x8b,0x0d,0xe6,0x44,0x9e,0x05});
    pokeBytes(0x2e01e70, {0x48,0x8b,0x0d,0x09,0x4b,0xd7,0x07});
    pokeBytes(0x2e01e7f, {0x66,0x44,0x89,0x05,0x01,0x4b,0xd7,0x07});
}

void testInstall() {
    gameBase = fake;
    const Cell base = reinterpret_cast<Cell>(fake);
    caseLink::install(reinterpret_cast<HMODULE>(static_cast<uintptr_t>(1)));
    assert(runtime::hookCalls == 2 && caseLink::ready == 2);
    assert(caseLink::originalImpact == &dummyImpact && caseLink::originalEvent != nullptr);
    assert(caseLink::group::playerSlot == base + 0xab56e38);
    assert(caseLink::group::resolve == reinterpret_cast<caseLink::group::Resolve>(base + 0x546B8E0));
    assert(caseLink::group::enabled());
    assert(caseLink::queue::registry == base + 0xab76980);
    puts("Case link install test passed");
}

void testGroup() {
    using namespace caseLink;
    namespace g = caseLink::group;
    using Block = std::array<BYTE, 0x200>;
    Block parent{};
    std::array<Block, 9> cabinets{};
    std::array<Cell, 10> slots{};
    const Cell parentAddress = reinterpret_cast<Cell>(parent.data());
    const auto put = [](Block& block, size_t offset, auto value) { std::memcpy(block.data() + offset, &value, sizeof value); };
    for (U i = 0; i < cabinets.size(); ++i) {
        auto& c = cabinets[i];
        slots[i] = reinterpret_cast<Cell>(c.data());
        put(c, 0, base + g::TABLE);
        put(c, 0x10, parentAddress);
        put(c, 0x38, i + 1);
        put(c, 0x58, i);
        put(c, 0x80, float(i + 1));
    }
    put(parent, 0xe0, g::List{reinterpret_cast<Cell>(slots.data()), 10, 10});
    put(parent, 0x184, 0xabcdU);
    put(cabinets[2], 0xc0, 1U);
    put(cabinets[3], 0x10, parentAddress + 8);
    put(cabinets[4], 0, Cell(0));
    put(cabinets[5], 0x58, 0U);
    put(cabinets[6], 0x80, 0.f);
    static U calls{}, paneRequests{}, lastHandle{};
    static bool nativeSwitch{};
    g::checkPanes = [](Cell self) -> BYTE { return BYTE(*reinterpret_cast<U*>(self + 0x128) != 0); };
    g::breakPanes = [](Cell self) {
        ++paneRequests;
        const U handle = *reinterpret_cast<U*>(self + 0x38);
        assert(handle == 2 || handle == 8 || handle == 9);
        lastHandle = handle;
        if (handle == 2 || nativeSwitch) *reinterpret_cast<U*>(self + 0x128) = 8;
        if (nativeSwitch) *reinterpret_cast<U*>(self + 0xc0) = 1;
    };
    static bool loaded{};
    g::resolve = [](Cell self) -> Cell { return !loaded && *reinterpret_cast<U*>(self + 0x38) == 8 ? 0 : self; };
    originalEvent = [](Cell, Cell, U) -> Cell { return 1; };
    originalImpact = [](Cell self, Cell actor, Cell pos, Cell extra, float amount) -> Cell {
        const U handle = *reinterpret_cast<U*>(self + 0x38);
        assert(actor == 55 && extra == 77 && amount == .5f);
        assert(*reinterpret_cast<float*>(pos) == float(handle));
        assert(handle == 1 || (handle == 2 && g::checkPanes(self)));
        if (handle != 9) *reinterpret_cast<U*>(self + 0xc0) = 1;
        ++calls;
        return 123;
    };
    alignas(16) float hit[4]{1, 0, 0, 0};
    const auto strike = [&] { assert(impact(slots[0], 55, reinterpret_cast<Cell>(hit), 77, .5f) == 123); };
    Cell localPlayer = 55;
    g::playerSlot = reinterpret_cast<Cell>(&localPlayer);
    g::reset();
    const U token = session.load();
    assert(token);
    // 非当前玩家的交互事件不会记录触发。
    eventAction(slots[0], 66, g::ACTION);
    assert(!g::trigger.session);
    strike();
    g::Report out{};
    assert(calls == 1 && !g::drain(out));
    // 只有同柜、同玩家的受击才会采集同组展柜。
    put(cabinets[0], 0xc0, 0U);
    eventAction(slots[0], 55, g::ACTION);
    assert(!g::consume(token, slots[1], 55) && !g::consume(token, slots[0], 66));
    strike();
    assert(calls == 2 && !paneRequests && g::drain(out));
    assert(out.size == 10 && out.queued == 3 && out.key == 0xabcd);
    assert(!g::consume(token, slots[0], 55));
    namespace queue = caseLink::queue;
    std::array<Cell, 2> entry{0xabcd, parentAddress};
    g::List registry{reinterpret_cast<Cell>(entry.data()), 1, 1};
    queue::registry = reinterpret_cast<Cell>(&registry);
    queue::schedule(out);
    assert(queue::batch.count == 3 && queue::batch.slots[0].index == 8);
    assert(!queue::step(out.time + 99));
    assert(queue::step(out.time + 100) && lastHandle == 9 && paneRequests == 1);
    assert(!queue::step(out.time + 199));
    // 模拟掉帧：本帧只处理一个未加载的对象，不连续补发。
    assert(queue::step(out.time + 600) && paneRequests == 1);
    assert(!queue::step(out.time + 699));
    assert(queue::step(out.time + 700) && lastHandle == 2 && calls == 3 && paneRequests == 2);
    assert(queue::batch.count == 2 && queue::batch.changed == 1);
    assert(!queue::step(out.time + 949));
    assert(queue::step(out.time + 950) && lastHandle == 9 && paneRequests == 3);
    // 首轮未加载的柜子在下一轮恢复后只处理一次。
    nativeSwitch = loaded = true;
    assert(!queue::step(out.time + 1049));
    assert(queue::step(out.time + 1050) && lastHandle == 8 && paneRequests == 4);
    assert(!queue::step(out.time + 1549));
    assert(queue::step(out.time + 1550) && paneRequests == 5 && !queue::batch.count);
    assert(queue::batch.changed == 3 && calls == 3);
    queue::schedule(out);
    localPlayer = 66;
    assert(queue::step(out.time + 1650) && !queue::batch.count && paneRequests == 5);
    localPlayer = 55;
    // 句柄变化时不能对被替换的目标调用原版。
    put(cabinets[8], 0xc0, 0U);
    put(cabinets[8], 0x38, 99U);
    queue::schedule(out);
    assert(queue::step(out.time + 1750) && paneRequests == 5);
    put(cabinets[8], 0x38, 9U);
    queue::schedule(out);
    session = 0;
    assert(queue::step(out.time + 1900) && !queue::batch.count && paneRequests == 5);
    session = 7;
    put(parent, 0xe8, U(11 | (10 << 16)));
    g::run(session.load(), slots[0], 55, 77, .5f);
    assert(g::drain(out) && !out.queued && calls == 3);
    session = 0;
    g::run(0, slots[0], 55, 77, .5f);
    assert(!g::drain(out));
    puts("Case link group tests passed");
}

void testStepAndToggle() {
    using namespace caseLink;
    namespace g = caseLink::group;
    namespace queue = caseLink::queue;
    using Block = std::array<BYTE, 0x200>;
    Block parent{};
    std::array<Block, 3> cabinets{};
    std::array<Cell, 3> slots{};
    const Cell parentAddress = reinterpret_cast<Cell>(parent.data());
    const auto put = [](Block& block, size_t offset, auto value) { std::memcpy(block.data() + offset, &value, sizeof value); };
    for (U i = 0; i < cabinets.size(); ++i) {
        auto& c = cabinets[i];
        slots[i] = reinterpret_cast<Cell>(c.data());
        put(c, 0, base + g::TABLE);
        put(c, 0x10, parentAddress);
        put(c, 0x38, i + 1);
        put(c, 0x58, i);
        put(c, 0x80, float(i + 1));
    }
    put(parent, 0xe0, g::List{reinterpret_cast<Cell>(slots.data()), 3, 3});
    put(parent, 0x184, 0xbeefU);
    Cell localPlayer = 55;
    g::playerSlot = reinterpret_cast<Cell>(&localPlayer);
    static U pokes{}, impacts{};
    g::checkPanes = [](Cell self) -> BYTE { return BYTE(*reinterpret_cast<U*>(self + 0x128) != 0); };
    g::breakPanes = [](Cell self) {
        ++pokes;
        *reinterpret_cast<U*>(self + 0x128) = 8;
    };
    g::resolve = [](Cell self) -> Cell { return self; };
    originalEvent = [](Cell, Cell, U) -> Cell { return 1; };
    originalImpact = [](Cell self, Cell, Cell, Cell, float) -> Cell {
        ++impacts;
        *reinterpret_cast<U*>(self + 0xc0) = 1;
        return 1;
    };
    std::array<Cell, 2> entry{0xbeef, parentAddress};
    g::List registry{reinterpret_cast<Cell>(entry.data()), 1, 1};
    queue::registry = reinterpret_cast<Cell>(&registry);
    queue::batch = {};
    queue::nextAllowed = 0;
    faulted = false;
    alignas(16) float hit[4]{1, 0, 0, 0};
    g::Report report{};

    // 关闭开关：hook 只转发原版，不记录触发，也不采集同组展柜。
    settings::current.caseLinkEnabled = false;
    step(GetTickCount64());
    assert(!session.load());
    eventAction(slots[0], 55, g::ACTION);
    assert(!g::trigger.session);
    assert(impact(slots[0], 55, reinterpret_cast<Cell>(hit), 77, .5f) == 1);
    assert(impacts == 1 && !g::drain(report));
    put(cabinets[0], 0xc0, 0U);

    // 开启后按配置的间隔倒序逐个击碎。
    settings::current.caseLinkEnabled = true;
    settings::current.caseInterval = 250;
    step(GetTickCount64());
    const U first = session.load();
    assert(first);
    eventAction(slots[0], 55, g::ACTION);
    assert(g::trigger.session == first && g::trigger.self == slots[0]);
    assert(impact(slots[0], 55, reinterpret_cast<Cell>(hit), 77, .5f) == 1);
    assert(impacts == 2);
    const Cell now = GetTickCount64() + 5000;
    step(now);
    assert(queue::interval == 250);
    assert(queue::batch.count == 2 && queue::batch.total == 2 && queue::batch.cursor == 1 && queue::batch.changed == 1);
    assert(pokes == 1 && *reinterpret_cast<U*>(cabinets[2].data() + 0xc0) == 1 && *reinterpret_cast<U*>(cabinets[1].data() + 0xc0) == 0);
    assert(queue::nextAllowed == now + 250);
    step(now + 249);
    assert(pokes == 1);
    step(now + 250);
    assert(pokes == 2 && *reinterpret_cast<U*>(cabinets[1].data() + 0xc0) == 1);
    assert(queue::nextAllowed == now + 500);
    assert(!queue::batch.count && queue::batch.changed == 2);

    // 菜单修改间隔后下一帧即生效。
    settings::current.caseInterval = 50;
    step(now + 500);
    assert(queue::interval == 50);

    // 队列待执行时关闭开关：立即取消剩余目标，重新开启也不会补执行。
    for (auto& c : cabinets) { put(c, 0xc0, 0U); put(c, 0x128, 0U); }
    eventAction(slots[0], 55, g::ACTION);
    impact(slots[0], 55, reinterpret_cast<Cell>(hit), 77, .5f);
    const Cell reopen = now + 1000;
    step(reopen);
    assert(queue::batch.count == 2 && queue::batch.cursor == 1 && pokes == 3);
    settings::current.caseLinkEnabled = false;
    step(reopen + 49);
    assert(!session.load() && !queue::batch.count && !g::trigger.session);
    step(reopen + 500);
    assert(pokes == 3);
    const U before = impacts;
    impact(slots[0], 55, reinterpret_cast<Cell>(hit), 77, .5f);
    assert(impacts == before + 1);
    assert(!g::drain(report));
    settings::current.caseLinkEnabled = true;
    step(reopen + 600);
    assert(session.load() && session.load() != first);
    step(reopen + 700);
    assert(pokes == 3);
    // 首轮只注册一柜，下一轮加入另一个。已成功的柜子不再重复请求。
    settings::current.caseInterval = 1000;
    for (auto& c : cabinets) { put(c, 0xc0, 0U); put(c, 0x128, 0U); }
    put(parent,0xe8,U(2 | (3 << 16)));
    const Cell start = reopen + 900;
    step(start);
    eventAction(slots[0],55,g::ACTION);
    impact(slots[0],55,reinterpret_cast<Cell>(hit),77,.5f);
    step(start + 1000);
    assert(queue::batch.rescan && pokes==4);
    put(parent,0xe8,U(3 | (3 << 16)));
    step(start + 1999);
    assert(pokes==4);
    step(start + 2000);
    assert(pokes==5 && queue::batch.changed==2 && !queue::batch.rescan && !queue::batch.count);

    // 只有来源柜时也补查。新柜始终未加载时，初次加两次复查后停止。
    static U resolutions{};
    g::resolve=[](Cell)->Cell { ++resolutions; return 0; };
    put(parent,0xe8,U(1 | (3 << 16)));
    put(cabinets[0],0xc0,0U);
    put(cabinets[1],0xc0,0U);
    eventAction(slots[0],55,g::ACTION);
    impact(slots[0],55,reinterpret_cast<Cell>(hit),77,.5f);
    step(start + 2001);
    assert(queue::batch.rescan && !queue::batch.count);
    put(parent,0xe8,U(2 | (3 << 16)));
    for (U i=3;i<=6;++i) step(start+i*1000);
    assert(resolutions==3 && pokes==5 && !queue::batch.count && !queue::batch.rescan);
    unload();
    assert(!session.load());
    puts("Case link interval and toggle tests passed");
}

void testFault() {
    using namespace caseLink;
    namespace g = caseLink::group;
    std::array<BYTE, 0x200> cabinet{};
    const auto put = [&](size_t offset, auto value) { std::memcpy(cabinet.data() + offset, &value, sizeof value); };
    put(0, base + g::TABLE);
    put(0x10, Cell(0x1234));
    put(0x38, 5U);
    put(0x80, 1.f);
    settings::current.caseLinkEnabled = true;
    step(GetTickCount64());
    assert(session.load());
    g::resolve = [](Cell self) -> Cell { return self; };
    g::checkPanes = [](Cell) -> BYTE { return 0; };
    g::breakPanes = [](Cell) { RaiseException(0xE0000001, 0, 0, nullptr); };
    g::Target t{};
    t.self = reinterpret_cast<Cell>(cabinet.data());
    U error{};
    assert(g::readCabinet(t.self, t.before, error));
    faulted = false;
    assert(!g::invoke(t, 0x1234, 77, .5f, session.load()));
    assert(t.status == std::string_view("exception") && t.error == 0xE0000001 && faulted && !g::enabled());
    faulted = false;
    puts("Case link fault test passed");
}
}

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    buildFakeImage();
    testInstall();
    caseLink::step(0);
    assert(caseLink::session.load());
    testGroup();
    testStepAndToggle();
    testFault();
    return 0;
}
