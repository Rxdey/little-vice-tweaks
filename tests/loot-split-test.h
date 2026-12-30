#pragma once
static void testSplit() {
    assert(bag::room(98800)==0 && bag::room(102600)==0 && bag::room(0)/1900==52);
    static Cell batchData[49],ops[16],pool[8];
    static U counts[8],callsMade,cancels,delivered;
    static bool fail;
    const auto bytes=tx::SLOTS-tx::POOL_POINTER+4*sizeof(Cell);
    auto* memory=VirtualAlloc(nullptr,bytes,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(memory);
    caseLink::base=Cell(memory)-tx::POOL_POINTER;
    *reinterpret_cast<Cell*>(memory)=Cell(pool);
    pool[1]=(Cell(16)<<32)|0x1f0;
    static auto* table=reinterpret_cast<Cell*>(caseLink::base+tx::SLOTS);
    tx::originalCreate=[](Cell inv,Cell reason,Cell mode)->Cell {
        assert(reason==tx::JEWEL_REASON && mode==0xffffffff && !table[1]);
        table[0]=inv;
        table[1]=Cell(batchData);
        batchData[0]=caseLink::base+tx::BATCH_TABLE;
        batchData[0x168/8]=16;
        batchData[0x170/8]=Cell(ops);
        return 0;
    };
    tx::originalRoute=[](Cell slot,Cell item)->Cell {
        assert(!slot && table[1]);
        auto& header=batchData[0x168/8];
        const U n=U(header>>32);
        if (tx::collecting) {
            U child=U(item)+42;
            tx::Descriptor desc{0,item,tx::JEWEL_REASON,1,0x1234,1,1,Cell(&child)};
            assert(n==tx::split.firstLimit && tx::saveOp(*tx::collecting,Cell(&desc)));
            child=0;
            return n-1;
        }
        tx::jewelryAdded=true;
        assert(n<16);
        ops[n]=item;
        header+=Cell(1)<<32;
        return n;
    };
    tx::originalTxAdd=[](Cell ptr,Cell address,Cell flag)->Cell {
        auto& desc=*reinterpret_cast<tx::Descriptor*>(address);
        assert(ptr==Cell(batchData) && desc.target==0x1234 && flag==4);
        assert(desc.count==1 && *reinterpret_cast<U*>(desc.children)==desc.value+42);
        if (fail) return 0;
        tx::originalRoute(0,desc.value);
        return 1;
    };
    tx::originalCommit=[](Cell slot)->Cell {
        assert(callsMade<8 && !slot && table[1]);
        const U n=U(batchData[0x168/8]>>32);
        counts[callsMade++]=n;
        for (U i=0;i<n;++i) assert(ops[i]==++delivered);
        table[1]=0;
        pool[2]=n;
        return 42;
    };
    tx::originalCancel=[](Cell slot)->Cell {
        assert(!slot);
        ++cancels;
        table[1]=0;
        return 1;
    };
    lp::active=true;
    bag::inventory=1;
    // 没有当前玩家的展柜任务时，即使同一库存类型也不能触发拆分。
    lp::splitCandidate=0;
    assert(tx::createFor(0x3e89ccf,1,tx::JEWEL_REASON,~0u)==0 && !tx::split.first);
    tx::cancel(0);
    lp::splitCandidate=(GetTickCount64()<<8)|20;
    assert(tx::createFor(0x3e89ccf,2,tx::JEWEL_REASON,~0u)==0 && !tx::split.first);
    tx::cancel(0);
    for (U trial=0;trial<8;++trial) {
        const U n=trial==0 ? 20 : trial==1 ? 19 : trial==2 ? 52 : trial==3 ? 14 : 20;
        fail=trial==5 || trial==6;
        callsMade=cancels=delivered=0;
        pool[2]=trial==7 ? 5 : 0;
        lp::splitCandidate=(GetTickCount64()<<8)|n;
        assert(tx::createFor(0x3e89ccf,1,tx::JEWEL_REASON,~0u)==0);
        for (U i=0;i<n;++i) assert(tx::routeFor(0x3e89ae8,0,i+1)==i);
        if (trial==4) {
            assert(tx::cancel(0)==1 && cancels==1 && callsMade==0);
        } else {
            assert(tx::commit(0)==42 && counts[0]==std::min(n,trial==7 ? 11u : 16u));
            const Cell now=GetTickCount64()+10000; // 模拟暂停十秒。
            tx::advance(now);
            assert(callsMade==1); // 池仍被占用。
            for (U i=1;i<=5;++i) {
                pool[2]=0;
                tx::advance(now+i*110);
                if (trial==6) fail=false;
            }
            if (fail) assert(cancels==4 && delivered==16);
            else assert(delivered==n && callsMade==(n+15)/16);
            if (trial==6) assert(cancels==1);
        }
        assert(!tx::split.first && !table[1] && tx::produced==tx::consumed);
    }
    lp::active=false;
    assert(VirtualFree(memory,0,MEM_RELEASE));
}
