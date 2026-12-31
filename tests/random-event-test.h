#pragma once

void checkRandomEvents() {
    using namespace randomProbe;
    settings::dataDirectory = L".";
    settings::current = settings::Options{};
    assert(settings::eventEnabled() && settings::current.eventKey == (settings::ALT | '6'));
    // 两个开关都关闭时让出全部组合键，监听仍注册以便运行中开启。
    settings::current.eventNotify = settings::current.eventManual = false;
    const auto startNotices = notificationCount;
    start(nullptr);
    assert(available && canQuery && !active && !featureOn && notificationCount == startNotices);
    for (const char key : {'4','5','6'}) assert(!handleKey(settings::ALT | key));
    assert(!toggle && !preview);
    settings::current.eventNotify = settings::current.eventManual = true;
    assert(handleKey(settings::ALT | '4') && toggle.exchange(false));
    assert(!handleKey(settings::ALT | '5'));
    assert(handleKey(settings::ALT | '6') && preview.exchange(false));
    assert(!handleKey(settings::CTRL | '6'));
    puts("Experimental event startup and hotkey gate tests passed");
    // 开关开启后下一帧恢复采集，之后的监听事件才会进入队列。
    step(GetTickCount64()+50);
    assert(active && featureOn && notificationCount == startNotices);
    const Pair guid{0x1234567812345678, 0xABCDABCDABCDABCD};
    const Pair pos = std::bit_cast<Pair>(std::array<float,4>{4,6,3,0});
    static U guidType = 6;
    static bool hasPosition = true;
    static U projections{};
    static U transforms{};
    rosterMock = []() -> Cell* {
        switch (mockId) {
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
        case TYPE: mockResult[0] = guidType; break;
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
            ++transforms;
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
    const auto now = GetTickCount64();
    eventOutput = 75;
    send(Mission,{1});
    send(Begin,{guid[0],guid[1],Cell(&eventOutput),0,0,0});
    eventOutput = 99; // 回调返回后原输出槽已被复用。
    send(Init,{75});
    send(State,{75,2});
    send(State,{75,2});
    send(Position,{guid[0],guid[1],pos[0],pos[1]});
    send(Position,{guid[0],guid[1],pos[0],pos[1]});
    send(Begin,{1,2,Cell(&eventOutput),0,0,0},3);
    send(Mission,{});
    step(now+100);
    // 开关从关到开后自动恢复采集，不弹额外通知。
    assert(active && featureOn && notificationCount == startNotices);
    assert(mission == 1);
    assert(!findId(99) && findId(75) && findId(75)->guid == guid);
    assert(totals.limited == 1 && totals.malformed == 1);
    // 非类型 2 实例只做分类，不查询位置或详情。
    assert(transforms == 0 && findId(75)->guidType == 6);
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
    assert(transforms == 0);
    puts("Event metadata, query budget and type filtering tests passed");
    toggle = true;
    step(now+400);
    send(Mission,{0});
    assert(!active && !used);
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
    assert(nearest(origin,result)==4);
    assert(result[0].row->id==104 && result[1].row->id==105 && result[2].row->id==103);
    // 设置里的显示数量和检索范围生效，容量扩到 5 后可显示第 4、5 个候选。
    assert(nearest(origin,result,1000,3)==3);
    assert(nearest(origin,result,1000,2)==2 && result[1].row->id==105);
    assert(nearest(origin,result,1500,5)==5 && result[3].row->id==110 && result[4].row->id==108);
    const auto previousCount = notificationCount;
    preview = true;
    step(now+3800);
    assert(notificationCount == previousCount+1 && !findId(104)->signal.notified && !alreadyShown(104,{123,104}));
    assert(hud::expires && hud::pins[0].id == 104);
    const Pair fixedPoint = findId(104)->pos;
    findId(104)->pos = pos;
    hud::draw(now+4000,.5625f);
    const auto frame=overlay::snapshot();
    assert(projections == 3 && frame.count==3 && frame.markers[0].onScreen && frame.markers[0].color==hud::GOLD);
    auto sample=frame;
    sample.game=reinterpret_cast<HWND>(1);
    assert(overlay::fresh(sample,sample.at,sample.game,false));
    assert(!overlay::fresh(sample,sample.at,sample.game,true));
    assert(!overlay::fresh(sample,sample.at,nullptr,false));
    assert(!overlay::fresh(sample,sample.at+overlay::STALE_MS,sample.game,false));
    assert(hud::pins[0].pos == fixedPoint && hud::pins[0].distance == 10);
    findId(104)->pos = fixedPoint;
    findId(103)->signal.notified = true;
    hud::draw(now+4020,.5625f);
    assert(overlay::snapshot().markers[2].color==hud::GREEN);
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
    assert(!overlay::snapshot().count);
    hud::draw(now+4120,.5625f);
    assert(projections == 6);
    hud::prune(deadline);
    assert(hud::expires && hud::visible(deadline,false));
    assert(hud::expires == deadline+hud::LIFETIME-10);
    hud::draw(deadline,.5625f);
    assert(projections == 9 && hud::pins[0].pos == fixedPoint);
    const Cell beforePause=hud::expires;
    hud::resumeClock(deadline);
    overlay::sawPause=true;
    hud::resumeClock(deadline+200000);
    assert(hud::expires==beforePause+200000);
    hud::prune(hud::expires);
    assert(!overlay::snapshot().count);
    assert(!hud::expires);
    puts("V4 outcome 12->13, banner and map hide/resume tests passed");
    preview = true;
    step(now+4200);
    assert(hud::pins[0].id == 104);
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
    // 菜单开关动态生效：关闭主动检索清除标记并让出快捷键，关闭通知不发提醒。
    settings::current.eventKey = settings::ALT | '7';
    assert(handleKey(settings::ALT | '7') && preview.exchange(false));
    assert(!handleKey(settings::ALT | '6'));
    // 单键检索快捷键也生效。
    settings::current.eventKey = 'G';
    assert(handleKey('G') && preview.exchange(false));
    assert(!handleKey(settings::ALT | 'G'));
    settings::current.eventKey = settings::ALT | '6';
    candidate(104,10);
    settings::current.eventManual = false;
    preview = true;
    step(now+4810);
    assert(hud::expires && !handleKey(settings::ALT | '6'));
    preview = false;
    step(now+4870);
    assert(!hud::expires);
    settings::current.eventManual = true;
    settings::current.eventNotify = false;
    const auto muted = notificationCount;
    pair(75);
    step(now+4930);
    assert(notificationCount == muted);
    settings::current.eventNotify = true;
    forget(75); // 清掉早先的已提醒记录，验证重新开启后再命中。
    pair(75);
    step(now+5000);
    assert(notificationCount == muted + 1);
    settings::current.eventNotify = settings::current.eventManual = false;
    step(now+5060);
    assert(!active && !featureOn);
    settings::current.eventNotify = settings::current.eventManual = true;
    step(now+5120);
    assert(active && featureOn && !findId(75));
    puts("Event menu toggle, hotkey and range tests passed");
    for (size_t i=0;i<=queue.size();++i) send(State,{7,7});
    drain();
    assert(totals.dropped==1);
    unload();
    settings::dataDirectory.clear();
    settings::current = settings::Options{};
    rosterMock = nullptr;
    puts("Random event capture, pause and queue tests passed");
}
