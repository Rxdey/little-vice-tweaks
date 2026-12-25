#pragma once

// 坐标以 1080p 为基准，从右下角向内量。横纵单位使用相同的像素比例。
struct PromptCanvas {
    float x, y, dx, dy;
    static constexpr U BLACK = 0x08080BFF, WHITE = 0xFFFFFFFF;

    void disc(float radius, U color) const {
        float points[64]{};
        for (int i = 0; i < 32; ++i) {
            const float angle = i * 0.19634954f;
            points[i * 2] = x + std::cos(angle) * radius * dx;
            points[i * 2 + 1] = y + std::sin(angle) * radius * dy;
        }
        drawPoly(points, 32, color);
    }

    void line(float a, float b, float c, float d, float width, U color) const {
        drawLine(x + a * dx, y + b * dy, x + c * dx, y + d * dy, width * dy, color);
    }

    void ring(float progress) const {
        if (progress <= 0) return;
        disc(24, BLACK);
        float a = 0, b = -22;
        for (int i = 1; i <= 48; ++i) {
            const float t = std::min(float(i) / 48, progress);
            const float c = 22 * std::sin(t * 6.2831853f), d = -22 * std::cos(t * 6.2831853f);
            line(a,b,c,d,3,WHITE);
            if (t >= progress) break;
            a = c;
            b = d;
        }
    }

    void draw(Device device, float progress) const {
        for (int i = -1; i <= 1; ++i)
            for (int j = -1; j <= 1; ++j)
                if (i || j) drawText(ui::quickFinish(), x + (i * 2 - 33) * dx, y + (j * 2 - 17) * dy, 27 * dy, BLACK, 2);
        drawText(ui::quickFinish(), x - 33 * dx, y - 17 * dy, 27 * dy, WHITE, 2);
        ring(progress);
        disc(20, BLACK);
        disc(18, WHITE);
        // 手柄统一使用 Xbox 字母提示，保留设备识别用于长按切换保护。
        if (device == Device::Keyboard) {
            drawText(options.key, x, y - 16 * dy, 25 * dy, BLACK, 1);
        } else if (options.useY) {
            line(-8,-9,0,0,4,BLACK);
            line(8,-9,0,0,4,BLACK);
            line(0,0,0,10,4,BLACK);
        } else {
            line(-7,-9,7,9,4,BLACK);
            line(7,-9,-7,9,4,BLACK);
        }
    }
};

bool promptWindow(RECT& bounds) {
    const HWND window = GetForegroundWindow();
    DWORD process{};
    if (!window || !GetWindowThreadProcessId(window, &process) || process != GetCurrentProcessId() ||
        !GetClientRect(window, &bounds) || bounds.right < 160 || bounds.bottom < 120) return false;
    // 当前游戏版本的前端、用户暂停、菜单和系统暂停标识。
    const auto base = reinterpret_cast<Cell>(getGameBase());
    for (U offset : {0x09848C01u, 0x0ABBE2E0u, 0x0ABBE2E1u, 0x07446278u}) {
        BYTE paused{};
        if (!base || !copyField(base + offset, paused) || paused) return false;
    }
    return true;
}

bool updatePrompt(HoldInput& hold, Cell now, const RECT& bounds) {
    VhPad pad{};
    const bool connected = getPadState(&pad) != FALSE;
    const bool button = connected && (pad.buttons & (options.useY ? 0x8000 : 0x4000));
    const bool key = down(options.key[0]) && !down(VK_CONTROL) && !down(VK_MENU) && !down(VK_SHIFT);
    bool keyboardActive = !connected || key;
    if (connected && !button && !key && keyboardModeAvailable) {
        nativeInit(KEYBOARD_MODE);
        nativePush64(0);
        const auto* mode = nativeCall();
        keyboardActive = mode && U(mode[0]);
    }
    const Device device = keyboardActive ? Device::Keyboard :
        getPadKind() == 2 ? Device::PlayStation : Device::Xbox;
    const bool cancel = (pad.buttons & 0x2000) || down(VK_ESCAPE) || (button && key);
    if (cancel) hold = {};
    const bool complete = !cancel && hold.update(now, device, key || button);
    const float dy = 1.f / 1080.f;
    const float dx = dy * float(bounds.bottom) / float(bounds.right);
    PromptCanvas{1 - float(options.right) * dx, 1 - float(options.bottom) * dy, dx, dy}.draw(device, hold.progress);
    return complete;
}
