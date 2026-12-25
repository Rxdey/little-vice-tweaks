#pragma once
#include "mirror-stores.h"

namespace mirror {
// 只供 85F4AE 构造临时家庭查询模型。所有指针随已发布的 Trial 存活，
// 不改动任何原始分类、商品、活动页面或托管引用。
struct HomeQueryTree {
    static constexpr U STANDARD=0x5DF17709;
    static constexpr U ROWS=SHOP_COUNT+3;
    Node root{},entries[SHOP_COUNT]{},hair{},preview{};
    Cell links[ROWS]{},children[SHOP_COUNT][32]{},standard{};
    U repeats{};
    bool ready{};

    bool findStandard(Cell link) {
        if (!link || !meditation::copyField(link,hair) || hair.hash!=HAIR ||
            hair.kind!=ROW_KIND || !hair.children.data || hair.children.count>32) return false;
        for (U i=0;i<hair.children.count;++i) {
            Node group{};
            if (!meditation::copyField(hair.children.data+i*sizeof(Cell),standard) ||
                !standard || !meditation::copyField(standard,group)) return false;
            if (group.hash!=STANDARD) continue;
            if (!group.items.count || !group.items.data || group.children.count) return false;
            // 仅重复入口使用常规组首项。首次出现的分组仍保留全部原始商品。
            preview=group;
            preview.items.count=preview.items.capacity=1;
            standard=Cell(&preview);
            hair.children={Cell(&standard),1,1};
            return true;
        }
        return false;
    }

    // 首次遇到的分类原样保留，包括仅在后续店铺出现的创意造型。
    // 其他店铺复用原始常规发型组，避免空入口被原生过滤器删除。
    bool build(const Node& home,const Cell* groups,const Node* shops) {
        ready=false;
        repeats=0;
        const U offset=home.hash==ROOT ? 2 : 3;
        if ((home.hash!=ROOT && home.hash!=BARBER_ROOT) || home.children.count<=offset || home.children.count>SHOP_COUNT+offset || !groups || !shops) return false;
        root=home;
        std::copy_n(groups,offset,links);
        Cell seen[32]{},hairLink{};
        U used{};
        const U visible=home.children.count-offset;
        for (U position=0;position<visible;++position) {
            U s=0;
            while (s<SHOP_COUNT && groups[offset+position]!=Cell(shops+s)) ++s;
            if (s==SHOP_COUNT) return false;
            auto& entry=entries[s];
            entry=shops[s];
            const auto list=entry.children;
            if (entry.hash!=entryKey(s) || !list.data || !list.count || list.count>32) return false;
            WORD kept{};
            bool hasHair=false;
            for (U i=0;i<list.count;++i) {
                Cell link{};
                if (!meditation::copyField(list.data+i*sizeof(Cell),link) || !link) return false;
                const bool repeat=std::find(seen,seen+used,link)!=seen+used;
                if (!repeat) {
                    Node row{};
                    if (used>=std::size(seen) || !meditation::copyField(link,row)) return false;
                    if (row.hash==HAIR) {
                        if (hairLink || !findStandard(link)) return false;
                        hairLink=link;
                    }
                    seen[used++]=link;
                    children[s][kept++]=link;
                } else if (link==hairLink) {
                    children[s][kept++]=Cell(&hair);
                    ++repeats;
                }
                hasHair|=link==hairLink;
            }
            if (!hasHair || !kept) return false;
            entry.children={Cell(children[s]),kept,kept};
            links[position+offset]=Cell(&entry);
        }
        root.children.data=Cell(links);
        ready=repeats==visible-1;
        return ready;
    }
};
}
