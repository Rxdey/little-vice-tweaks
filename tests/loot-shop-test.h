#pragma once
namespace shopTest {
namespace sh=lp::shop;
struct Cabinet {
    alignas(16) BYTE storage[0x200]{};
    U items[20]{};
    Cell refs[20]{};
    BYTE records[20][32]{};
    template<class T> void set(U offset,T val) { std::memcpy(storage+offset,&val,sizeof val); }
    void init(Cell owner,U index,U n,U state) {
        set(0,caseLink::base+caseLink::group::TABLE);
        set(0x10,owner);
        set(0x38,index+8);
        set(0x58,index);
        set(0xc0,state);
        set(0x11c,n);
        set(0x120,Cell(refs));
        set(0x14c,1u);
        set(0x154,n);
        set(0x158,Cell(items));
        for (U i=0;i<n;++i) {
            items[i]=index*100+i+1;
            refs[i]=Cell(records[i]);
            std::memcpy(records[i]+16,items+i,sizeof(U));
            records[i][24]=2;
        }
    }
};
}
static void testShop() {
    namespace sh=lp::shop;
    assert(bag::chooseRoom(0,0,0)==52 && bag::chooseRoom(1,13,0)==13);
    assert(bag::chooseRoom(1,0,0)==52 && bag::chooseRoom(2,0,17)==17);
    assert(!bag::chooseRoom(2,0,0) && !bag::chooseRoom(1,bag::UNKNOWN,0));
    shopTest::Cabinet cabinets[7]{};
    BYTE owner[0x200]{};
    Cell addresses[7]{},actor=123;
    const U sizes[]={20,20,19,14,20,20,20};
    for (U i=0;i<7;++i) {
        addresses[i]=Cell(&cabinets[i]);
        cabinets[i].init(i==6 ? 123 : Cell(owner),i,sizes[i],i==4 ? 0 : i==5 ? 2 : 1);
    }
    caseLink::group::List list{Cell(addresses),7,7};
    std::memcpy(owner+0xe0,&list,sizeof list);
    caseLink::group::playerSlot=Cell(&actor);
    sh::primary=[](Cell self)->Cell { return self; };
    lp::originalGroup=[](Cell ptr,Cell target)->Cell {
        auto& c=*reinterpret_cast<shopTest::Cabinet*>(ptr);
        auto& extra=*reinterpret_cast<sh::Targets*>(target);
        U first=0;
        while (first<20 && (c.records[first][24]&1)) ++first;
        for (U i=first+1;i<20 && c.items[i];++i)
            if (!(c.records[i][24]&1)) extra.ids[extra.count++]=c.items[i];
        return 0;
    };
    auto make=[&](U limit,lp::Sample& sample,sh::Targets& out) {
        sh::context={addresses[0],42,false};
        sh::publish(1000,limit);
        sample={};
        sample.time=1100;
        sample.actor=actor;
        sample.task=42;
        sample.caller=0x36ec833;
        sample.extra=19;
        std::copy_n(cabinets[0].items+1,19,sample.targets);
        out={};
        return sh::expand(sample,out);
    };
    lp::Sample sample{};
    sh::Targets out{};
    lp::mode=0;
    assert(!make(52,sample,out) && lp::plan(addresses[0],3,lp::GROUP_CALLER)==3);
    lp::mode=1;
    assert(make(52,sample,out) && out.count==19);
    assert(lp::plan(addresses[0],3,lp::GROUP_CALLER)==1);
    assert(make(8,sample,out) && out.count==7 && sh::context.partial);
    lp::mode=2;
    for (U limit=1;limit<=52;++limit) {
        assert(make(limit,sample,out) && out.count==limit-1);
        assert(sh::context.partial==(limit<20));
        for (U i=0;i<out.count;++i) {
            assert(out.ids[i]>1 && out.ids[i]<400);
            assert(!sh::contains(out.ids,i,out.ids[i]));
        }
    }
    auto taken=[&](U index) {
        return std::count_if(out.ids,out.ids+out.count,[&](U id) {return id/100==index;});
    };
    assert(taken(1)==20 && taken(2)==12);
    // 总数 52 可由 20+19+13 精确组成，优先于 20+20+12。
    cabinets[3].init(Cell(owner),3,13,1);
    assert(make(52,sample,out) && out.count==51);
    assert(taken(1)==0 && taken(2)==19 && taken(3)==13);
    cabinets[3].init(Cell(owner),3,14,1);
    assert(make(53,sample,out) && out.count==52);
    assert(taken(1)==0 && taken(2)==19 && taken(3)==14);
    assert(make(40,sample,out) && taken(1)==20);
    for (U i=7;i<20;++i) cabinets[1].records[i][24]=3;
    sh::Group left{};
    assert(sh::readGroup(addresses[1],left) && left.count==7 && left.ids[0]==101);
    assert(make(52,sample,out) && out.count==51);
    cabinets[1].records[0][24]=3;
    assert(sh::readGroup(addresses[1],left) && left.count==6 && left.ids[0]==102);
    assert(make(0,sample,out) && !out.count && sh::context.partial);
    sh::refreshAfter=1050;
    assert(make(52,sample,out) && !out.count && sh::context.partial);
    sh::publish(1051,52);
    assert(sh::available(1100)==52 && !sh::available(3000));
    sh::refreshAfter=0;
    // 非展柜任务、相邻门店和 NPC 分发均不能激活库存拆分。
    alignas(8) BYTE task[0x2310]{};
    std::memcpy(task+0x28,&actor,sizeof actor);
    const U extra=51;
    std::memcpy(task+0x230c,&extra,sizeof extra);
    lp::originalDispatch=[](Cell,Cell)->Cell { return 9; };
    lp::taskExpiry=GetTickCount64()+2000;
    lp::taskActor=actor;
    lp::taskParent=Cell(owner);
    lp::expectedTask=Cell(task);
    lp::splitCandidate=0;
    assert(lp::dispatch(addresses[0],123)==9 && !lp::splitCandidate);
    assert(lp::dispatch(addresses[6],Cell(task))==9 && !lp::splitCandidate);
    ++actor;
    assert(lp::dispatch(addresses[0],Cell(task))==9 && !lp::splitCandidate);
    --actor;
    assert(lp::dispatch(addresses[0],Cell(task))==9 && (lp::splitCandidate&255)==52);
    lp::splitCandidate=0;
    assert(lp::dispatch(addresses[0],Cell(task))==9 && !lp::splitCandidate);
    caseLink::group::playerSlot=0;
    sh::context={};
}
