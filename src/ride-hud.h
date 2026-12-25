#pragma once
#include <objidl.h>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")

namespace rideHud {
using meditation::Device;

struct Layout {
    POINT center;
    SIZE surface;
};

// 游戏输出按比例居中映射到客户区，黑边不计入地图边距。以原生退出键所在行对齐。
inline Layout layout(SIZE client, SIZE output) {
    if (output.cx <= 0 || output.cy <= 0) output = client;
    const double fit = std::min(double(client.cx)/output.cx, double(client.cy)/output.cy);
    const double scale = fit * output.cy / 1080.0;
    const double right = (client.cx + output.cx * fit) / 2;
    const double bottom = (client.cy + output.cy * fit) / 2;
    // 在原有间距上再向左留出两个按钮宽度（1080p 下每个 40 × 0.7 = 28 像素）。
    return {{std::lround(right - 208*scale), std::lround(bottom - 40*scale)},
            {std::lround(216*scale), std::lround(58*scale)}};
}

// ViceHook 的常规绘制队列只在脚本帧末发布。独立透明窗口只覆盖提示区域，不抢输入。
struct Prompt {
    HWND window{};
    ULONG_PTR token{};
    HDC dc{};
    HBITMAP image{};
    HGDIOBJ saved{};
    BYTE* pixels{};
    static constexpr int WIDTH = 216, HEIGHT = 58;
    POINT origin{};
    SIZE size{};
    int last{-1};

    ~Prompt() {
        if (window) DestroyWindow(window);
        if (saved) SelectObject(dc, saved);
        if (image) DeleteObject(image);
        if (dc) DeleteDC(dc);
        if (token) Gdiplus::GdiplusShutdown(token);
    }

    bool create() {
        Gdiplus::GdiplusStartupInput init;
        if (Gdiplus::GdiplusStartup(&token, &init, nullptr) != Gdiplus::Ok) return false;
        window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW |
            WS_EX_NOACTIVATE | WS_EX_TOPMOST, L"STATIC", L"", WS_POPUP, 0,0,1,1,
            nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        dc = CreateCompatibleDC(nullptr);
        return window && dc;
    }

    bool resize(SIZE next) {
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), next.cx, -next.cy, 1, 32, BI_RGB};
        auto bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&pixels), nullptr, 0);
        if (!bitmap) return false;
        auto old = SelectObject(dc, bitmap);
        if (!old) { DeleteObject(bitmap); return false; }
        if (image) DeleteObject(image);
        else saved = old;
        image = bitmap;
        size = next;
        last = -1;
        return true;
    }

    bool paint(Device device, float progress, bool enabled, bool english) {
        using namespace Gdiplus;
        Bitmap surface(size.cx, size.cy, size.cx * 4, PixelFormat32bppPARGB, pixels);
        Graphics g(&surface);
        g.Clear(Color(0,0,0,0));
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.ScaleTransform(float(size.cx)/WIDTH, float(size.cy)/HEIGHT);
        g.TranslateTransform(float(WIDTH - 29), 29.f);
        const Color ink(255,12,13,16), textColor(255,225,226,229);
        const Color buttonColor = enabled ? Color(255,220,223,229) : Color(255,190,193,199);
        SolidBrush labelFill(textColor), buttonFill(buttonColor), black(ink);
        Pen outline(ink, 3.5f), ring(textColor, 3.f), key(ink, 4.f);
        outline.SetLineJoin(LineJoinRound);
        FontFamily face(english ? L"Segoe UI" : L"Microsoft YaHei");
        const auto* font = face.IsAvailable() ? &face : FontFamily::GenericSansSerif();
        StringFormat fmt;
        fmt.SetLineAlignment(StringAlignmentCenter);
        fmt.SetAlignment(StringAlignmentFar);
        GraphicsPath label;
        if (label.AddString(english ? L"RydeMe" : L"坐我行", -1, font, FontStyleBold,
                23.f, PointF(0.f,0.f), &fmt) != Ok) return false;
        // 使用可见字形的边界对齐，避免中英文字体的行高和留白带偏基线。
        RectF bounds{};
        if (label.GetBounds(&bounds) != Ok) return false;
        Matrix align;
        align.Translate(-25.f-bounds.GetRight(), -bounds.Y-bounds.Height/2);
        if (label.Transform(&align) != Ok) return false;
        g.DrawPath(&outline,&label);
        g.FillPath(&labelFill,&label);
        g.ScaleTransform(0.70f, 0.70f);
        if (progress > 0) {
            g.FillEllipse(&black,-24,-24,48,48);
            g.DrawArc(&ring,-22.f,-22.f,44.f,44.f,-90.f,360.f*progress);
        }
        g.FillEllipse(&black,-20,-20,40,40);
        g.FillEllipse(&buttonFill,-18,-18,36,36);
        if (device == Device::Keyboard) {
            g.DrawLine(&key,-8,-9,8,-9);
            g.DrawLine(&key,0,-9,0,11);
        } else {
            g.DrawLine(&key,-8,-9,0,0);
            g.DrawLine(&key,8,-9,0,0);
            g.DrawLine(&key,0,0,0,10);
        }
        g.Flush(FlushIntentionSync);
        BLENDFUNCTION blend{AC_SRC_OVER,0,BYTE(enabled ? 255 : 135),AC_SRC_ALPHA};
        POINT from{};
        return UpdateLayeredWindow(window,nullptr,&origin,&size,dc,&from,0,&blend,ULW_ALPHA) != FALSE;
    }

    bool draw(HWND game, Device device, float progress, bool enabled, bool english, SIZE output) {
        MSG msg{};
        while (PeekMessageW(&msg,window,0,0,PM_REMOVE)) DispatchMessageW(&msg);
        RECT rect{};
        POINT pos{};
        if (!GetClientRect(game,&rect) || rect.bottom < 120 || !ClientToScreen(game,&pos)) return false;
        const auto [center,next] = layout({rect.right,rect.bottom},output);
        pos.x += center.x - MulDiv(WIDTH-29,next.cx,WIDTH);
        pos.y += center.y - MulDiv(29,next.cy,HEIGHT);
        if ((size.cx != next.cx || size.cy != next.cy) && !resize(next)) return false;
        const int id = int(device)*1000 + int(progress*100) + (enabled ? 200 : 0) + (english ? 400 : 0);
        if (id == last && pos.x == origin.x && pos.y == origin.y) return true;
        origin = pos;
        if (!paint(device,progress,enabled,english)) return false;
        if (last < 0) ShowWindow(window, SW_SHOWNOACTIVATE);
        last = id;
        return true;
    }
};
}
