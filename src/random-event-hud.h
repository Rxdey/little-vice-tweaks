#pragma once
#include "random-event-record.h"
#include "random-event-overlay.h"

namespace randomProbe::hud {
constexpr Cell PROJECT = 0x3374F13934AF2850, LIFETIME = 180000;
constexpr size_t LIMIT = overlay::LIMIT;
constexpr U GOLD = 0xFFD342FF, GREEN = 0x54FFACFF, INK = 0x111420EF;
struct Pin {
    const Instance* source{};
    U id{};
    Pair guid{}, pos{};
    double distance{};
    int bearingIndex{-1};
};
inline std::array<Pin,LIMIT> pins{};
inline Cell expires{}, nextRead{};
inline bool projection{};
inline Cell hiddenAt{},lastTick{};

// 脚本停帧时，窗口线程仍能确认地图暂停。先补齐隐藏时长，再检查过期。
inline void resumeClock(Cell now) {
    if (overlay::sawPause.exchange(false) && expires && !hiddenAt && lastTick && now>lastTick)
        expires+=now-lastTick;
    lastTick=now;
}

// 地图和暂停菜单占用屏幕时不投影，候选的三分钟只计可见时长。
inline bool visible(Cell now, bool paused) {
    if (paused) {
        overlay::hide();
        if (expires && !hiddenAt) hiddenAt = now;
        return false;
    }
    if (hiddenAt) {
        if (expires) expires += now - hiddenAt;
        hiddenAt = 0;
        nextRead = 0;
    }
    return true;
}

inline void clear() {
    overlay::hide();
    overlay::sawPause=false;
    pins.fill({});
    expires = nextRead = hiddenAt = 0;
}

// 指向固定容量的实例数组。只用原槽位检查生命周期，不再读取实例的新位置。
inline void prune(Cell now) {
    if (!expires) return;
    if (!active.load() || (!hiddenAt && now >= expires)) { clear(); return; }
    bool any{};
    for (auto& pin : pins) {
        if (!pin.source) continue;
        if (pin.source->id != pin.id || pin.source->guid != pin.guid) pin = {};
        else any = true;
    }
    if (!any) clear();
}

using overlay::Point;
inline bool project(Pair pos, Point& screen) {
    if (!projection) return false;
    alignas(16) float x{}, y{};
    const auto ok = headlights::call(PROJECT, {pos[0], pos[1], reinterpret_cast<Cell>(&x), reinterpret_cast<Cell>(&y)});
    if (!U(ok[0]) || !(x > 0 && x < 1 && y > 0 && y < 1)) return false;
    screen = {x,y};
    return true;
}

// 只挪开重叠的文字，底端小菱形始终对准原始 XYZ 投影。
inline void drawPoint(overlay::Marker& marker,const Pin& pin, Point target, float unit, U color, std::array<Point,LIMIT>& labels, size_t n) {
    const float width = .173f*unit;
    const float x = std::clamp(target.x,width*.5f+.01f,.99f-width*.5f);
    const float sign = target.y < .39f ? 1.f : -1.f;
    float y = target.y + sign*.098f;
    for (size_t pass=0; pass<n; ++pass) {
        const auto overlaps = [&](Point p) { return std::abs(p.x-x)<width && std::abs(p.y-y)<.042f; };
        if (!std::any_of(labels.begin(),labels.begin()+n,overlaps)) break;
        y += sign*.086f;
    }
    labels[n] = {x,y};
    marker={target,{x,y},color,true};
    std::snprintf(marker.text,sizeof marker.text,"#%u   %.0f m",pin.id,pin.distance);
}

inline void draw(Cell now, float unit) {
    if (hiddenAt || !active.load()) return;
    unit = std::clamp(unit,.25f,1.35f);
    if (now < bannerUntil) {
        const float width = std::min(.92f,.56f*unit);
        drawRect(.5f-width*.5f,.117f,width,.050f,INK);
        drawRect(.5f-width*.5f,.117f,width,.004f,GREEN);
        drawText(banner,.5f,.127f,.025f,0xFFFFFFFF,1);
    }
    if (!expires) return;
    if (now >= nextRead) {
        nextRead = now + 200;
        const auto player = playerPosition();
        for (auto& pin : pins) if (pin.source) {
            pin.distance = distanceTo(pin.pos,player);
            if (pin.distance >= 0) pin.bearingIndex = bearing(player,pin.pos);
        }
    }
    overlay::Frame frame{GetForegroundWindow(),now,reinterpret_cast<Cell>(getGameBase())};
    size_t visible{}, outside{};
    std::array<Point,LIMIT> labels{};
    for (const auto& pin : pins) {
        if (!pin.source || pin.distance < 0) continue;
        const U color = pin.source->signal.notified ? GREEN : GOLD;
        auto& marker=frame.markers[frame.count++];
        Point point{};
        if (project(pin.pos,point)) {
            drawPoint(marker,pin,point,unit,color,labels,visible++);
            continue;
        }
        // 背向目标或投影不可用时，保留相对于角色朝向的距离指引。
        const Point label{.97f-.15f*unit,.30f+.041f*float(outside++)};
        marker={label,label,color,false};
        const char* side = pin.bearingIndex < 0 ? "?" : DIRECTIONS[pin.bearingIndex].get();
        std::snprintf(marker.text,sizeof marker.text,"#%u   %.0f m   %s",pin.id,pin.distance,side);
    }
    overlay::publish(frame);
}
}
