#include <Windows.h>
#include <cassert>
#include <cstdio>
#include <iterator>
#include <cstdint>

using U = std::uint32_t;
using Cell = std::uint64_t;
void logLine(const char* s) { puts(s); }
void drawText(const char*,float,float,float,U,int) {}
U hudRects{};
void drawRect(float,float,float,float,U) { ++hudRects; }
U hudLines{}, hudPolys{}, hudColor{};
void drawLine(float,float,float,float,float,U color) { ++hudLines; hudColor = color; }
void drawPoly(const float*,int,U) { ++hudPolys; }
Cell mockId{}, mockArgs[8]{}, mockResult[2]{};
size_t blockedActions{};
U blockedControls[48]{};
int argcNative{}, lights{}, mockHour = 20;
U mockMask = 1;
float lastPower{}, lastDistance{};
bool driving = true, inCar = true;
U getGameVersion() { return 1794606036; }
BOOL nativeExists(Cell) { return TRUE; }
void nativeInit(Cell n) { mockId = n; argcNative = 0; }
void nativePush64(Cell n) { assert(argcNative < 8); mockArgs[argcNative++] = n; }
void* getGameBase() { return nullptr; }
U eventOutput{};
BOOL memRead(const void* address, void* dest, size_t length) {
    if (address != &eventOutput || length != sizeof eventOutput) return FALSE;
    *static_cast<U*>(dest) = eventOutput;
    return TRUE;
}
namespace runtime {
int installHook(HMODULE, void*, void*, void**, const void*, int) { return 0; }
BOOL watchNative(Cell, void (*)(Cell, const Cell*, int, const Cell*)) { return TRUE; }
} // namespace runtime
void unloadHandlerRegister(HMODULE, void (*)()) {}
Cell* nativeCall();
#include "menu.h"

int stockChecks{};
U lastStockCatalog{}, lastStockStore{}, lastStockGroup{};
bool rejectCreative{};
Cell* (*rosterMock)(){};
Cell* nativeCall() {
    using namespace headlights;
    mockResult[0] = mockResult[1] = 0;
    if (rosterMock) return rosterMock();
    if (argcNative == 2 && mockArgs[0] == 123 && mockArgs[1] == 456) {
        if (mockId == 0xD1F0E9882BD42914 || mockId == 0xD225B15A307E896E) mockResult[0] = 1;
        if (mockId == 0x5B4D4934A2E49B9E) mockResult[0] = 0x1234ABCD;
        return mockResult;
    }
    // 禁止改写价格或解锁状态。
    assert(mockId!=0x49FBF18A3B499F38 && mockId!=0x8A50F6947A775EB4);
    if (mockId==0xD790C2F4B1F419C5) {
        assert(argcNative==5 && !mockArgs[4]);
        ++stockChecks;
        lastStockCatalog=U(mockArgs[1]);
        lastStockStore=U(mockArgs[2]);
        lastStockGroup=U(mockArgs[3]);
        if (mockArgs[0]==999) return nullptr;
        mockResult[0]=rejectCreative && mockArgs[3]==0xCDD02A5D ? 0 : 1;
        return mockResult;
    }
    if (mockId==0x9410969FAAADA3CB) mockResult[0]=123;
    if (mockId==0xA3D9B69F43D36D80) mockResult[0]=0x5B5EEFFE;
    if (mockId == menu::DISABLE_CONTROL_ACTION) {
        assert(argcNative == 3 && mockArgs[0] == 0 && mockArgs[2] == 0);
        assert(blockedActions < std::size(blockedControls));
        blockedControls[blockedActions++]=U(mockArgs[1]);
    }
    if (mockId == HOUR) mockResult[0] = mockHour;
    if (mockId == PLAYER || (mockId == SEAT && driving)) mockResult[1] = 123;
    if (mockId == VEHICLE && inCar) mockResult[0] = 456;
    if (mockId == LIGHT_ACTIVE) {
        assert(argcNative == 3 && mockArgs[0] == 456 && (mockArgs[2] == BEAM_A || mockArgs[2] == BEAM_B));
        mockResult[0] = (mockMask & (mockArgs[2] == BEAM_A ? 1 : 2)) != 0;
    }
    if (mockId == OFFSET) {
        assert(argcNative == 4 && mockArgs[0] == 456);
        mockResult[0] = mockArgs[2] | std::bit_cast<U>(40.f); mockResult[1] = mockArgs[3];
    }
    if (mockId == LIGHT) {
        assert(argcNative == 7 && mockArgs[2] == 255);
        lastPower = std::bit_cast<float>(U(mockArgs[6]));
        lastDistance = std::bit_cast<float>(U(mockArgs[0] >> 32));
        ++lights;
    }
    return mockResult;
}

void testStage() {
    using namespace lightStage;
    static U buffer{}, queued{};
    slot = &buffer;
    count = &queued;
    original = [] { buffer ^= 1; queued = 0; };
    emit = [](const Vector* position, int, int, int, float radius, float power) {
        assert(reinterpret_cast<Cell>(position) % 16 == 0 && radius > 0 && power > 0);
        assert((*position)[0] == 40 && (*position)[1] == ZONES[queued].distance);
        ++queued;
    };
    installed = true;
    enabled = true;
    beginLights();
    assert(queued == 0);
    auto config = settings::current;
    config.lightLevel = 10;
    assert(render(config) == State::Active && lights == 0);
    beginLights();
    assert(queued == 12);
    beginLights();
    assert(queued == 12 && consecutiveRejects == 0);
    current.at -= 200;
    beginLights();
    assert(!queued);
    clear();
    beginLights();
    assert(!queued);
    assert(render(config) == State::Active);
    emit = [](const Vector*, int, int, int, float, float) {};
    for (int i = 0; i < 3; ++i) beginLights();
    assert(!enabled && consecutiveRejects == 3 && !drawing);
    assert(render(config) == State::Active && lights == 12);
    lights = 0;
    shutdown();
    assert(current.level == 0);
    installed = false;
}

void testLights() {
    testStage();
    using namespace headlights;
    for (const auto& profile : PROFILES) assert(profile.count <= int(std::size(ZONES)));
    for (size_t i = 1; i < std::size(ZONES); ++i) {
        const auto a = ZONES[i-1], b = ZONES[i];
        assert(b.distance > a.distance && b.distance - a.distance < a.height + b.height);
    }
    auto& o = settings::current;
    menu::row = menu::Light;
    assert(render(o) == State::Off);
    menu::handle(VK_RIGHT);
    assert(settings::read(L"Headlights", L"Level", L"") == L"1");
    assert(render(o) == State::Active && lights == 3);
    assert(lastPower == 5 && lastDistance == 12.6f);
    mockMask = 0;
    assert(render(o) == State::Dark && lights == 3);
    mockMask = 2;
    mockHour = 6;
    assert(render(o) == State::Day);
    mockHour = 18;
    assert(render(o) == State::Day);
    mockHour = 19;
    assert(render(o) == State::Active);
    assert(settings::read(L"Headlights", L"NightOnly", L"NONE") == L"NONE");
    driving = false;
    assert(render(o) == State::Passenger);
    inCar = false;
    assert(render(o) == State::OnFoot && lights == 6);
    menu::row = menu::Light;
    menu::handle(VK_LEFT);
    assert(render(o) == State::Off);
    for (int i = 0; i < 12; ++i) menu::handle(VK_RIGHT);
    assert(o.lightLevel == settings::MAX_LIGHT_LEVEL);
    driving = inCar = true;
    mockMask = 3;
    assert(render(o) == State::Active && lights == 18 && lastPower == 1900 && lastDistance == 95);
    mockMask = 0;
    assert(render(o) == State::Dark && lights == 18);
    mockMask = 1;
    float previousDistance = 0;
    auto levelTest = o;
    for (int n = 1; n <= settings::MAX_LIGHT_LEVEL; ++n) {
        levelTest.lightLevel = n;
        assert(render(levelTest) == State::Active && lastDistance > previousDistance);
        previousDistance = lastDistance;
    }
}
namespace meditation {
#include "meditation/hold-input.h"
}
using meditation::HoldInput;
using meditation::Device;

#include "ride-input.h"
#include "ride-hud.h"
#include <cstdarg>
namespace meditation {
template<class T> bool copyField(Cell address,T& value) {
    if (!address) return false;
    std::memcpy(&value,reinterpret_cast<const void*>(address),sizeof(T));
    return true;
}
}
std::string lastNotification;
U notificationCount{};
void showNotification(const char* text) { lastNotification = text; ++notificationCount; }
BOOL nativeWatch(Cell,void (*)(Cell,const Cell*,int,const Cell*)) { return TRUE; }
#include <map>
std::map<U,std::string> testLabels;
BOOL textLabelSet(U label,const char* value) { testLabels[label]=value; return TRUE; }
void textLabelClear(U label) { testLabels.erase(label); }
int textLabelGet(U label,char* out,int cap) {
    if (!testLabels.contains(label)) return 0;
    return std::snprintf(out,cap,"%s",testLabels.at(label).c_str());
}
#include "mirror-trial.h"
int liveRequests{};
int liveRebuilds{};
int homeFocusCalls{};
bool rejectRequest{};
Cell expectedModel{},expectedCatalog{0xF5244559};
bool testingMenuOwner{};
void blockGameInput(std::uint32_t mask) { assert(mask==(testingMenuOwner ? 2u : 3u)); }
namespace runtime {
inline bool bridge{};
bool hasModule(U id,U module) {
    return id==123 && module==0x08D17348;
}
BOOL callScript(U module,U offset,const Cell* args,int n,Cell* ret,int results) {
    assert(module==0x08D17348);
    if (offset==0x78577E) {
        assert(n==2 && args[0]==expectedModel && results==0);
        assert(args[1]==Cell((expectedCatalog==mirror::LUCIA ? 2 : 3)+homeFocusCalls));
        reinterpret_cast<Cell*>(args[0])[4]=args[1]<<32;
        return TRUE;
    }
    if (offset==0x13BDC4) {
        assert(n==3 && args[0] && args[1]==Cell((expectedCatalog==mirror::LUCIA ? 2 : 3)+homeFocusCalls) && !args[2] && !results);
        ++homeFocusCalls;
        return TRUE;
    }
    if (offset==0x78567D) {
        assert(n==2 && args[0]==expectedModel && args[1]==1 && results==0);
        assert(U(reinterpret_cast<const Cell*>(args[0])[2])==expectedCatalog);
        assert(liveRequests==liveRebuilds+1);
        ++liveRebuilds;
        return TRUE;
    }
    if (offset==0x85F4AE) {
        assert(n==2 && args[0] && !args[1] && results==1);
        if (rejectRequest) return FALSE;
        ++liveRequests;
        *ret=1;
        return TRUE;
    }
    assert(false);
    return FALSE;
}
} // namespace runtime
#include "mirror-probe.h"
#include "menu-protection.h"

namespace menuInput {
bool isTop{},attached{},keys[256]{};
int pushes{},pops{};
void updateMenuWindow(HWND window,MenuFilter filter) {
    assert((window!=nullptr)==filter.active);
    attached=filter.active;
}
void checkOwner() {
    testingMenuOwner=true;
    api.push=[](HMODULE,const char*,U mask){ assert(mask==2); ++pushes; return 7; };
    api.top=[](int token)->BOOL { return token==7 && isTop; };
    api.pop=[](int token)->BOOL { ++pops; return token==7; };
    api.down=[](int key)->BOOL { return key==VK_CONTROL; };
    api.blockKey=[](U key){ keys[key]=true; };
    isTop=menu::open=true;
    const auto window=reinterpret_cast<HWND>(Cell(1));
    assert(claim(nullptr));
    protect(window,0,100);
    assert(attached && keys[VK_ESCAPE] && keys[VK_BACK] && keys[VK_UP] && !keys['W']);
    assert(blockedActions==1 && blockedControls[0]==menu::PHONE);
    blockedActions=0;
    keys[VK_UP]=false;
    blockArrow(VK_UP);
    assert(keys[VK_UP] && menu::actions.pending==menu::DPAD);
    isTop=false;
    assert(!claim(nullptr) && !attached && !pops);
    assert(!menu::actions.pending && !blockedActions);
    isTop=true;
    menu::mode=menu::Mode::Capture;
    assert(claim(nullptr) && pushes==1);
    protect(window,0,200);
    assert(attached && keys['W'] && !keys['8'] && !keys[VK_CONTROL]);
    assert(blockedActions==1 && blockedControls[0]==menu::PHONE);
    blockedActions=0;
    menu::open=false;
    protect(window,0,300);
    assert(!blockedActions);
    release();
    assert(!attached && !owner && pops==1);
    menu::dismiss();
    testingMenuOwner=false;
    // VISE 走原有整帧掩码，不调用 ViceHook 的逐键或窗口过滤接口。
    runtime::bridge=true;
    keys[VK_UP]=false;
    menu::open=true;
    menu::mode=menu::Mode::Confirm;
    protect(window,0,400);
    assert(!attached && blockedActions==1 && blockedControls[0]==menu::PHONE);
    blockedActions=0;
    blockArrow(VK_UP);
    protect(window,0,410);
    assert(!keys[VK_UP] && !attached && blockedActions==menu::ARROWS.size()+1);
    assert(std::count(blockedControls,blockedControls+blockedActions,menu::PHONE)==1);
    blockedActions=0;
    release();
    menu::dismiss();
    runtime::bridge=false;
    api={};
    puts("Menu input owner and key scope tests passed");
}
}

namespace mirrortest {
using namespace mirror;

constexpr Cell HOME_CONFIG=0x2DF5DFCD00000000ULL, HOME_KIND=0x32;
constexpr Cell JASON_CONFIG=0x7A5C9E1100000000ULL;
constexpr Cell STORE_CONFIG=Destination{}.config(), STORE_KIND=Destination{}.kind();

// 测试用最小 GC 对象：头部 + 类型记录 + 数据区。
struct MockObject {
    Cell module[12]{}, record[17]{}, object[64]{};
    Cell init(U id) {
        module[2]=0x08D17348;
        module[6]=Cell(record)-id*0x88ULL;
        record[3]=Cell(id)<<32;
        record[10]=Cell(module);
        object[0]=Cell(record);
        return Cell(object);
    }
    // 相对对象数据区（对象 +8）的 64 位字段。
    Cell& at(U offset) { return object[(8+offset)/8]; }
};

// 同一份发型目录被引用 18 次，后出现的创意造型仍需保留一次。
struct HomeFixture {
    Trial tree{};
    Cell slot=Cell(&tree.home);
    Node common{HomeQueryTree::STANDARD},signature{0x1EEA4FDB},hair{HAIR,ROW_KIND},creative{CREATIVE,ROW_KIND};
    Cell hairGroups[2]{Cell(&signature),Cell(&common)};
    StoreTree::Item records[9]{};
    HomeFixture(U actor=LUCIA) {
        const WORD offset=actor==LUCIA ? 2 : 3;
        tree.slot=Cell(&slot);
        common.items={Cell(records),9,9};
        hair.children={Cell(hairGroups),2,2};
        tree.home={actor==LUCIA ? ROOT : BARBER_ROOT,LIST_KIND};
        tree.home.children={Cell(tree.groups),WORD(offset+18),WORD(offset+18)};
        tree.groups[0]=Cell(&tree.homeRows[0]);
        tree.groups[1]=Cell(&tree.homeRows[1]);
        if (offset==3) tree.groups[2]=Cell(&tree.homeRows[2]);
        for (U i=0;i<SHOP_COUNT;++i) {
            tree.entries[i]={entryKey(i),LIST_KIND};
            tree.branches[i][0]=Cell(&hair);
            tree.branches[i][1]=Cell(&creative);
            tree.entries[i].children={Cell(tree.branches[i]),WORD(i?2:1),2};
            tree.groups[offset+i]=Cell(&tree.entries[i]);
        }
        assert(tree.compact.build(tree.home,tree.groups,tree.entries));
    }
};

void testCompactTree() {
    HomeFixture f;
    auto& c=f.tree.compact;
    assert(c.ready && c.repeats==17 && c.root.children.count==20);
    assert(c.links[0]==f.tree.groups[0] && c.links[1]==f.tree.groups[1]);
    assert(c.children[0][0]==Cell(&f.hair) && c.children[1][1]==Cell(&f.creative));
    assert(c.entries[1].children.count==2 && c.entries[2].children.count==1);
    assert(c.hair.children.count==1 && c.standard==Cell(&c.preview) && c.preview.items.count==1 &&
        c.preview.items.data==f.common.items.data && f.common.items.count==9 && f.hair.children.count==2);
    for (U i=0;i<SHOP_COUNT;++i) {
        assert(c.links[2+i]==Cell(&c.entries[i]) && c.entries[i].hash==entryKey(i));
        assert(f.tree.branches[i][0]==Cell(&f.hair));
    }
    assert(!f.tree.exchangeRoot(0,Cell(&c.root)) && f.slot==Cell(&f.tree.home));
    f.common.hash=0;
    assert(!c.build(f.tree.home,f.tree.groups,f.tree.entries) && !c.ready);
}

struct MirrorRig {
    MockObject controller,manager,model,page,node,child,list,stack,scene,tx;
    MirrorRig() {
        controller.init(0x2B93);
        manager.init(0xD79);
        model.init(0x1451);
        page.init(0x1892);
        node.init(0x2E1C);
        child.init(0x1235);
        list.init(0xAF58);
        stack.init(0x4173);
        scene.init(0x3333);
        tx.init(0x535D);
    }
    void bind(U actor,Cell homeConfig,bool direct=true) {
        manager.at(0)=0x1111;
        manager.at(8)=Cell(actor);
        manager.at(0x10)=Cell(&manager);
        manager.at(0x38)=Cell(1)<<32;
        manager.at(0x60)=0x2222;
        controller.at(0x68)=Cell(model.object);
        controller.at(0x70)=Cell(page.object);
        controller.at(0xA8)=0x2222;
        controller.at(0xE0)=Cell(manager.object);
        controller.at(0x100)=Cell(scene.object);
        controller.at(0x168)=homeConfig;
        controller.at(0x170)=HOME_KIND;
        controller.at(0x180)=0x1111;
        model.at(8)=Cell(actor);
        model.at(0x10)=Cell(node.object);
        model.at(0x18)=(Cell(3)<<32)|2;
        model.at(0x28)=Cell(list.object);
        model.at(0x38)=Cell(stack.object);
        model.at(0x40)=Cell(0xFFFFFFFF)<<32;
        list.at(8)=5;
        stack.at(8)=7;
        node.at(8)=Cell(child.object);
        child.at(0)=LABELS[0];
        page.at(0)=Cell(model.object);
        page.at(0x40)=direct?Cell(tx.object):0;
        page.at(0x48)=LIST_ROUTE;
        tx.at(0x18)=0x2222;
        tx.at(0x30)=0x1111;
        tx.at(0x38)=Cell(scene.object);
        tx.at(0x40)=Cell(model.object);
        tx.at(0x70)=Cell(manager.object);
        tx.at(8)=homeConfig;
        tx.at(0x10)=HOME_KIND;
    }
    // 模拟原生库存任务完成：置完成位并递增代次。
    void finishQuery() {
        manager.at(0x38)=Cell(5)<<32;
        manager.at(0x58)+=Cell(1)<<32;
    }
    void member(U stock,U catalog) {
        const Cell args[]{HAIR,catalog,stock,HAIR,0},accepted[]{1};
        observe(SOURCE_MEMBER,args,5,accepted);
    }
};

}

void testMirror() {
    using namespace mirror;
    using namespace mirrortest;
    // 露西亚：保留发型、妆容，追加 18 家门店；沙龙目录子项是各门店共享的分类。
    Node hair{HAIR,ROW_KIND}, makeup{MAKEUP,ROW_KIND};
    Cell hairItems[]{1,2}, makeupItems[]{1,2,3};
    hair.items={Cell(hairItems),2,2};
    makeup.items={Cell(makeupItems),3,3};
    Cell homeChildren[]{Cell(&hair),Cell(&makeup)};
    Node homeRoot{ROOT,LIST_KIND};
    homeRoot.children={Cell(homeChildren),2,2};

    StoreTree::Item creativeItems[1]{{0x111}};
    Node creative{CREATIVE,ROW_KIND};
    creative.items={Cell(creativeItems),1,1};
    Node branchHair{0x1EEA4FDB,ROW_KIND};
    Node branches[2]{creative,branchHair};
    Cell branchLinks[]{Cell(&branches[0]),Cell(&branches[1])};
    Node salonRoot{ROOT,LIST_KIND};
    salonRoot.children={Cell(branchLinks),2,2};
    Cell homePtr=Cell(&homeRoot), salonPtr=Cell(&salonRoot);
    Sources src{};
    src.home={Cell(&homePtr),1,1};
    src.salon={Cell(&salonPtr),1,1};

    testCompactTree();
    {
        VisitSignals events{};
        events.stock(SALON,STORES[4].female,1000);
        events.bind(1400);
        assert(events.opened(1800)==4 && events.opened(1801)==SHOP_COUNT);
        events={};
        events.homeAt=1000;
        events.bind(1100);
        events.stock(BARBER,STORES[2].male,1200);
        assert(events.opened(1300)==SHOP_COUNT);
        events={};
        events.stock(BARBER,STORES[2].male,1000);
        events.stock(BARBER,STORES[4].male,1020);
        events.bind(1100);
        assert(events.opened(1200)==SHOP_COUNT);
        HomeFixture sorted;
        settings::current.visitedOnly=true;
        sorted.tree.arrange();
        assert(sorted.tree.home.children.count==2 && !sorted.tree.compact.ready);
        visits.order[7]=1;
        visits.order[2]=2;
        sorted.tree.arrange();
        assert(sorted.tree.position(7)==2 && sorted.tree.position(2)==3 && sorted.tree.position(0)==~0u);
        assert(sorted.tree.compact.ready && sorted.tree.compact.root.children.count==4);
        assert(sorted.tree.compact.links[2]==Cell(&sorted.tree.compact.entries[7]));
        settings::current.visitedOnly=false;
        sorted.tree.arrange();
        assert(sorted.tree.home.children.count==20 && sorted.tree.position(16)==2 && visits.order[7]==1);
        visits={};
        // 用独立临时文件模拟重载，不访问真实门店记录。
        wchar_t folder[MAX_PATH]{};
        assert(GetTempPathW(MAX_PATH,folder));
        VisitBook persisted{};
        assert(GetTempFileNameW(folder,L"gtv",0,persisted.path));
        assert(persisted.remember(6) && persisted.remember(1) && !persisted.remember(6));
        VisitBook loaded{};
        wcscpy_s(loaded.path,persisted.path);
        loaded.readOrders();
        assert(loaded.order[6]==1 && loaded.order[1]==2 && loaded.last==2);
        assert(!loaded.remember(1) && loaded.remember(0) && loaded.order[0]==3);
        assert(DeleteFileW(persisted.path));
        events={};
        events.stock(BARBER,STORES[4].male,3000);
        events.bind(3400);
        assert(events.opened(3600)==4);
        events={};
        events.stock(BARBER,STORES[4].male,3000);
        events.bind(5100);
        assert(events.opened(5200)==SHOP_COUNT);
        events={};
        events.bind(5000);
        events.stock(BARBER,STORES[6].male,5250);
        assert(events.opened(8200)==6);
        events={};
        events.bind(5000);
        assert(events.opened(5200)==SHOP_COUNT);
        events.stock(SALON,STORES[6].female,5400);
        assert(events.take(5600)==6 && events.take(5700)==SHOP_COUNT);
        events={};
        events.catalog=BARBER;
        events.catalogAt=2000;
        events.stock(BARBER,STORES[6].male,2300);
        events.bind(5900);
        assert(events.opened(6200)==6);
    }
    Trial lucia{};
    assert(!lucia.prepare(src,HOME_ALT));
    stockChecks=0; rejectCreative=false; lastStockCatalog=lastStockStore=lastStockGroup=0;
    assert(lucia.prepare(src,LUCIA));
    // 每家店预判创意分类一次，参数使用门店库存和角色沙龙目录。
    assert(stockChecks==SHOP_COUNT && lastStockCatalog==SALON &&
        lastStockStore==STORES[SHOP_COUNT-1].female && lastStockGroup==CREATIVE);
    assert(lucia.home.hash==ROOT && lucia.home.children.count==2+SHOP_COUNT);
    assert(lucia.homeRows[0].hash==LABELS[2] && lucia.homeRows[1].hash==LABELS[1]);
    assert(hair.hash==HAIR && makeup.hash==MAKEUP);
    assert(lucia.groups[2]==Cell(&lucia.entries[0]) && lucia.entries[0].hash==entryKey(0));
    assert(lucia.entries[0].kind==LIST_KIND && lucia.entries[0].hash==LABELS[0]);
    assert(lucia.entries[0].children.count==2 && lucia.entries[0].children.data==Cell(lucia.branches[0]));
    assert(lucia.entries[1].hash==entryKey(1));
    assert(lucia.groups[2+SHOP_COUNT-1]==Cell(&lucia.entries[SHOP_COUNT-1]));
    assert(homeRoot.children.data==Cell(homeChildren) && homeRoot.children.count==2);
    // 创意商品全部被门店拒绝时只保留其他分支。
    rejectCreative=true;
    Trial filtered{};
    assert(filtered.prepare(src,LUCIA));
    assert(filtered.entries[0].children.count==1 && filtered.branches[0][0]==Cell(&branches[1]));
    rejectCreative=false;
    // 根引用只交换一次，卸载后还原。
    assert(lucia.swap(true) && !lucia.swap(true) && homePtr==Cell(&lucia.home));
    assert(lucia.swap(false) && homePtr==Cell(&homeRoot) && !lucia.swap(false));

    // 杰森：保留发型、胡须、体毛，使用理发目录与男性库存。
    Node jHair{HAIR,ROW_KIND}, beard{BEARD,ROW_KIND}, body{BODY_HAIR,BODY_HAIR_KIND};
    Cell jItems[]{1};
    jHair.items={Cell(jItems),1,1};
    beard.items={Cell(jItems),1,1};
    body.items={Cell(jItems),1,1};
    Cell jHomeChildren[]{Cell(&jHair),Cell(&beard),Cell(&body)};
    Node jHomeRoot{BARBER_ROOT,LIST_KIND};
    jHomeRoot.children={Cell(jHomeChildren),3,3};
    Node jSalonRoot{BARBER_ROOT,LIST_KIND};
    jSalonRoot.children={Cell(branchLinks),2,2};
    Cell jHomePtr=Cell(&jHomeRoot), jSalonPtr=Cell(&jSalonRoot);
    Sources jasonSrc{};
    jasonSrc.jason={Cell(&jHomePtr),1,1};
    jasonSrc.barber={Cell(&jSalonPtr),1,1};
    Trial jason{};
    assert(!jason.prepare(jasonSrc,LUCIA));
    stockChecks=0; lastStockCatalog=lastStockStore=lastStockGroup=0;
    assert(jason.prepare(jasonSrc,HOME_ALT));
    assert(stockChecks==SHOP_COUNT && lastStockCatalog==BARBER &&
        lastStockStore==STORES[SHOP_COUNT-1].male && lastStockGroup==CREATIVE);
    assert(jason.home.children.count==3+SHOP_COUNT);
    assert(jason.homeRows[0].hash==LABELS[2] && jason.homeRows[1].hash==LABELS[3] && jason.homeRows[2].hash==LABELS[4]);
    assert(jHair.hash==HAIR && beard.hash==BEARD && body.hash==BODY_HAIR);
    assert(jason.groups[3]==Cell(&jason.entries[0]) && jason.entries[0].hash==entryKey(0));

    // 本地化：5 个基础标签 + 17 个额外门店。
    testLabels.clear(); installedLabels=0;
    testLabels[LABELS[0]]="occupied";
    assert(!installLabels() && testLabels.size()==1 && testLabels.at(LABELS[0])=="occupied");
    testLabels.clear();
    assert(installLabels() && testLabels.size()==LABEL_COUNT);
    assert(testLabels.at(LABELS[0])=="Au Courant" && testLabels.at(LABELS[3])=="Facial Hair");
    clearLabels();
    settings::current.english=false;
    assert(installLabels() && testLabels.size()==LABEL_COUNT);
    settings::current.english=true;
    assert(testLabels.at(LABELS[0])=="先锋时尚" && testLabels.at(LABELS[3])=="胡须");
    assert(testLabels.at(entryKey(1))=="Bellissima" && testLabels.at(entryKey(17))=="Lori Scott");
    clearLabels();
    assert(testLabels.empty());

    // 模拟 VISE 下家庭和沙龙同名的发型、妆容。只改变家庭副本的分类键。
    nativeLabels=true;
    branches[0].hash=MAKEUP;
    branches[1].hash=HAIR;
    assert(entryKey(0)==STORES[0].label && entryKey(SHOP_COUNT-1)==STORES[SHOP_COUNT-1].label);
    for (U i=0;i<SHOP_COUNT;++i) assert(shopIndex(STORES[i].label)==i && shopIndex(entryKey(i))==i);
    assert(shopIndex(HAIR)==SHOP_COUNT && shopIndex(LABELS[0])==SHOP_COUNT);
    Trial natural{};
    assert(natural.prepare(src,LUCIA));
    assert(natural.homeRows[0].hash==HOME_HAIR && natural.homeRows[1].hash==HOME_MAKEUP);
    assert(HOME_HAIR!=HAIR && HOME_MAKEUP!=MAKEUP && HOME_HAIR!=HOME_MAKEUP);
    assert(shopIndex(HOME_HAIR)==SHOP_COUNT && shopIndex(HOME_MAKEUP)==SHOP_COUNT);
    assert(hair.hash==HAIR && makeup.hash==MAKEUP && branches[0].hash==MAKEUP && branches[1].hash==HAIR);
    assert(natural.homeRows[0].items.data==hair.items.data && natural.homeRows[1].items.data==makeup.items.data);
    for (U i=0;i<SHOP_COUNT;++i)
        assert(natural.branches[i][0]==branchLinks[0] && natural.branches[i][1]==branchLinks[1]);
    Trial naturalJason{};
    branches[0].hash=BEARD;
    assert(naturalJason.prepare(jasonSrc,HOME_ALT));
    assert(naturalJason.homeRows[0].hash==HOME_HAIR && jHair.hash==HAIR);
    assert(naturalJason.homeRows[1].hash==BEARD && naturalJason.homeRows[2].hash==BODY_HAIR);
    branches[0].hash=MAKEUP;
    assert(natural.entries[0].hash==STORES[0].label && natural.entries[SHOP_COUNT-1].hash==STORES[SHOP_COUNT-1].label);
    assert(natural.groups[2]==Cell(&natural.entries[0]));
    testLabels.clear(); installedLabels=0;
    assert(enableTrial(src,LUCIA) && testLabels.empty() && trial && homePtr==Cell(&trial->home));
    detachCatalog();
    assert(!trial && homePtr==Cell(&homeRoot) && testLabels.empty());
    nativeLabels=false;

    // 目录源识别：任意一组角色目录完整即可。
    Catalog catalogs[4]{};
    Node catRoots[4]{};
    Cell catPtrs[4]{};
    for (int i=0;i<4;++i) { catRoots[i]={catRoots[i].hash,LIST_KIND}; catPtrs[i]=Cell(&catRoots[i]); catalogs[i].roots={Cell(&catPtrs[i]),1,1}; }
    catalogs[0].id=SALON; catalogs[1].id=LUCIA; catalogs[2].id=BARBER; catalogs[3].id=HOME_ALT;
    Sources found{};
    assert(!found.find({Cell(catalogs),1,4}));
    assert(found.find({Cell(catalogs),2,4}) && found.home.data && found.salon.data && !found.jason.data);
    assert(found.find({Cell(catalogs),4,4}) && found.jason.data && found.barber.data);
}

void testMirrorNavigation() {
    using namespace mirror;
    for (U actor : {LUCIA,HOME_ALT}) {
        const U rootKey=actor==LUCIA ? ROOT : BARBER_ROOT;
        const U rowStart=actor==LUCIA ? 2 : 3;
        const U firstRow=actor==LUCIA ? HAIR : BEARD;
        const U entry=entryKey(3);
        for (bool withKey : {true,false}) {
            MirrorNavigation nav{};
            SelectionSnapshot s{};
            s.catalog=actor;
            s.model=10;
            s.page=11;
            s.manager=12;
            s.valid=withKey?24:16;
            const auto settle=[&](Cell now,Cell node,U key,U index,U route=LIST_ROUTE) {
                s.node=node;
                s.key=withKey?key:0;
                s.indexB=index;
                s.route=route;
                const auto first=nav.observe(1,now,s);
                assert(first==MirrorMove::None);
                return nav.observe(1,now+65,s);
            };
            assert(settle(100,1000,rootKey,0)==MirrorMove::None);
            nav.input(220,true,false);
            assert(settle(300,1010,firstRow,0,0x66DB07CA)==MirrorMove::None);
            assert(settle(500,1100,rootKey,0)==MirrorMove::None);
            assert(settle(700,1100,rootKey,rowStart)==MirrorMove::None);
            assert(settle(1700,1100,rootKey,rowStart)==MirrorMove::None);
            if (!withKey) nav.input(1800,true,false);
            assert(settle(1900,1200,entry,0)==MirrorMove::Enter);
            assert(settle(2100,1200,entry,1)==MirrorMove::None);
            assert(settle(2300,1300,MAKEUP,0,0x66DB07CA)==MirrorMove::None);
            nav.input(2500,false,true);
            assert(settle(2600,1200,entry,2)==MirrorMove::None);
            if (!withKey) nav.input(3600,false,true);
            assert(settle(3700,1100,rootKey,rowStart)==MirrorMove::Return);
            assert(settle(3900,1100,rootKey,rowStart)==MirrorMove::None);
            assert(nav.entered==1 && nav.returned==1 && !nav.inside);
            nav.input(3930,true,false);
            s.node=1400;
            s.key=entry;
            s.valid=24;
            assert(nav.observe(1,3940,s)==MirrorMove::None);
            s.node=1100;
            s.key=rootKey;
            assert(nav.observe(1,3960,s)==MirrorMove::None);
            assert(nav.observe(1,4020,s)==MirrorMove::None && !nav.inside);
            nav.input(4050,true,false);
            s.node=1200;
            s.key=withKey?entry:0;
            assert(nav.observe(2,4100,s)==MirrorMove::None);
            assert(nav.observe(2,4200,s)==MirrorMove::None);
            assert(!nav.inside);
        }
    }
}

void testSalonContext() {
    using namespace mirror;
    using namespace mirrortest;
    // --- 菜单发现与控制器反查 ---
    MockObject menu{}, owner{};
    menu.init(0xD79);
    menu.at(0)=0x1111;
    menu.at(8)=Cell(LUCIA);
    menu.at(0x60)=0x2222;
    owner.init(0x2B93);
    owner.at(0xA8)=0x2222;
    owner.at(0xE0)=Cell(menu.object);
    owner.at(0x100)=Cell(menu.object);
    owner.at(0x168)=HOME_CONFIG;
    owner.at(0x170)=HOME_KIND;
    owner.at(0x180)=0x1111;
    Context probe{};
    probe.menuAt(Cell(menu.object));
    assert(probe.found==1 && probe.menus[0]==Cell(menu.object));
    MockObject other{};
    other.init(0xD79);
    other.at(8)=Cell(0x1234);
    probe.menuAt(Cell(other.object));
    assert(probe.found==1);
    probe.ownerAt(Cell(owner.object),Cell(menu.object));
    assert(probe.owners==1 && probe.matched && probe.controller==Cell(owner.object));
    // 菜单目录不是家庭镜子时不认定控制器。
    menu.at(8)=Cell(0x12345678);
    probe.ownerAt(Cell(owner.object),Cell(menu.object));
    assert(probe.owners==1 && probe.controller==Cell(owner.object));
    menu.at(8)=Cell(LUCIA);

    // 反向扫描顺带收集引用管理器的 535D 交易对象。
    MirrorRig rig;
    rig.bind(LUCIA,HOME_CONFIG,true);
    Context scan{};
    scan.ranges[0]={Cell(rig.tx.object),sizeof rig.tx.object};
    scan.menus[0]=Cell(rig.manager.object);
    scan.found=1;
    scan.reverse=true;
    scan.chunk();
    assert(scan.tradeCount==1 && scan.trades[0]==Cell(rig.tx.object));
    ControllerView view{};
    TradeSnapshot snapshot{};
    assert(view.read(Cell(rig.controller.object)) && snapshot.read(Cell(rig.tx.object)) && snapshot.belongs(view));
    assert(view.bound(true));
    snapshot.fields[7]=0;
    assert(!snapshot.belongs(view));
    // 家庭镜子按 kind 判定，配置名哈希可随角色不同。
    rig.controller.at(0x170)=0x4;
    assert(!view.read(Cell(rig.controller.object)) || true);
    assert(view.read(Cell(rig.controller.object)) && !view.matches(true));
    rig.controller.at(0x170)=HOME_KIND;
    rig.controller.at(0x168)=JASON_CONFIG;
    rig.manager.at(8)=Cell(HOME_ALT);
    assert(view.read(Cell(rig.controller.object)) && view.matches(true) && !view.matches(false,Destination{HOME_ALT,0}));
    rig.bind(LUCIA,HOME_CONFIG,true);

    // --- 交易：页面直接引用与扫描回退 ---
    context={};
    context.controller=Cell(rig.controller.object);
    context.trades[0]=Cell(rig.tx.object);
    context.tradeCount=1;
    context.rounds=1;
    shopEpoch=0; shopStarted=0; unboundEpoch=0; storeChecks=storeHits=0; watchedStock=0;
    observeShop(BIND,SHOP,0,1000);
    const U firstEpoch=shopEpoch.load();
    assert(firstEpoch==1 && shopStarted==1000);
    TradeProbe direct{};
    direct.step(1000);
    assert(direct.confirmed && direct.completed==1 && context.running==false);

    // 无直接页面引用时退回扫描候选，确认后才生效。
    MirrorRig scanRig;
    scanRig.bind(HOME_ALT,JASON_CONFIG,false);
    context={};
    context.controller=Cell(scanRig.controller.object);
    context.trades[0]=Cell(scanRig.tx.object);
    context.tradeCount=1;
    context.rounds=1;
    observeShop(BIND,SHOP,0,2000);
    TradeProbe fallback{};
    fallback.step(2000);
    assert(fallback.candidate==Cell(scanRig.tx.object) && !fallback.confirmed);
    fallback.step(2200);
    assert(fallback.confirmed && fallback.completed==1);
    observeShop(UNBIND,SHOP,0,2300);
    assert(unboundEpoch==shopEpoch.load() && shopStarted==0);

    // --- 完整会话：两位角色、多门店切换、返回恢复 ---
    const auto runSession=[&](U actor,Cell homeConfig,bool direct) {
        HomeFixture fixture(actor);
        Trial& actorTrial=fixture.tree;
        trial=actor==LUCIA ? &actorTrial : nullptr;
        jasonTrial=actor==HOME_ALT ? &actorTrial : nullptr;
        MirrorRig r;
        r.bind(actor,homeConfig,direct);
        r.model.at(0x30)=Cell(r.list.object);
        r.list.at(8)=actor==LUCIA ? 20 : 21;
        context={};
        context.controller=Cell(r.controller.object);
        context.trades[0]=Cell(r.tx.object);
        context.tradeCount=1;
        context.rounds=1;
        context.searched=true;
        storeChecks=storeHits=0; watchedStock=0;
        liveSalon={}; trade={};
        sessionWatches=true;
        observeShop(BIND,SHOP,0,3000);
        const U epoch=shopEpoch.load();
        TradeProbe checkTrade{};
        trade=checkTrade;
        trade.step(3000);
        if (!direct) trade.step(3200);
        assert(trade.confirmed && trade.epoch==epoch);

        // 中途写入失败时回滚已改字段。
        ControllerView ownerView{};
        assert(ownerView.read(Cell(r.controller.object)) && ownerView.bound(true));
        const Destination d0{actor,0}, d1{actor,1};
        LiveBinding conflict{};
        assert(conflict.prepare(context.controller,Cell(r.tx.object),ownerView,d0));
        r.tx.at(0x10)=7;
        assert(!conflict.apply() && r.tx.at(0x10)==7 && r.controller.at(0x168)==homeConfig &&
            r.tx.at(8)==homeConfig && r.manager.at(8)==Cell(actor));
        r.tx.at(0x10)=HOME_KIND;
        assert(ownerView.read(Cell(r.controller.object)) && ownerView.bound(true));

        const U catalog=actor==LUCIA ? SALON : BARBER;
        expectedModel=Cell(r.model.object);
        expectedCatalog=actor;
        LiveSalon session{};
        r.child.at(0)=LABELS[0];
        // 原生查询后只复用完整分类页，缺行及创意分类必须重建。
        session.target=d0;
        SelectionSnapshot snapshot{};
        assert(readSelectionModel(expectedModel,snapshot));
        snapshot.indexB=0;
        assert(!session.canKeepCategories(snapshot));
        r.list.at(8)=1;
        assert(session.canKeepCategories(snapshot));
        snapshot.key=entryKey(1);
        session.target=d1;
        r.list.at(8)=2;
        assert(!session.canKeepCategories(snapshot));
        r.list.at(8)=actor==LUCIA ? 20 : 21;
        session.step(3000,false);
        session.step(3050,false);
        assert(session.phase==LivePhase::Loading && liveRequests==1);
        assert(r.controller.at(0x168)==d0.config() && r.controller.at(0x170)==d0.kind());
        assert(r.tx.at(8)==d0.config() && r.tx.at(0x10)==d0.kind());
        assert(r.manager.at(8)==Cell(d0.inventory()));
        assert(r.model.at(8)==Cell(actor));
        r.finishQuery();
        r.member(d0.stock(),catalog);
        assert(storeChecks==1 && storeHits==1);
        session.step(3100,true);
        assert(liveRebuilds==0);
        session.step(3200,false);
        assert(liveRebuilds==1);
        r.child.at(0)=HAIR;
        session.step(3300,false);
        assert(session.phase==LivePhase::Shopping);
        r.child.at(0)=actor==LUCIA ? ROOT : BARBER_ROOT;
        session.step(3400,false);
        assert(session.phase==LivePhase::Returning && r.controller.at(0x168)==homeConfig);
        assert(r.tx.at(8)==homeConfig && r.tx.at(0x10)==HOME_KIND && r.manager.at(8)==Cell(actor));
        assert(r.model.at(8)==Cell(actor));
        session.step(3500,false);
        assert(liveRequests==2);
        assert(fixture.slot==Cell(&actorTrial.compact.root));
        r.finishQuery();
        session.step(3550,true);
        assert(fixture.slot==Cell(&actorTrial.home) && liveRebuilds==1);
        session.step(3600,false);
        assert(liveRebuilds==2 && !session.busy() && !session.failedEpoch);
        assert(homeFocusCalls==1);

        // 同一轮镜子切换到第二家门店：库存、配置与交易都使用新门店。
        r.child.at(0)=entryKey(1);
        session.step(3700,false);
        assert(session.phase==LivePhase::Loading && liveRequests==3);
        assert(r.controller.at(0x168)==d1.config() && r.tx.at(8)==d1.config());
        assert(r.manager.at(8)==Cell(d1.inventory()) && r.model.at(8)==Cell(actor));
        r.finishQuery();
        const U checksBefore=storeChecks.load(), hitsBefore=storeHits.load();
        r.member(d1.stock(),catalog);
        assert(storeChecks==checksBefore+1 && storeHits==hitsBefore+1);
        session.step(3800,false);
        assert(liveRebuilds==3);
        r.child.at(0)=actor==LUCIA ? ROOT : BARBER_ROOT;
        session.step(3900,false);
        assert(session.phase==LivePhase::Returning && r.controller.at(0x168)==homeConfig && r.tx.at(8)==homeConfig);
        session.step(4000,false);
        assert(liveRequests==4);
        r.finishQuery();
        // 模拟主页缺行，确认只补一次完整查询。两个角色均走精简路径。
        r.list.at(8)=2;
        session.step(4100,false);
        assert(fixture.slot==Cell(&actorTrial.home) && liveRebuilds==4);
        {
            assert(session.phase==LivePhase::Returning && !actorTrial.compact.ready);
            session.step(4110,false);
            assert(liveRequests==5 && fixture.slot==Cell(&actorTrial.home));
            r.finishQuery();
            r.list.at(8)=actor==LUCIA ? 20 : 21;
            session.step(4120,false);
            assert(liveRebuilds==5 && !session.busy() && !session.failedEpoch);
            assert(homeFocusCalls==2);

            // 原生请求失败、超时和中途退出均须恢复已发布的完整目录。
            actorTrial.compact.ready=true;
            for (U scenario=0;scenario<3;++scenario) {
                LiveSalon aborting{};
                assert(aborting.binding.prepare(context.controller,Cell(r.tx.object),ownerView,d0));
                aborting.target=d0;
                aborting.epoch=epoch;
                aborting.phase=LivePhase::Returning;
                aborting.deadline=5100;
                rejectRequest=scenario==0;
                aborting.step(5000,false);
                rejectRequest=false;
                if (scenario) {
                    assert(fixture.slot==Cell(&actorTrial.compact.root));
                    if (scenario==1) aborting.step(5200,false);
                    else {
                        observeShop(UNBIND,SHOP,0,5050);
                        aborting.step(5051,false);
                    }
                    r.finishQuery();
                }
                assert(!aborting.busy() && fixture.slot==Cell(&actorTrial.home));
            }
        }
        liveSalon={}; trade={};
        trial=jasonTrial=nullptr;
        observeShop(UNBIND,SHOP,0,4200);
    };
    homeFocusCalls=liveRequests=liveRebuilds=0;
    runSession(LUCIA,HOME_CONFIG,true);
    homeFocusCalls=liveRequests=liveRebuilds=0;
    runSession(HOME_ALT,JASON_CONFIG,false);

    // 选择模型与跨模块列表。
    MirrorRig sel;
    sel.bind(LUCIA,HOME_CONFIG,true);
    SelectionSnapshot selected{};
    assert(readSelectionModel(Cell(sel.model.object),selected) && selected.key==LABELS[0]);
    assert(selected.indexA==2 && selected.indexB==3 && selected.cursor==0xFFFFFFFF);
    sampleGroups(selected);
    assert(selected.sizes[0]==5 && selected.sizes[2]==7 && selected.visibleGroups==5);
    sel.list.object[0]=0;
    sel.list.at(8)=2;
    SelectionSnapshot groups{};
    assert(readSelectionModel(Cell(sel.model.object),groups) && !(groups.valid&1));
    sampleGroups(groups);
    assert(groups.visibleGroups==2);
    sel.list.init(0xAF58);
    sel.list.at(8)=5;
    sel.model.at(0x18)=1;
    sel.controller.at(0x68)=0;
    assert(readSelectionModel(Cell(sel.model.object),selected) && selected.indexA==1);
    sel.child.object[0]=0;
    SelectionSnapshot crossModule{};
    assert(readSelectionModel(Cell(sel.model.object),crossModule) && crossModule.key==LABELS[0]);
    sel.child.at(0)=0x12345678;
    SelectionSnapshot unknown{};
    assert(readSelectionModel(Cell(sel.model.object),unknown) && !unknown.key && !(unknown.valid&8));
    sessionWatches=false;
    context={};
    trade={};
    context={};
    assert(catalogKey(HOME_ALT) && catalogKey(BARBER) && catalogKey(NAIL_SALON) && !catalogKey(0));
    lastHomeQuery=0;
    watchedStock=0;
    storeChecks=storeHits=0;
    Cell args[]{HOME_ALT,0xABCDEF0011223344ULL,0x87654321};
    Cell result[]{0xAABBCCDDEEFF0011ULL,0x1122334455667788ULL};
    observe(ENTRIES,args,3,result);
    assert(lastHomeQuery.load()!=0);
    const Cell binding[]{SHOP,0x123456789ABCDEF0ULL};
    observe(BIND,binding,2,nullptr);
    assert(shopStarted.load()!=0);
    observeShop(UNBIND,SHOP,0,6000);
}

void testRideHud() {
    const auto hd = rideHud::layout({1280,720},{3840,2160});
    assert(hd.center.x==1141 && hd.center.y==693 && hd.surface.cx==144);
    const auto wide = rideHud::layout({2560,1080},{1920,1080});
    assert(wide.center.x==2032 && wide.center.y==1040);
    const auto nativeWide = rideHud::layout({2560,1080},{2560,1080});
    assert(nativeWide.center.x==2352 && nativeWide.center.y==1040);
    const auto tall = rideHud::layout({1920,1200},{1920,1080});
    assert(tall.center.x==1712 && tall.center.y==1100);
    const auto fallback = rideHud::layout({1920,1080},{});
    assert(fallback.center.x==1712 && fallback.center.y==1040);
    rideHud::Prompt prompt;
    assert(prompt.create());
    for (int scale : {1,2}) {
        assert(prompt.resize({216*scale,58*scale}));
        std::string xboxBadge;
        for (auto source : {Device::Keyboard,Device::Xbox,Device::PlayStation}) {
            for (bool english : {false,true}) {
                assert(prompt.paint(source,0,false,english));
                const auto alpha = [&](int x,int y) {
                    return prompt.pixels[4*(y*scale*prompt.size.cx+x*scale)+3];
                };
                // 在按键字形右侧采样，确认只有可用状态的按钮底色提亮。
                const auto buttonRed = [&] { return prompt.pixels[4*(29*scale*prompt.size.cx+195*scale)+2]; };
                assert(buttonRed()==190);
                assert(alpha(187,29)>200 && alpha(0,0)==0);
                bool label{};
                for (int x=0; x<150; ++x)
                    for (int y=0; y<58; ++y) label |= alpha(x,y)>200;
                assert(label && !alpha(187,14));
                assert(prompt.paint(source,1,true,english) && alpha(187,14)>200);
                assert(buttonRed()==220);
                if (!english && source != Device::Keyboard) {
                    const std::string bitmap(reinterpret_cast<char*>(prompt.pixels),4*prompt.size.cx*prompt.size.cy);
                    if (source == Device::Xbox) xboxBadge = bitmap;
                    else assert(bitmap == xboxBadge);
                }
            }
        }
    }
}
void testRideOrder() {
    using namespace rideInput;
    assert(suspended(0x072B3FF4,1) && !suspended(0x072B3FF4,2));
    assert(suspended(0xD058819F,2) && !suspended(0xD058819F,1));
    assert(!suspended(0,3) && !suspended(0x072B3FF4,12));
    assert(wantedRestriction(1,1) && !wantedRestriction(0,1));
    assert(!wantedRestriction(2,0) && !wantedRestriction(2,2) && !wantedRestriction(2,3));
    const Waypoint a{0x3F80000040000000ULL, 0xFFFFFFFF40400000ULL};
    assert(validPoint(true, a) && !validPoint(false, a));
    assert(!validPoint(true, {}) && !validPoint(true, {a[0], 0x7FC00000}));
    assert(idle(0, 0, 255, false) && idle(0, 0, 0, false));
    assert(awaitingPickup(1, 4, 1, true) && awaitingPickup(2, 2, 1, true));
    assert(!awaitingPickup(1, 4, 6, true) && !awaitingPickup(1, 4, 1, false));
    assert(!idle(1, 0, 255, false) && !idle(0, 1, 255, false));
    assert(!idle(0, 0, 1, false) && !idle(0, 0, 0, true));
    const std::array<Cell, 6> expected{123, 1, 0, a[0], 0x40400000, 1};
    assert(orderArgs(123, a) == expected);
    std::atomic<Cell> pending{100};
    assert(!consume(pending, false));
    assert(consume(pending, true) == 100 && !consume(pending, true));
    assert(timely(8100, 100) && !timely(8101, 100) && !timely(99, 100) && !timely(1, 0));
    int calls = 0;
    Cell result{};
    const auto mock = [&](U module, U offset, const Cell* args, int n, Cell* ret, int count) {
        assert(module == 0x0E8E47D1 && offset == 0x2698A4 && n == 6 && count == 1);
        assert(std::equal(expected.begin(), expected.end(), args));
        *ret = ++calls == 2 ? 0 : 1;
        return calls != 1;
    };
    assert(submit(mock, expected, result) == Outcome::Failed);
    assert(submit(mock, expected, result) == Outcome::Unconfirmed);
    assert(submit(mock, expected, result) == Outcome::Submitted && calls == 3);
}
void testRideInput() {
    using D = meditation::Device;
    rideInput::MapHold h;
    for (Cell now=100;now<=1500;now+=100) assert(!h.update(now,0,D::Keyboard,true,false,false));
    assert(!h.update(1600,1,D::Keyboard,true,false,false));
    assert(!h.input.start);
    h.update(1700,1,D::Keyboard,false,false,false);
    for (Cell now=1800;now<2500;now+=100) assert(!h.update(now,1,D::Keyboard,true,false,false));
    assert(h.input.progress>0.5f);
    assert(!h.update(2500,2,D::Keyboard,true,false,false) && !h.input.start);
    h.update(2600,2,D::Xbox,false,false,false);
    for (Cell now=2700;now<3700;now+=100) assert(!h.update(now,2,D::Xbox,false,true,false));
    assert(h.update(3700,2,D::Xbox,false,true,false));
    assert(!h.update(3800,2,D::Xbox,false,true,false));
    assert(!h.update(3900,2,D::Xbox,false,true,true) && !h.input.progress);
    assert(!h.update(4000,2,D::Xbox,true,true,false));
    h.update(4100,2,D::Keyboard,false,false,false);
    h.update(4200,2,D::Keyboard,true,false,false);
    assert(!h.update(4300,2,D::Keyboard,false,false,false) && !h.input.start);
    h.update(4400,2,D::Keyboard,true,false,false);
    assert(!h.update(4500,0,D::Keyboard,true,false,false) && !h.input.progress);
    h.update(4600,3,D::Keyboard,false,false,false);
    for (Cell now=4700;now<5700;now+=100) assert(!h.update(now,3,D::Keyboard,true,false,false));
    assert(h.update(5700,3,D::Keyboard,true,false,false));
}
// 使用独立临时目录验证首次创建、重载和各数据文件的实际位置。
void testDataDirectory() {
    wchar_t temp[MAX_PATH]{},parent[MAX_PATH]{};
    assert(GetTempPathW(MAX_PATH,temp) && GetTempFileNameW(temp,L"gtp",0,parent));
    assert(DeleteFileW(parent) && CreateDirectoryW(parent,nullptr));
    const std::wstring root=std::wstring(parent)+L"\\LittleViceTweaks";
    assert(settings::loadFrom(parent));
    assert(settings::file==root+L"\\settings.ini");
    auto options=settings::current;
    options.visitedOnly=true;
    options.salonEnabled=false;
    options.lightLevel=7;
    options.caseLinkEnabled=false;
    options.caseInterval=350;
    assert(settings::save(options) && settings::loadFrom(parent));
    assert(settings::current.visitedOnly && !settings::current.salonEnabled && settings::current.lightLevel==7);
    assert(!settings::current.caseLinkEnabled && settings::current.caseInterval==350);
    // 菜单保存写入 [RandomEvent] 段，默认两个开关开启。
    assert(settings::current.eventNotify && settings::current.eventManual);
    assert(settings::current.eventCount==3 && settings::current.eventRadius==1000);
    assert(settings::current.eventKey==(settings::ALT|'6'));
    assert(settings::read(L"RandomEvent",L"Notify",L"")==L"1" && settings::read(L"RandomEvent",L"Manual",L"")==L"1");
    assert(settings::read(L"RandomEvent",L"Count",L"")==L"3" && settings::read(L"RandomEvent",L"Radius",L"")==L"1000");
    assert(settings::read(L"RandomEvent",L"Key",L"")==L"ALT+6");
    // 冥想已移除立即完成快捷键，保存时不再写入 QuickFinish。
    assert(settings::read(L"Meditation",L"QuickFinish",L"NONE")==L"NONE");
    // 没有新段时按旧 Experimental.RandomEventAlert 迁移：false 关闭，其余开启。
    for (const auto* value : {L"true",L"false",L"1",L"invalid"}) {
        const bool enabled=!wcscmp(value,L"true") || !wcscmp(value,L"1");
        assert(WritePrivateProfileStringW(L"RandomEvent",nullptr,nullptr,settings::file));
        assert(WritePrivateProfileStringW(L"Experimental",L"RandomEventAlert",value,settings::file));
        assert(settings::loadFrom(parent));
        assert(settings::current.eventNotify==enabled && settings::current.eventManual==enabled);
        assert(settings::save(settings::current) && settings::loadFrom(parent));
        assert(settings::current.eventNotify==enabled && settings::current.eventManual==enabled);
    }
    // 字段越界或与其它快捷键冲突时收回默认值。
    assert(WritePrivateProfileStringW(L"RandomEvent",L"Count",L"9",settings::file));
    assert(WritePrivateProfileStringW(L"RandomEvent",L"Radius",L"1300",settings::file));
    assert(WritePrivateProfileStringW(L"RandomEvent",L"Key",L"Ctrl+8",settings::file));
    assert(settings::loadFrom(parent));
    assert(settings::current.eventCount==3 && settings::current.eventRadius==1500);
    assert(settings::current.eventKey==(settings::ALT|'6'));
    assert(WritePrivateProfileStringW(L"RandomEvent",L"Radius",L"1700",settings::file));
    assert(WritePrivateProfileStringW(L"RandomEvent",L"Key",L"Alt+4",settings::file));
    assert(settings::loadFrom(parent));
    assert(settings::current.eventRadius==1500 && settings::current.eventKey==(settings::ALT|'6'));
    assert(WritePrivateProfileStringW(L"RandomEvent",L"Radius",L"2000",settings::file));
    assert(WritePrivateProfileStringW(L"RandomEvent",L"Key",L"Ctrl+Alt+F5",settings::file));
    assert(settings::loadFrom(parent));
    assert(settings::current.eventRadius==2000 && settings::current.eventKey==(settings::CTRL|settings::ALT|VK_F5));
    // 配置文件中的单键也按检索快捷键读取。
    assert(WritePrivateProfileStringW(L"RandomEvent",L"Key",L"G",settings::file));
    assert(settings::loadFrom(parent) && settings::current.eventKey=='G');
    assert(WritePrivateProfileStringW(L"RandomEvent",L"Key",L"F7",settings::file));
    assert(settings::loadFrom(parent) && settings::current.eventKey==VK_F7);
    // 菜单键也占用 Alt+6 时检索键无法回退默认值，置空并在菜单中显示未设置。
    assert(WritePrivateProfileStringW(L"General",L"Menu",L"Alt+6",settings::file));
    assert(WritePrivateProfileStringW(L"RandomEvent",L"Key",L"Alt+6",settings::file));
    assert(settings::loadFrom(parent) && settings::current.eventKey==0 && settings::current.menu==(settings::ALT|'6'));
    assert(std::string_view(menu::value(menu::EventKey)) == "Not set");
    assert(WritePrivateProfileStringW(L"General",L"Menu",L"Ctrl+8",settings::file));
    // 击碎间隔超过范围时收回 50–1000 毫秒。
    assert(WritePrivateProfileStringW(L"CaseLink",L"Interval",L"5000",settings::file));
    assert(settings::loadFrom(parent) && settings::current.caseInterval==settings::MAX_CASE_INTERVAL);
    assert(WritePrivateProfileStringW(L"CaseLink",L"Interval",L"30",settings::file));
    assert(settings::loadFrom(parent) && settings::current.caseInterval==settings::MIN_CASE_INTERVAL);
    assert(settings::save(settings::current) && settings::loadFrom(parent));
    assert(settings::current.caseInterval==settings::MIN_CASE_INTERVAL);
    mirror::VisitBook book{};
    book.load();
    assert(book.path==root+L"\\salon.ini" && book.remember(2));
    mirror::VisitBook again{};
    again.load();
    assert(again.order[2]==1);
    assert(DeleteFileW(book.path) && DeleteFileW(settings::file));
    assert(RemoveDirectoryW(root.c_str()) && RemoveDirectoryW(parent));
    settings::current={};
    settings::dataDirectory.clear();
    settings::file[0]=0;
}

#include "game-menu.h"
#include "tag-probe.h"
#include "random-event-probe.h"
#include "random-event-test.h"

void checkRoster() {
    using namespace tagRoster;
    const Member base{0x73, 0x701A77A4, 0xCBC14F15, true, false, false};
    assert(!exclude(base, base));
    for (int field = 0; field < 6; ++field) {
        Member other = base;
        switch (field) {
        case 0: other.owner = 0x72; break;
        case 1: other.script = 0; break;
        case 2: other.relation = 0; break;
        case 3: other.mission = false; break;
        case 4: other.dead = true; break;
        case 5: other.player = true; break;
        }
        assert(exclude(base, other));
    }
    static int destroyed{};
    rosterMock = []() -> Cell* {
        switch (mockId) {
        case CREATE: assert(mockArgs[0] == 1); mockResult[0] = 7; break;
        case VALID: case tagProbe::EXISTS: case tagProbe::PED: case tagProbe::MISSION:
        case tagProbe::THREAD_ACTIVE: mockResult[0] = 1; break;
        case tagProbe::OWNER: mockResult[0] = mockArgs[1] == 3 ? 0x72 : 0x73; break;
        case tagProbe::THREAD_HASH: mockResult[0] = 0xCBC14F15; break;
        case tagProbe::RELATION: mockResult[0] = 0x701A77A4; break;
        case COORDS: mockResult[0] = std::bit_cast<U>(10.f); break;
        case NEAR_POINT:
            assert(argcNative == 5 && mockArgs[2] == std::bit_cast<U>(150.f) && mockArgs[3] == 7 && mockArgs[4] == 1);
            mockResult[0] = 4; break;
        case SET_SIZE: mockResult[0] = 4; break;
        case ITEM: assert(mockArgs[1] == 7); mockResult[0] = mockArgs[0] + 1; break;
        case ENTITY: mockResult[0] = 42; mockResult[1] = mockArgs[0] == 4 ? 2 : mockArgs[0]; break;
        case DESTROY: assert(mockArgs[0] == 7); ++destroyed; break;
        case PLAYER: case tagProbe::DEAD: break;
        default: assert(false);
        }
        return mockResult;
    };
    scan({Entity{42,1}, Entity{42,2}, Entity{}}, tagState::roster);
    assert(!tagState::roster.count && !destroyed);
    scan({Entity{}, Entity{42,1}, Entity{}}, tagState::roster);
    assert(destroyed == 1);
    assert(tagState::roster.count == 1 && tagState::roster.others[0] == (Entity{42,2}));
    static bool marked{};
    rosterMock = []() -> Cell* {
        assert(argcNative == 2 && mockArgs[0] == 42);
        assert(mockId == tagProbe::EXISTS || mockId == tagProbe::PED || mockId == tagState::QUERY);
        if (mockId == tagState::QUERY && mockArgs[1] == 99) return nullptr;
        mockResult[0] = mockId != tagState::QUERY || (mockArgs[1] == 1 && marked);
        return mockResult;
    };
    tagState::ready = true;
    const Entity a{42,1}, b{42,2};
    assert(tagState::query(a)==0);
    marked=true;
    assert(tagState::query(a)==1 && tagState::query(b)==0);
    marked=false;
    assert(tagState::query(a)==0);
    assert(tagState::query({42,99}) == tagState::UNKNOWN);
    tagState::reset();
    tagState::ready = false;
    assert(!tagState::trigger && !tagState::roster.count);
    rosterMock = nullptr;
    puts("Tag roster and read-only tag state tests passed");
}

void checkTagLink() {
    static int calls{};
    static bool anchorTagged{};
    static std::array<bool, 7> tagged{false, false, true, false, false, false, false};
    static int removals{};
    rosterMock = []() -> Cell* {
        const Cell ped = mockArgs[1];
        switch (mockId) {
        case tagProbe::EXISTS: case tagProbe::PED: case tagProbe::MISSION:
        case tagProbe::THREAD_ACTIVE: mockResult[0] = 1; break;
        case tagProbe::OWNER: mockResult[0] = ped == 3 ? 0x72 : 0x73; break;
        case tagProbe::THREAD_HASH: mockResult[0] = 0xCBC14F15; break;
        case tagProbe::RELATION: mockResult[0] = 0x701A77A4; break;
        case tagProbe::DEAD: mockResult[0] = ped == 4; break;
        case tagRoster::PLAYER: break;
        case tagState::QUERY:
            mockResult[0] = ped == 1 ? anchorTagged : tagged.at(size_t(ped));
            break;
        case tagLink::ADD_TAG:
            assert(argcNative == 3 && mockArgs[0] == 42 && (ped == 5 || ped == 6) && mockArgs[2] == 0);
            assert(!tagged.at(size_t(ped)));
            ++calls;
            tagged.at(size_t(ped)) = true;
            return nullptr; // 原生添加无返回值，必须通过状态查询验证。
        case tagLink::REMOVE_TAG:
            assert(argcNative == 2 && mockArgs[0] == 42 && (ped == 2 || ped == 5 || ped == 6));
            assert(tagged.at(size_t(ped)));
            ++removals;
            tagged.at(size_t(ped)) = false;
            return nullptr;
        default: assert(false);
        }
        return mockResult;
    };
    tagState::ready = tagLink::ready = true;
    tagState::anchor = {42, 1};
    tagState::trigger = 1000;
    tagState::before = {950, tagState::anchor, 0};
    auto& snapshot = tagState::roster;
    snapshot.count = 6;
    for (U i = 0; i < snapshot.count; ++i) snapshot.others[i] = {42, i + 1};
    const auto run = [](bool nativeInput) {
        tagLink::trial = {1000, nativeInput};
        tagLink::decide();
        tagLink::decide();
    };
    run(true); // 目标仍未标记
    anchorTagged = true;
    run(false);
    tagState::before.value = tagState::UNKNOWN;
    run(true);
    tagState::before.value = 1;
    anchorTagged = false;
    run(true); // 取消接口不可用
    assert(calls == 0 && removals == 0);
    tagLink::removeReady = true;
    tagState::before.value = 0;
    anchorTagged = true;
    snapshot.count = 4;
    run(true); // 仅有自己、已标记、其他归属、死亡对象
    assert(calls == 0);
    snapshot.count = 6;
    run(true); // 两个可用候选全部标记，保留已有标记
    assert(calls == 2 && tagged[2] && tagged[5] && tagged[6]);
    tagState::before.value = 1;
    run(true); // 状态没有变化
    anchorTagged = false;
    run(false); // 没有游戏原生输入
    assert(removals == 0);
    tagged[3] = tagged[4] = true;
    run(true); // 含原本手动标记的对象，排除其他据点和死亡对象
    assert(removals == 3 && !tagged[2] && !tagged[5] && !tagged[6]);
    assert(tagged[3] && tagged[4] && calls == 2);
    run(true);
    assert(removals == 3);
    tagState::reset();
    tagState::ready = tagLink::ready = tagLink::removeReady = false;
    rosterMock = nullptr;
    puts("Group tag and untag tests passed");
}

void checkTagDelta() {
    using namespace tagDelta;
    static std::array<bool, 20> states{};
    static U reads{};
    rosterMock = []() -> Cell* {
        if (mockId == tagState::QUERY) {
            ++reads;
            mockResult[0] = states.at(size_t(mockArgs[1]));
        } else {
            assert(mockId == tagProbe::EXISTS || mockId == tagProbe::PED);
            mockResult[0] = 1;
        }
        return mockResult;
    };
    tagState::ready = true;
    cache.clear();
    for (U i = 1; i <= 16; ++i) cache.add({42, i});
    tick(800);
    assert(!reads);
    cache.sightUntil = 1500;
    tick(900);
    tick(910);
    assert(reads == BUDGET);
    tick(940);
    assert(reads == 16);
    cache.physicalAt = 1000;
    assert(!tagProbe::shouldTrigger(1000, false));
    assert(waiting(1100) && tagProbe::shouldTrigger(1110, true));
    freeze(1110);
    assert(cutoff == 1000 && !waiting(1201));
    tagProbe::followAt = 1360;
    assert(!tagProbe::shouldTrigger(1220, true));
    tagProbe::followAt = 0;
    assert(!resolve().at);
    // 准星指向第一个人，实际变化的是第二个人，两个句柄的第一槽相同。
    const Entity actual{42, 2};
    states[2] = true;
    auto result = resolve();
    assert(result.ped == actual && result.value == 0);
    states[1] = true;
    assert(!resolve().at);
    states[1] = states[2] = false;
    auto* row = cache.find(actual);
    row->update({950, actual, 1});
    result = resolve();
    assert(result.ped == actual && result.value == 1);
    // 与按键同时刻、过期超过上限、未知状态都不能作为前态（时间轴整体后移，避免无符号下溢）。
    cutoff = 1000 + MAX_AGE;
    row->update({cutoff, actual, 1});
    assert(!resolve().at);
    row->update({999, actual, 1});
    assert(!resolve().at);
    row->update({1000, actual, 1});
    assert(resolve().at);
    row->update({950, actual, tagState::UNKNOWN});
    assert(!resolve().at);
    cutoff = 1000;
    // 满员名单持续轮转并定时刷新：刷新不重置游标，所有 NPC 都在基线有效期内被采样。
    constexpr U crowd = tagRoster::LIMIT;
    static std::array<Cell, crowd + 1> lastSeen{}, maxGap{};
    static Cell nowTick{};
    static U rosterNow{}, seenCount{};
    rosterMock = []() -> Cell* {
        switch (mockId) {
        case tagState::QUERY: {
            const size_t id = size_t(mockArgs[1]);
            assert(mockArgs[0] == 42 && id >= 1 && id <= crowd);
            if (lastSeen[id]) maxGap[id] = std::max(maxGap[id], nowTick - lastSeen[id]);
            else ++seenCount;
            lastSeen[id] = nowTick;
            mockResult[0] = 0;
            break;
        }
        case tagProbe::EXISTS: case tagProbe::PED: mockResult[0] = 1; break;
        case tagRoster::COORDS: mockResult[0] = std::bit_cast<U>(10.f); break;
        case tagRoster::CREATE: mockResult[0] = 7; break;
        case tagRoster::VALID: mockResult[0] = 1; break;
        case tagRoster::NEAR_POINT: case tagRoster::SET_SIZE: mockResult[0] = rosterNow; break;
        case tagRoster::ITEM: mockResult[0] = mockArgs[0] + 1; break;
        case tagRoster::ENTITY: mockResult[0] = 42; mockResult[1] = mockArgs[0]; break;
        case tagRoster::DESTROY: break;
        default: assert(false);
        }
        return mockResult;
    };
    const auto rotate = [](U count, Cell limit) {
        cache.clear();
        rosterNow = count;
        lastSeen = {};
        maxGap = {};
        seenCount = 0;
        cache.sightUntil = 1000000000;
        Cell nextRefresh = 100000;
        for (Cell frame = 100000; frame < 100000 + 8000; frame += 16) {
            nowTick = frame;
            if (frame >= nextRefresh) {
                collect(frame, {42, 1});
                assert(cache.size == count);
                nextRefresh = frame + REFRESH_MS;
            }
            tick(frame);
        }
        assert(seenCount == count);
        for (U id = 1; id <= count; ++id) assert(lastSeen[id] && maxGap[id] <= limit);
    };
    rotate(crowd, MAX_AGE);
    rotate(22, 800);
    cache.clear();
    tagState::ready = false;
    rosterMock = nullptr;
    puts("Tag delta and sampling budget tests passed");
}

void checkTagActions() {
    using namespace tagAction;
    controls = true;
    rosterMock = []() -> Cell* {
        assert(argcNative == 2 && mockArgs[0] == 0 && mockArgs[1] == INPUT_TAG);
        mockResult[0] = mockId == HELD || mockId == DOWN;
        return mockResult;
    };
    reset();
    assert(poll());
    assert(!poll() && priorHeld);
    rosterMock = nullptr;
    controls = false;
    reset();
    assert(!priorHeld);
    puts("Tag input poll tests passed");
}

void checkTagProbe() {
    using namespace tagProbe;
    constexpr WORD RIGHT = XINPUT_GAMEPAD_DPAD_RIGHT;
    Input pad{};
    assert(!pad.press(true, RIGHT, false));
    Input keys{};
    assert(keys.press(false, 0, false, true, true));
    assert(!keys.press(true, RIGHT, false, true));
    assert(!keys.press(true, RIGHT, false));
    assert(!keys.press(true, 0, false));
    assert(keys.press(true, 0, false, false, true));
    assert(!keys.press(true, 0, true, true, true));
    step(100, false, 0, false, false, false);
    assert(!active);
    step(200, false, 0, false, false, false);
    assert(!active);
    assert(!pad.press(true, 0, false));
    assert(pad.press(true, RIGHT, false));
    assert(!pad.press(true, RIGHT, false));
    assert(!pad.press(false, 0, false));
    assert(!pad.press(true, RIGHT, false));
    assert(!pad.press(true, 0, false));
    assert(!pad.press(true, RIGHT, true));
    assert(!pad.press(true, RIGHT, false));
}

int main() {
    menuInput::checkOwner();
    checkTagActions();
    checkRoster();
    checkTagLink();
    checkTagDelta();
    checkTagProbe();
    checkRandomEvents();
    testDataDirectory();

    testMirror();
    testMirrorNavigation();
    testSalonContext();
    testRideHud();
    testRideOrder();
    testRideInput();
    using namespace settings;
    assert(parse(L"CTRL+8") == current.menu);
    assert(parse(L"SHIFT+ALT+F12") == (SHIFT | ALT | VK_F12));
    assert(!parse(L"CTRL+CTRL+8") && !parse(L"ALT+F4") && !parse(L"A"));
    assert(!parse(L"CTRL+INSERT") && !parse(L"CTRL+F13"));
    // 检索快捷键允许单键，默认解析仍要求修饰键。
    assert(parse(L"G", true) == 'G' && parse(L"F7", true) == VK_F7 && parse(L"ALT+6", true) == (ALT | '6'));
    assert(!parse(L"G") && !parse(L"CTRL", true) && !parse(L"ALT+F4", true) && !parse(L"F13", true));
    wcscpy_s(file, L".\\settings-test.ini");
    menu::row=menu::SalonMode;
    menu::change(1);
    assert(current.visitedOnly && read(L"Salon",L"VisitedOnly",L"")==L"1");
    menu::change(-1);
    assert(!current.visitedOnly);
    menu::row=menu::SalonList;
    menu::change(1);
    assert(!current.salonEnabled && read(L"Salon",L"Enabled",L"")==L"0");
    menu::change(-1);
    assert(current.salonEnabled);
    menu::row=menu::Meditation;
    menu::protectMenuActions(0,100,false);
    assert(!blockedActions);
    menu::actions.note(VK_RIGHT);
    menu::protectMenuActions(0,110,true);
    assert(blockedActions==menu::ARROWS.size()+1 && blockedControls[0]==0x22E0F7E7);
    blockedActions=0;
    menu::protectMenuActions(0,409,false);
    assert(blockedActions==menu::ARROWS.size()+1);
    blockedActions=0;
    menu::protectMenuActions(XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_B,410,false);
    assert(blockedActions==menu::ACCEPT.size()+menu::CANCEL.size());
    blockedActions=0;
    menu::actions.note(VK_ESCAPE);
    menu::protectMenuActions(0,720,false);
    assert(blockedActions==menu::CANCEL.size()+menu::PAUSE.size());
    blockedActions=0;
    menu::protectMenuActions(0,1020,false);
    assert(!blockedActions);
    menu::actions.note(VK_BACK);
    menu::protectMenuActions(0,1030,false);
    assert(blockedActions==menu::CANCEL.size());
    blockedActions=0;
    assert(!menu::handle(VK_BACK));
    assert(menu::handle(current.menu) && menu::open);
    for (auto mode:{menu::Mode::Capture,menu::Mode::Confirm}) {
        menu::mode=mode;
        assert(menu::handle(VK_BACK) && menu::open && menu::mode==menu::Mode::Browse);
    }
    assert(menu::handle(VK_BACK) && !menu::open);
    menu::dismiss();
    assert(menu::navigationHeld(XINPUT_GAMEPAD_DPAD_LEFT));
    assert(menu::navigationHeld(XINPUT_GAMEPAD_DPAD_RIGHT));
    assert(!menu::navigationHeld(0));
    menu::InputGuard guard;
    assert(!menu::handle(VK_GAMEPAD_LEFT_THUMBSTICK_BUTTON));
    assert(!menu::handle(VK_GAMEPAD_RIGHT_THUMBSTICK_BUTTON));
    assert(!menu::open && current.english && readEnglish());
    // 验证缺省语言，并切换至中文继续测试已有配置。
    assert(WritePrivateProfileStringW(L"General", L"Language", nullptr, file));
    assert(readEnglish());
    menu::row = menu::Language;
    menu::change(1);
    assert(!current.english && !readEnglish());
    menu::row = menu::Meditation;
    assert(guard.block(100, true, false));
    assert(guard.block(600, false, true) && guard.block(700, false, false));
    assert(!guard.block(751, false, false));
    assert(menu::handle(current.menu) && menu::open);
    menu::mode = menu::Mode::Capture;
    menu::guard.closing = true;
    assert(menu::handle(VK_GAMEPAD_MENU));
    assert(!menu::open && !menu::swallowFrame && !menu::guard.closing && menu::mode == menu::Mode::Browse);
    assert(menu::handle(current.menu));
    assert(menu::row == menu::Meditation && !menu::visible(menu::Enabled));
    menu::handle(VK_GAMEPAD_DPAD_DOWN);
    assert(menu::row == menu::Lighting);
    menu::handle(VK_GAMEPAD_A);
    assert(menu::row==menu::Light && menu::currentPage().size==1);
    menu::handle(VK_GAMEPAD_DPAD_UP);
    assert(menu::row==menu::Light && !menu::visible(menu::Enabled));
    menu::handle(VK_GAMEPAD_B);
    assert(menu::open && menu::row==menu::Lighting && menu::atRoot());
    menu::handle(VK_GAMEPAD_DPAD_UP);
    assert(menu::currentPage().size==9);
    menu::handle(VK_UP);
    assert(menu::row==menu::General && menu::currentPage().first(4)==5);
    menu::handle(VK_DOWN);
    assert(menu::row==menu::Meditation && menu::currentPage().first(4)==0);
    menu::handle(VK_GAMEPAD_B);
    assert(!menu::open);
    menu::handle(current.menu);
    menu::handle(VK_RETURN);
    assert(menu::row==menu::Enabled);
    menu::handle(VK_RETURN);
    assert(!current.enabled);
    assert(current.rideEnabled && menu::value(menu::Ride) == "已开启");
    // 家庭镜子为独立分组，快速冥想只保留启用开关。
    menu::row = menu::Salon;
    menu::handle(VK_RETURN);
    assert(menu::visible(menu::SalonList) && menu::visible(menu::SalonMode));
    assert(menu::row == menu::SalonList);
    menu::handle(VK_RETURN);
    assert(!current.salonEnabled && !menu::value(menu::SalonList).empty());
    menu::handle(VK_RETURN);
    assert(current.salonEnabled);
    menu::handle(VK_DOWN);
    assert(menu::row == menu::SalonMode);
    menu::handle(VK_RIGHT);
    assert(current.visitedOnly && read(L"Salon", L"VisitedOnly", L"") == L"1");
    menu::handle(VK_LEFT);
    assert(!current.visitedOnly);
    // 据点联动标记为独立分组，展开后提供启用开关。
    menu::handle(VK_BACK);
    assert(menu::open && menu::row==menu::Salon);
    menu::handle(VK_DOWN);
    assert(menu::row==menu::Tag);
    menu::handle(VK_RETURN);
    assert(menu::visible(menu::TagEnabled));
    assert(menu::row == menu::TagEnabled);
    menu::handle(VK_LEFT);
    assert(!current.tagEnabled && read(L"TagLink", L"Enabled", L"") == L"0");
    menu::handle(VK_RIGHT);
    assert(current.tagEnabled && read(L"TagLink", L"Enabled", L"") == L"1");
    menu::handle(VK_ESCAPE);
    assert(menu::open && menu::row==menu::Tag);
    assert(!menu::visible(menu::TagEnabled));
    // 展柜联动为独立分组，提供启用开关和击碎间隔。
    menu::row = menu::CaseLink;
    menu::handle(VK_RETURN);
    assert(menu::visible(menu::CaseLinkEnabled) && menu::visible(menu::CaseInterval));
    assert(menu::row == menu::CaseLinkEnabled);
    menu::handle(VK_LEFT);
    assert(!current.caseLinkEnabled && read(L"CaseLink", L"Enabled", L"") == L"0");
    menu::handle(VK_RIGHT);
    assert(current.caseLinkEnabled && read(L"CaseLink", L"Enabled", L"") == L"1");
    menu::handle(VK_DOWN);
    assert(menu::row == menu::CaseInterval && menu::value(menu::CaseInterval) == "100 ms");
    menu::handle(VK_RIGHT);
    assert(current.caseInterval == 150 && read(L"CaseLink", L"Interval", L"") == L"150");
    menu::handle(VK_LEFT);
    assert(current.caseInterval == 100);
    for (int i = 0; i < 30; ++i) menu::handle(VK_RIGHT);
    assert(current.caseInterval == settings::MAX_CASE_INTERVAL && menu::value(menu::CaseInterval) == "1000 ms");
    for (int i = 0; i < 30; ++i) menu::handle(VK_LEFT);
    assert(current.caseInterval == settings::MIN_CASE_INTERVAL);
    menu::handle(VK_RIGHT);
    assert(current.caseInterval == 100);
    menu::handle(VK_BACK);
    assert(menu::row==menu::CaseLink);
    assert(!menu::visible(menu::CaseLinkEnabled));
    menu::row=menu::Jewelry;
    menu::handle(VK_RETURN);
    assert(menu::visible(menu::JewelryMode) && current.jewelryMode==0);
    menu::handle(VK_RIGHT);
    assert(current.jewelryMode==1 && read(L"Jewelry",L"Mode",L"")==L"1");
    menu::handle(VK_RIGHT);
    assert(current.jewelryMode==2 && read(L"Jewelry",L"Mode",L"")==L"2");
    menu::handle(VK_LEFT);
    assert(current.jewelryMode==1 && read(L"Jewelry",L"Mode",L"")==L"1");
    menu::handle(VK_LEFT);
    assert(current.jewelryMode==0);
    menu::handle(VK_LEFT);
    assert(current.jewelryMode==2);
    menu::handle(VK_GAMEPAD_B);
    assert(menu::row==menu::Jewelry);
    // 随机事件分组：两个开关、数量、范围与快捷键录入。
    menu::row = menu::RandomEvent;
    menu::handle(VK_RETURN);
    assert(menu::visible(menu::EventNotify) && menu::visible(menu::EventKey));
    assert(menu::row == menu::EventNotify);
    menu::handle(VK_RETURN);
    assert(!current.eventNotify && read(L"RandomEvent", L"Notify", L"") == L"0");
    menu::handle(VK_RIGHT);
    assert(current.eventNotify && read(L"RandomEvent", L"Notify", L"") == L"1");
    menu::handle(VK_DOWN);
    assert(menu::row == menu::EventManual && menu::value(menu::EventManual) == "已开启");
    menu::handle(VK_LEFT);
    assert(!current.eventManual && read(L"RandomEvent", L"Manual", L"") == L"0");
    menu::handle(VK_RIGHT);
    assert(current.eventManual && read(L"RandomEvent", L"Manual", L"") == L"1");
    menu::handle(VK_DOWN);
    assert(menu::row == menu::EventCount && menu::value(menu::EventCount) == "3");
    menu::handle(VK_RIGHT); assert(current.eventCount == 4);
    menu::handle(VK_RIGHT); assert(current.eventCount == 5);
    menu::handle(VK_RIGHT); assert(current.eventCount == 5 && read(L"RandomEvent", L"Count", L"") == L"5");
    menu::handle(VK_LEFT); menu::handle(VK_LEFT); menu::handle(VK_LEFT);
    assert(current.eventCount == 3);
    menu::handle(VK_DOWN);
    assert(menu::row == menu::EventRadius && menu::value(menu::EventRadius) == "1.0 km");
    menu::handle(VK_RIGHT); assert(current.eventRadius == 1500 && menu::value(menu::EventRadius) == "1.5 km");
    menu::handle(VK_RIGHT); assert(current.eventRadius == 2000 && menu::value(menu::EventRadius) == "2.0 km");
    menu::handle(VK_RIGHT); assert(current.eventRadius == 2000 && read(L"RandomEvent", L"Radius", L"") == L"2000");
    menu::handle(VK_LEFT); menu::handle(VK_LEFT); menu::handle(VK_LEFT);
    assert(current.eventRadius == 1000);
    menu::handle(VK_DOWN);
    assert(menu::row == menu::EventKey && menu::value(menu::EventKey) == "Alt+6");
    menu::handle(VK_RETURN);
    assert(menu::mode == menu::Mode::Capture);
    menu::handle(ALT | '4');
    assert(current.eventKey == (ALT | '6') && menu::mode == menu::Mode::Capture);
    menu::handle(current.menu);
    assert(current.eventKey == (ALT | '6') && menu::mode == menu::Mode::Capture);
    // 检索快捷键支持不带修饰键的单键，并保留 F 键与组合键。
    menu::handle('G');
    assert(current.eventKey == 'G' && read(L"RandomEvent", L"Key", L"") == L"G");
    assert(std::string_view(menu::value(menu::EventKey)) == "G");
    menu::row = menu::EventKey;
    menu::handle(VK_RETURN);
    assert(menu::mode == menu::Mode::Capture);
    menu::handle(VK_F7);
    assert(current.eventKey == VK_F7 && read(L"RandomEvent", L"Key", L"") == L"F7");
    assert(std::string_view(menu::value(menu::EventKey)) == "F7");
    menu::row = menu::EventKey;
    menu::handle(VK_RETURN);
    menu::handle(ALT | '7');
    assert(current.eventKey == (ALT | '7') && read(L"RandomEvent", L"Key", L"") == L"ALT+7");
    assert(std::string_view(menu::value(menu::EventKey)) == "Alt+7");
    // 菜单快捷键也不能与检索快捷键重复。
    menu::row = menu::MenuKey;
    menu::handle(VK_RETURN);
    menu::handle(ALT | '7');
    assert(current.menu == (CTRL | '8') && menu::mode == menu::Mode::Capture);
    menu::handle(VK_ESCAPE);
    assert(menu::mode == menu::Mode::Browse);
    // 恢复默认检索快捷键，避免影响后续菜单快捷键测试。
    menu::row = menu::EventKey;
    menu::handle(VK_RETURN);
    menu::handle(ALT | '6');
    assert(current.eventKey == (ALT | '6') && read(L"RandomEvent", L"Key", L"") == L"ALT+6");
    menu::handle(VK_BACK);
    assert(menu::atRoot() && menu::row==menu::RandomEvent);
    menu::handle(VK_RETURN);
    assert(menu::row==menu::EventKey && menu::currentPage().size==5);
    menu::handle(VK_GAMEPAD_A);
    assert(menu::mode==menu::Mode::Browse);
    menu::handle(VK_RETURN);
    menu::handle(VK_BACK);
    assert(menu::mode==menu::Mode::Browse && menu::row==menu::EventKey);
    menu::handle(VK_DOWN);
    assert(menu::row==menu::EventNotify);
    menu::handle(VK_ESCAPE);
    menu::row=menu::Salon;
    menu::handle(VK_RETURN);
    assert(menu::row==menu::SalonMode && !menu::visible(menu::EventNotify));
    menu::handle(VK_BACK);
    menu::row=menu::CaseLink;
    menu::handle(VK_GAMEPAD_A);
    assert(menu::row==menu::CaseInterval);
    menu::handle(VK_GAMEPAD_B);
    menu::row = menu::Ride;
    menu::handle(VK_GAMEPAD_A);
    menu::handle(VK_GAMEPAD_DPAD_DOWN);
    assert(menu::row == menu::RideEnabled);
    menu::handle(VK_GAMEPAD_DPAD_LEFT);
    assert(!current.rideEnabled && read(L"RydeMe", L"Enabled", L"") == L"0");
    menu::handle(VK_RETURN);
    assert(current.rideEnabled && read(L"RydeMe", L"Enabled", L"") == L"1");
    menu::handle(VK_RIGHT);
    assert(!current.rideEnabled);
    menu::row = menu::General;
    menu::handle(VK_RETURN);
    assert(menu::row == menu::MenuKey);
    menu::handle(VK_GAMEPAD_DPAD_DOWN);
    assert(menu::row == menu::Language);
    menu::handle(VK_GAMEPAD_DPAD_RIGHT);
    assert(current.english && readEnglish());
    assert(menu::value(menu::Ride) == "Off");
    assert(std::string_view(menu::NAMES[menu::RideEnabled].get()) == "Enable map rides");
    assert(std::string_view(ui::quickFinish()) == "Quick Finish");
    assert(std::string_view(menu::NAMES[menu::General].get()) == "General");
    assert(std::string_view(menu::message) == "Saved");
    menu::handle(VK_LEFT);
    assert(!current.english && !readEnglish());
    assert(std::string_view(ui::quickFinish()) == "快速完成");
    menu::handle(VK_RETURN);
    assert(current.english && readEnglish());
    menu::handle(VK_UP);
    menu::handle(VK_RETURN);
    // 菜单快捷键仍必须带修饰键，单键应被拒绝。
    menu::handle('G');
    assert(menu::mode == menu::Mode::Capture);
    menu::handle(ALT | '7');
    assert(current.menu == (ALT | '7'));
    assert(read(L"General", L"Menu", L"") == L"ALT+7");
    assert(read(L"Meditation", L"Enabled", L"") == L"0");
    menu::handle(current.menu);
    assert(!menu::open && !menu::handle(CTRL | '8'));
    menu::handle(ALT | '7');
    assert(menu::atRoot() && menu::row==menu::General);
    testLights();
    menu::row = menu::Reset;
    menu::handle(VK_RETURN);
    menu::handle(VK_ESCAPE);
    assert(!current.enabled && menu::open && menu::row==menu::Reset && menu::mode==menu::Mode::Browse);
    menu::handle(VK_RETURN);
    menu::handle(VK_RETURN);
    assert(current.enabled && current.menu == (CTRL | '8'));
    assert(current.rideEnabled && current.salonEnabled && !current.visitedOnly);
    assert(current.caseLinkEnabled && current.caseInterval == 100);
    assert(current.jewelryMode==0);
    assert(current.eventNotify && current.eventManual && current.eventCount == 3);
    assert(current.eventRadius == 1000 && current.eventKey == (ALT | '6'));
    assert(current.key[0] == 'E' && current.right == 180 && current.bottom == 43);
    assert(read(L"General", L"Menu", L"") == L"CTRL+8");
    assert(!current.lightLevel && current.english && readEnglish());
    HoldInput h{};
    assert(!h.update(100, Device::Keyboard, true));
    h.update(200, Device::Keyboard, false);
    for (Cell t = 300; t < 1300; t += 100) assert(!h.update(t, Device::Xbox, true));
    assert(h.update(1300, Device::Xbox, true));
    assert(!h.update(1400, Device::Xbox, true));
    puts("Settings, menu, headlights and hold tests passed");
}
