#pragma once

namespace rideProbe {
constexpr Cell ACTIVE = 0x3954A11BDFD4E440, COORDS = 0x3C0878C4D64CF2F8;
bool installed{};
void trace(Cell now, const char* format, ...) {
    char line[240]{};
    const int prefix = std::snprintf(line,sizeof line,"[Ride] tick=%llu ",now);
    va_list args;
    va_start(args,format);
    std::vsnprintf(line+prefix,sizeof line-size_t(prefix),format,args);
    va_end(args);
    logLine(line);
}

#include "ride-pause.h"
#include "ride-order.h"
#include "ride-availability.h"

bool checkHost() {
    constexpr Cell THREAD_ID=0x9410969FAAADA3CB, SCRIPT_HASH=0xA3D9B69F43D36D80;
    if (!nativeExists(THREAD_ID) || !nativeExists(SCRIPT_HASH)) return false;
    const U id = U(headlights::call(THREAD_ID)[0]);
    return id && U(headlights::call(SCRIPT_HASH)[0])==0x5B5EEFFE &&
        runtime::hasModule(id,0) && runtime::hasModule(id,0x0E8E47D1);
}

#include "ride-submit.h"

void install(HMODULE module) {
    installed = nativeExists(ACTIVE) && nativeExists(COORDS) && nativeExists(headlights::PLAYER) &&
        nativeExists(availability::WANTED) && nativeExists(availability::MODE) &&
        nativeExists(availability::INDEX) && nativeExists(availability::CHARACTER) && pauseMonitor::install(module);
    logLine(installed ? "[Ride] map camera ready" : "[Ride] unsupported map camera or waypoint API");
}

void step(Cell now, const VhPad& pad) {
    if (!installed) return;
    // 仅在脚本线程读取设置，地图回调和提示线程通过原子开关同步。
    if (pauseMonitor::enabled != settings::current.rideEnabled) {
        pauseMonitor::enabled = settings::current.rideEnabled;
        if (!settings::current.rideEnabled) {
            pauseMonitor::pending = 0;
            orderProbe::search = {};
            availability::observeUntil = 0;
        } else {
            availability::nextPoll = 0;
        }
    }
    if (!settings::current.rideEnabled) return;
    pauseMonitor::english = settings::current.english;
    if (pad.buttons) pauseMonitor::device = getPadKind()==2 ? meditation::Device::PlayStation : meditation::Device::Xbox;
    const Cell sent = pauseMonitor::pending.load();
    if (!sent) {
        availability::poll(now);
        return;
    }
    if (gameMenu::active()) return;
    // 退出地图后才查找服务。首次分帧定位，后续校验缓存，不常驻扫描。
    if (!rideInput::timely(now,sent) || !pauseMonitor::foreground(GetForegroundWindow()) ||
        pauseMonitor::destination!=pauseMonitor::waypoint()) {
        cancelRide(now,"expired, focus or waypoint changed");
        return;
    }
    if (!orderProbe::locate(now)) {
        if (!orderProbe::search.running) cancelRide(now,"service unavailable");
        return;
    }
    submitRide(now,sent);
}
}
