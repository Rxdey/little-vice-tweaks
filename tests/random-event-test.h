#pragma once
#include <fstream>
#include <filesystem>

void checkRandomEvents() {
    using namespace randomProbe;
    wchar_t temp[MAX_PATH]{}, root[MAX_PATH]{};
    assert(GetTempPathW(MAX_PATH,temp) && GetTempFileNameW(temp,L"rev",0,root));
    assert(DeleteFileW(root) && CreateDirectoryW(root,nullptr));
    settings::dataDirectory = root;
    assert(!settings::randomEventAlert);
    start(nullptr);
    assert(!active && !available && path.empty() && !std::filesystem::exists(settings::dataDirectory + L"\\random-event-probe.log"));
    for (const char key : {'4','5','6'}) assert(!handleKey(settings::ALT | key));
    assert(!toggle && !mark && !preview);
    settings::randomEventAlert = true;
    assert(handleKey(settings::ALT | '4') && toggle.exchange(false));
    assert(handleKey(settings::ALT | '5') && mark.exchange(false));
    assert(handleKey(settings::ALT | '6') && preview.exchange(false));
    assert(!handleKey(settings::CTRL | '6'));
    puts("Experimental event startup and hotkey gate tests passed");
    const auto startNotices = notificationCount;
    start(nullptr);
    assert(active && available && canQuery);
    // 启动成功不再弹出通知，避免与就绪提示叠加。
    assert(notificationCount == startNotices);
    const Pair guid{0x1234567812345678, 0xABCDABCDABCDABCD};
    const Pair pos = std::bit_cast<Pair>(std::array<float,4>{4,6,3,0});
    static U guidType = 6;
    static bool hasPosition = true;
    static U projections{};
    static U itemReads{}, threadReads{}, entityReads{};
    rosterMock = []() -> Cell* {
        switch (mockId) {
        case FLAGS:
            assert(argcNative==2);
            ++itemReads;
            mockResult[0] = 0x180;
            break;
        case ITEM_HASH: mockResult[0] = 0x1234; break;
        case DATABASE_KEY: mockResult[0] = 0x5678; break;
        case THREAD_ACTIVE:
            ++threadReads;
            assert(argcNative==2 && !mockArgs[1]);
            mockResult[0] = mockArgs[0]==42;
            break;
        case THREAD_GUID:
            assert(mockArgs[0]==42);
            mockResult[0] = 11; mockResult[1] = 22;
            break;
        case THREAD_NAME:
            assert(mockArgs[0]==42);
            mockResult[0] = 0x12345678;
            break;
        case ENTITY_EXISTS:
            ++entityReads;
            mockResult[0] = mockArgs[0]==33;
            break;
        case hud::PROJECT:
            assert(argcNative == 4);
            ++projections;
            *reinterpret_cast<float*>(mockArgs[2]) = .5f;
            *reinterpret_cast<float*>(mockArgs[3]) = .6f;
            mockResult[0] = 1;
            break;
        case VALID: mockResult[0] = mockArgs[0] != 101; break;
        case GUID_OF:
            if (mockArgs[0] >= 100) {
                mockResult[0] = 123;
                mockResult[1] = mockArgs[0] == 109 ? 103 : mockArgs[0];
            } else {
                mockResult[0] = 0x1234567812345678;
                mockResult[1] = 0xABCDABCDABCDABCD;
            }
            break;
        case NAME: mockResult[0] = 0xABC; break;
        case TYPE: mockResult[0] = guidType; break;
        case MANAGED: mockResult[0] = 7; break;
        case headlights::PLAYER: mockResult[0] = 123; break;
        case COORDS: {
            const auto p = std::bit_cast<Pair>(std::array<float,4>{1,2,3,0});
            mockResult[0] = p[0]; mockResult[1] = p[1]; break;
        }
        case headlights::OFFSET: {
            const auto offset = std::bit_cast<Vector>(Pair{mockArgs[2],mockArgs[3]});
            const auto p = std::bit_cast<Pair>(Vector{1,2+offset[1],3,0});
            mockResult[0] = p[0]; mockResult[1] = p[1]; break;
        }
        case TRANSFORM: {
            if (hasPosition) {
                const auto p = std::bit_cast<Pair>(Vector{4,6,3,0});
                mockResult[0] = p[0]; mockResult[1] = p[1];
            }
            break;
        }
        default: assert(false);
        }
        return mockResult;
    };
    const auto send = [](Kind kind, std::initializer_list<Cell> args, Cell result=0) {
        observe(SPECS[kind].hash, args.begin(), int(args.size()), &result);
    };
    const auto readLog = [] {
        std::ifstream stream(std::filesystem::path(path), std::ios::binary);
        assert(stream);
        return std::string(std::istreambuf_iterator<char>(stream), {});
    };
    const auto now = GetTickCount64();
    eventOutput = 75;
    send(Mission,{1});
    send(Select,{6,0,0});
    send(Begin,{guid[0],guid[1],Cell(&eventOutput),0,0,0});
    eventOutput = 99; // 回调返回后原输出槽已被复用。
    send(Init,{75});
    send(State,{75,2});
    send(State,{75,2});
    send(Position,{guid[0],guid[1],pos[0],pos[1]});
    send(Position,{guid[0],guid[1],pos[0],pos[1]});
    send(Begin,{1,2,Cell(&eventOutput),0,0,0},3);
    send(Select,{});
    send(BindThread,{42,11,22,7});
    send(BindThread,{43,11,22,8});
    send(BindThread,{44,11,22,9});
    send(SonarPoint,{123,pos[0],pos[1],0xbf800000});
    send(SonarPoint,{123,pos[0],pos[1],0xbf800000});
    send(SonarEntity,{456,33,44,0xbf800000});
    send(SonarEntity,{456,34,44,0xbf800000});
    send(SonarEntity,{456,35,44,0xbf800000});
    mark = true;
    step(now+100);
    assert(!findId(99) && findId(75) && findId(75)->guid == guid);
    assert(totals.limited == 2 && totals.malformed == 1);
    const auto log = readLog();
    assert(itemReads==1 && threadReads==2 && entityReads==2);
    assert(log.find("contentFlags=00000180 itemHash=00001234 databaseKey=00005678")!=std::string::npos);
    assert(log.find("THREAD_BIND thread=44 guid=000000000000000B:0000000000000016")!=std::string::npos);
    assert(log.find("match=1 nameRaw=0000000012345678")!=std::string::npos);
    assert(log.find("THREAD_CHECK thread=43 active=0")!=std::string::npos);
    assert(log.find("SONAR_POINT typeHash=0000007B entity=0000000000000000:0000000000000000 arg3=BF800000 xyz=4.00,6.00,3.00")!=std::string::npos);
    assert(log.find("SONAR_ENTITY typeHash=000001C8 entity=0000000000000021:000000000000002C")!=std::string::npos);
    assert(log.find("USER_MARK #1 mission=1") != std::string::npos);
    assert(log.find("distance=5.0") != std::string::npos);
    assert(log.find("guidType=6 managed=7 nameHash=00000ABC") != std::string::npos);
    assert(log.find("STATE id=75") != std::string::npos && log.find("STATE id=75")==log.rfind("STATE id=75"));
    const auto before = notificationCount;
    send(Outcome,{75,12});
    send(Outcome,{75,1});
    step(now+150);
    assert(notificationCount == before); // 类型 6 不提醒
    send(Outcome,{75,13});
    send(Destroy,{75});
    step(now+200);
    assert(!findId(75));
    eventOutput = 75;
    send(Begin,{1,2,Cell(&eventOutput),0,0,0});
    step(now+300);
    assert(findId(75) && !findId(75)->posAt && !findId(75)->initialized);
    assert(itemReads==1);
    puts("Event V3 metadata, thread binding, sonar and query budget tests passed");
    toggle = true;
    step(now+400);
    send(Mission,{0});
    assert(!active && !used && readLog().find("GUID_MISMATCH id=75") != std::string::npos);
    toggle = true;
    step(now+500);
    assert(active && !findId(75) && mission == -1);
    guidType = 2;
    const bool originalLanguage = settings::current.english;
    settings::current.english = false;
    const auto baseline = notificationCount;
    const auto pair = [&send](U id) { send(Outcome,{id,12}); send(Outcome,{id,1}); };
    send(Outcome,{75,12});
    send(Outcome,{76,13});
    send(Outcome,{75,14});
    send(Outcome,{75,13});
    send(Outcome,{75,1});
    step(now+600);
    assert(notificationCount == baseline);
    hasPosition = false;
    pair(75);
    step(now+700);
    assert(notificationCount == baseline);
    hasPosition = true;
    send(Outcome,{75,12});
    step(now+800);
    send(Outcome,{75,1});
    step(now+900);
    assert(notificationCount == baseline + 1 && lastNotification.find("5 米 · 右前方") != std::string::npos);
    for (U i=1; i<24; ++i) {
        pair(75);
        step(now+900+100*i);
    }
    assert(notificationCount == baseline + 1);
    assert(readLog().find("ALERT id=75") != std::string::npos);
    toggle = true;
    step(now+3300);
    toggle = true;
    step(now+3400);
    const auto resumed = notificationCount;
    pair(75);
    step(now+3500);
    assert(notificationCount == resumed);
    settings::current.english = true;
    send(Destroy,{75});
    send(Outcome,{75,12});
    send(Outcome,{75,13});
    send(Outcome,{75,14});
    step(now+3600);
    assert(notificationCount == resumed + 1);
    assert(pending.find("sequence=12->13") != std::string::npos || readLog().find("sequence=12->13") != std::string::npos);
    const auto rects = hudRects;
    hud::draw(now+3601,.5625f);
    assert(hudRects == rects+2 && bannerUntil == now+9600);
    hud::draw(bannerUntil,.5625f);
    assert(hudRects == rects+2);
    assert(lastNotification.find("5 m · ahead right") != std::string::npos);
    settings::current.english = originalLanguage;
    pair(76);
    send(Destroy,{76});
    step(now+3700);
    assert(notificationCount == resumed + 1);
    constexpr Vector targets[]{{0,2},{2,2},{2,0},{2,-2},{0,-2},{-2,-2},{-2,0},{-2,2}};
    for (int i=0; i<8; ++i) assert(direction({}, {0,8}, targets[i]) == i);
    assert(direction({}, {8,0}, {0,2}) == 6);
    assert(direction({}, {}, {0,2}) == -1);
    puts("Event V2 sequence, direction, distance and deduplication tests passed");
    // 模拟手动查询。排除无效、复用、超距、已提醒、重复及非类型 2 的实例。
    const auto candidate = [now](U id, float meters) -> Instance& {
        auto& row = insert(id, now);
        row.guid = {123,id};
        row.guidType = 2;
        row.pos = std::bit_cast<Pair>(Vector{1,2+meters,3,0});
        row.posAt = now;
        row.queried = true;
        return row;
    };
    candidate(101,1);
    candidate(102,2).guid = {123,100};
    candidate(103,30);
    candidate(104,10);
    candidate(105,20);
    candidate(106,3).guidType = 8;
    candidate(107,4).signal.notified = true;
    candidate(108,1001);
    candidate(109,35).guid = {123,103};
    candidate(110,40);
    Candidates result{};
    const auto origin = std::bit_cast<Pair>(Vector{1,2,3,0});
    assert(nearest(origin,result)==3);
    assert(result[0].row->id==104 && result[1].row->id==105 && result[2].row->id==103);
    const auto previousCount = notificationCount;
    preview = true;
    step(now+3800);
    assert(notificationCount == previousCount+1 && !findId(104)->signal.notified && !alreadyShown(104,{123,104}));
    assert(hud::expires && hud::pins[0].id == 104);
    const Pair fixedPoint = findId(104)->pos;
    findId(104)->pos = pos;
    hud::draw(now+4000,.5625f);
    assert(projections == 3 && hudLines == 6 && hudPolys == 15 && hudColor == hud::GOLD);
    assert(hud::pins[0].pos == fixedPoint && hud::pins[0].distance == 10);
    findId(104)->pos = fixedPoint;
    findId(103)->signal.notified = true;
    hud::draw(now+4020,.5625f);
    assert(hudColor == hud::GREEN);
    findId(103)->signal.notified = false;
    preview = true;
    step(now+4050);
    assert(!hud::expires);
    hud::draw(now+4060,.5625f);
    assert(projections == 6);
    preview = true;
    step(now+4100);
    const Cell deadline = hud::expires;
    assert(deadline == now+4100+hud::LIFETIME);
    assert(!hud::visible(now+4110,true));
    hud::draw(now+4120,.5625f);
    assert(projections == 6);
    hud::prune(deadline);
    assert(hud::expires && hud::visible(deadline,false));
    assert(hud::expires == deadline+hud::LIFETIME-10);
    hud::draw(deadline,.5625f);
    assert(projections == 9 && hud::pins[0].pos == fixedPoint);
    hud::prune(hud::expires);
    assert(!hud::expires);
    puts("V4 outcome 12->13, banner and map hide/resume tests passed");
    preview = true;
    step(now+4200);
    assert(pending.find("CANDIDATE id=104")!=std::string::npos || readLog().find("CANDIDATE id=104")!=std::string::npos);
    *findId(104) = {};
    *findId(105) = {};
    *findId(110) = {};
    hud::prune(now+4250);
    assert(!hud::pins[0].source && !hud::pins[1].source && hud::pins[2].id == 103);
    assert(nearest(origin,result)==1 && result[0].row->id==103);
    assert(nearest({},result)==0);
    send(Destroy,{103});
    step(now+4300);
    assert(!hud::expires);
    // 去重测试中还留有同 GUID 的另一实例，清空后验证空列表不会待命。
    assert(nearest(origin,result)==1 && result[0].row->id==109);
    send(Destroy,{109});
    preview = true;
    step(now+4400);
    assert(!hud::expires);
    candidate(104,10);
    step(now+4500);
    assert(!hud::expires);
    preview = true;
    step(now+4600);
    assert(hud::expires);
    toggle = true;
    step(now+4700);
    assert(!hud::expires && !active);
    toggle = true;
    step(now+4800);
    puts("Fixed HUD pins, rendering, manual clear, expiry, destroy and pause tests passed");
    puts("Event preview filtering, ordering and alert isolation tests passed");
    std::filesystem::resize_file(path, MAX_BYTES);
    for (size_t i=0;i<=queue.size();++i) send(Select,{7,0,0});
    unload();
    assert(totals.dropped==1 && readLog().find("END") != std::string::npos);
    assert(DeleteFileW((path+L".previous").c_str()) && DeleteFileW(path.c_str()) && RemoveDirectoryW(root));
    settings::dataDirectory.clear();
    settings::randomEventAlert = false;
    rosterMock = nullptr;
    puts("Random event capture, bookmark, pause and rotation tests passed");
}
