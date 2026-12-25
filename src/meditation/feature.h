#pragma once

namespace meditation {
const auto& options = settings::current;
void trace(const char* format, ...) {
    char body[380]{}, line[460]{};
    va_list args;
    va_start(args, format);
    std::vsnprintf(body, sizeof body, format, args);
    va_end(args);
    std::snprintf(line, sizeof line, "[Meditation] tick=%llu %s", GetTickCount64(), body);
    logLine(line);
}

#include "instance-probe.h"

constexpr Cell GAMEPLAY_CAMERA = 0xB7CB1BED799F158E;
constexpr Cell KEYBOARD_MODE = 0xD81D48E75A8E2B98;
bool keyboardModeAvailable{};
bool down(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }
#include "hold-input.h"
#include "hold-hud.h"
HoldInput hold{};


bool inScene() {
    nativeInit(GAMEPLAY_CAMERA);
    const auto* value = nativeCall();
    if (!value) trace("camera unavailable");
    return value && !U(value[0]);
}

void step(Cell now, bool pressed) {
    const U revision = actions.revision.load();
    if (revision != instance.revision) {
        hold = {};
        instance = {};
        actions.snapshot(instance.handles, instance.revision);
    }
    if (!instance.complete() || instance.quick.sent || instance.failed) return;

    instance.poll(now);
    RECT bounds{};
    if (!instance.canFinish(now) || !inScene() || !promptWindow(bounds) ||
        actions.revision.load() != instance.revision) {
        hold = {};
        return;
    }
    if (pressed || updatePrompt(hold, now, bounds)) {
        const bool sent = instance.requestFinish(now);
        hold = {};
        if (!sent) showNotification(ui::text("状态已变化，请松开后重试", "Meditation changed. Release and try again."));
    }
}

bool initialize() {
    keyboardModeAvailable = nativeExists(KEYBOARD_MODE) != FALSE;
    return getGameVersion() == 1794606036 && nativeExists(GAMEPLAY_CAMERA) &&
           nativeExists(REMOVE_ACTION) && nativeExists(CREATE_ACTION) &&
           runtime::watchNative(REMOVE_ACTION, observeInstance) &&
           runtime::watchNative(CREATE_ACTION, observeInstance);
}
}
