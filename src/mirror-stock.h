#pragma once
#include "mirror-stores.h"

namespace mirror {
// 08d17348:6b202b 传 D79 +8/+C 和路径最后一个非零分类。不能假定门店键也是清单键。
constexpr Cell SOURCE_LIST=0x8BFBFDE2CEE11699, SOURCE_MEMBER=0xD790C2F4B1F419C5;

struct StoreTree {
    Destination target{};
    struct Item { U hash; BYTE rest[20]; };
    static_assert(sizeof(Item)==24);
    Node nodes[128]{};
    Cell links[256]{};
    Item items[1024]{};
    U nodeCount{},linkCount{},itemCount{},removed{};

    bool member(U hash,U group,bool& keep) const {
        nativeInit(SOURCE_MEMBER);
        for (U arg : {hash,target.catalog(),target.stock(),group,0U}) nativePush64(arg);
        const Cell* result=nativeCall();
        if (!result || U(*result)>1) return false;
        keep=U(*result)!=0;
        return true;
    }

    // 子分类和商品都复制到插件自有内存，原始沙龙节点不改动。保留锁定项的原始元数据。
    bool copyNode(const Node& in,Node& out,U depth) {
        if (depth>8 || in.children.count>std::size(links)-linkCount ||
            in.items.count>std::size(items)-itemCount-removed) return false;
        out=in;
        out.children=out.items={};
        const U firstLink=linkCount,firstItem=itemCount;
        linkCount+=in.children.count;
        for (U i=0;i<in.items.count;++i) {
            Item item{};
            if (!in.items.data || !meditation::copyField(in.items.data+i*sizeof(Item),item)) return false;
            bool keep{};
            if (!item.hash || !member(item.hash,in.hash,keep)) {
                trace("stock member failed item=%08X group=%08X",item.hash,in.hash);
                return false;
            }
            if (keep) items[itemCount++]=item;
            else ++removed;
        }
        if (itemCount>firstItem) {
            const WORD n=WORD(itemCount-firstItem);
            out.items={Cell(items+firstItem),n,n};
        }
        WORD kept{};
        for (U i=0;i<in.children.count;++i) {
            Cell ptr{};
            Node child{};
            if (nodeCount>=std::size(nodes) ||
                !meditation::copyField(in.children.data+i*sizeof(Cell),ptr) ||
                !meditation::copyField(ptr,child)) return false;
            auto& node=nodes[nodeCount++];
            if (!copyNode(child,node,depth+1)) return false;
            if (node.items.count || node.children.count) links[firstLink+kept++]=Cell(&node);
        }
        if (kept) out.children={Cell(links+firstLink),kept,kept};

        return true;
    }

    Node root{};
};
}
