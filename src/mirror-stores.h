#pragma once
#include "mirror-catalog.h"

namespace mirror {
constexpr U ROOT=0x08C06145, BARBER_ROOT=0x24D62CE7, HAIR=0x30EB82C6, MAKEUP=0x114C7BD5;
constexpr U BEARD=0x509DE9C8, BODY_HAIR=0x036D361E, CREATIVE=0xCDD02A5D;
constexpr U BODY_HAIR_KIND=0x5AB69BD4;
constexpr U LIST_KIND=0xB9FDE434, ROW_KIND=0x89BA4F9A;
constexpr U LABELS[]{0x47544D31,0x47544D32,0x47544D33,0x47544D34,0x47544D35};
constexpr ui::Label TITLES[]{
    {"先锋时尚","Au Courant"},{"妆容","Makeup"},{"发型","Hair"},
    {"胡须","Facial Hair"},{"体毛","Body Hair"}
};
static_assert(std::size(LABELS)==std::size(TITLES));

// 1.0.2.1，shyncf-source/gta6-runtime-hashes 的 stores.tsv、texts.tsv。
// 地图标签、同名菜单标签、露西娅库存、杰森库存。未核准的第二标签沿用地图名称。
struct SalonStore {
    U label,title,female,male;
    const char* fallback;
};
constexpr SalonStore STORES[]{
    {0x48627A12,0x13FDB2E7,0x0F223451,0x0BCF5E37,"Au Courant"},
    {0x0543CD8F,0xEC2772AB,0x1D5BD0C4,0x1A09FAAC,"Bellissima"},
    {0xFD2D6D37,0xA2A974E0,0x35F98203,0x2CC2202C,"Barnacle Beauties"},
    {0xFBBF83D9,0xC58EFE71,0x7C938F1A,0x1A2AFAFA,"Oomph!"},
    {0x16E4AB92,0x576B1CBD,0x8925ADFE,0xD1CD66DC,"Onyx"},
    {0x54794605,0x3021BA8C,0x715178B2,0x9A097AB9,"Clip & Fade"},
    {0xBD239316,0x404A504B,0xB783FF46,0x9ED57A0D,"Crosstown Cutz"},
    {0xDB91749F,0xFE213336,0x4FE8BB85,0x86A15085,"Gabriel Wexler"},
    {0xB5BEBDA2,0xBE9F7C94,0x173C3EA1,0x80FCBE68,"Fabiola's"},
    {0xA7ECD6D7,0x8EA1BCEA,0xD846C0C7,0xBB623326,"Salon Belle"},
    {0xBE139356,0x394078BF,0x489A272C,0xC3FDCE9D,"Salon Pérez"},
    {0xB9A62751,0,0x6440DE91,0x42D74C56,"Pearl House"},
    {0x423683F1,0x03AB8C12,0xEA3964AC,0xADA497AB,"Sara's"},
    {0x32DF8A88,0xFAF03981,0xFF7C9506,0x2042872D,"Kurt's"},
    {0x8804B508,0,0xB8DD07C8,0xF69F33D7,"Captain Starlings"},
    {0x4661319F,0xA75B2B12,0xA5A76701,0xBCDFBD01,"Hair By Clair"},
    {0xF2D4F14E,0x86919F03,0x14ADC50C,0x014245B5,"A Better You"},
    {0x27476E39,0,0x2A8FEB2C,0xE8479728,"Lori Scott"}
};
constexpr U SHOP_COUNT=U(std::size(STORES));
// VISE 使用 1.0.2.1 texts.tsv 里的独立原生标签，不覆盖全局文本。
// 家庭行与沙龙分组共用键会让原生查询把家庭商品排在门店商品前面。
constexpr U HOME_HAIR=0x5B46A65A, HOME_MAKEUP=0xFB434B6B;
inline bool nativeLabels{};
inline U homeRowKey(U hash,U alias) {
    if (!nativeLabels) return LABELS[alias];
    if (hash==HAIR) return HOME_HAIR;
    if (hash==MAKEUP) return HOME_MAKEUP;
    return hash;
}
inline U entryKey(U index) {
    if (!nativeLabels) return index ? 0x47544E00u+index : LABELS[0];
    return index<SHOP_COUNT ? STORES[index].label : 0;
}
inline U shopIndex(U key) {
    if (!nativeLabels) {
        if (key==LABELS[0]) return 0;
        return key>0x47544E00u && key<0x47544E00u+SHOP_COUNT ? key-0x47544E00u : SHOP_COUNT;
    }
    for (U i=0;i<SHOP_COUNT;++i) if (key==STORES[i].label) return i;
    return SHOP_COUNT;
}
constexpr bool homeCatalog(U id) { return id==LUCIA || id==HOME_ALT; }
struct Destination {
    U home=LUCIA,index=0;
    constexpr U root() const { return home==LUCIA ? ROOT : BARBER_ROOT; }
    constexpr U catalog() const { return home==LUCIA ? SALON : BARBER; }
    constexpr U stock() const { return home==LUCIA ? STORES[index].female : STORES[index].male; }
    constexpr Cell config() const {
        const auto& shop=STORES[index];
        return (Cell(shop.title ? shop.title : shop.label)<<32)|stock();
    }
    constexpr Cell kind() const { return (Cell(STORES[index].label)<<32)|4; }
    constexpr Cell inventory() const { return (Cell(stock())<<32)|catalog(); }
};
}
