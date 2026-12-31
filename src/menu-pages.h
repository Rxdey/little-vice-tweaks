#pragma once
#include <algorithm>
#include <array>

namespace menu {
// 分组行后紧跟本组设置。当前行同时决定所在页面，避免两个状态不同步。
enum Row {
    Meditation, Enabled,
    Lighting, Light,
    Ride, RideEnabled,
    Salon, SalonList, SalonMode,
    Tag, TagEnabled,
    CaseLink, CaseLinkEnabled, CaseInterval,
    Jewelry, JewelryMode,
    RandomEvent, EventNotify, EventManual, EventCount, EventRadius, EventKey,
    General, MenuKey, Language, Reset, Count
};
constexpr std::array GROUPS{Meditation, Lighting, Ride, Salon, Tag, CaseLink, Jewelry, RandomEvent, General};
constexpr int MAX_ROWS = 9;
inline Row row = Meditation;
inline std::array<Row, Count> remembered{};

constexpr Row group(Row item) {
    Row parent = GROUPS.front();
    for (Row header : GROUPS) {
        if (header > item) break;
        parent = header;
    }
    return parent;
}

inline bool atRoot() { return group(row) == row; }
inline bool visible(Row item) {
    return atRoot() ? group(item) == item : item != group(row) && group(item) == group(row);
}

struct Page {
    std::array<Row, Count> items{};
    int size{}, selected{};
    int first(int limit = MAX_ROWS) const {
        return std::clamp(selected - limit / 2, 0, std::max(0, size - limit));
    }
};

inline Page currentPage() {
    Page page{};
    for (int i = 0; i < Count; ++i) {
        if (!visible(Row(i))) continue;
        if (row == i) page.selected = page.size;
        page.items[page.size++] = Row(i);
    }
    return page;
}

inline void move(int direction) {
    const auto page = currentPage();
    row = page.items[(page.selected + page.size + direction) % page.size];
}

inline void enterGroup() {
    const Row saved = remembered[row];
    row = saved != row && group(saved) == row ? saved : Row(row + 1);
}

inline void returnToRoot() {
    if (atRoot()) return;
    const Row parent = group(row);
    remembered[parent] = row;
    row = parent;
}
}
