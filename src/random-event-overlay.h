#pragma once
#include "ride-hud.h"
#include "game-menu.h"

namespace randomProbe::overlay {
constexpr size_t LIMIT=5;
constexpr Cell STALE_MS=180;
struct Point { float x{},y{}; };
struct Marker {
    Point target{},label{};
    U color{};
    bool onScreen{};
    char text[112]{};
};
struct Frame {
    HWND game{};
    Cell at{},base{};
    size_t count{};
    Marker markers[LIMIT]{};
};
inline SRWLOCK frameLock=SRWLOCK_INIT;
inline Frame latest{};
inline HMODULE owner{};
inline std::atomic_bool running{},sawPause{};
inline std::atomic<DWORD> failure{};

inline bool fresh(const Frame& frame,Cell now,HWND foreground,bool paused) {
    return !paused && frame.count && frame.game && frame.game==foreground &&
        now>=frame.at && now-frame.at<STALE_MS;
}
inline Frame snapshot() {
    AcquireSRWLockShared(&frameLock);
    const auto frame=latest;
    ReleaseSRWLockShared(&frameLock);
    return frame;
}
inline void hide() {
    AcquireSRWLockExclusive(&frameLock);
    latest={};
    ReleaseSRWLockExclusive(&frameLock);
}

// 每个候选只占用一个小窗口，借用叫车提示的透明窗口和位图生命周期。
inline Gdiplus::Color rgba(U c) { return Gdiplus::Color((c>>8)|(c<<24)); }
inline void diamond(Gdiplus::Graphics& g,float x,float y,float radius,Gdiplus::SolidBrush& fill) {
    const Gdiplus::PointF points[]{{x,y-radius},{x+radius,y},{x,y+radius},{x-radius,y}};
    g.FillPolygon(&fill,points,4);
}
inline bool paint(rideHud::Prompt& panel,const Marker& m,POINT origin,SIZE client) {
    using namespace Gdiplus;
    const float height=float(client.cy);
    const float x=m.label.x*float(client.cx),y=m.label.y*height;
    const float tx=m.target.x*float(client.cx),ty=m.target.y*height;
    const float width=height*(m.onScreen?.173f:.30f);
    const float top=y+(m.onScreen ? (ty>y ? -.062f:.028f)*height : 0.f);
    const float padding=height*.010f+2.f;
    const LONG left=LONG(std::floor(std::min(x-width*.5f,tx)-padding));
    const LONG above=LONG(std::floor(std::min(top,ty)-padding));
    SIZE size{LONG(std::ceil(std::max(x+width*.5f,tx)+padding))-left,
        LONG(std::ceil(std::max(top+.034f*height,ty)+padding))-above};
    // 投影随镜头产生亚像素变化，复用足够大的位图，避免逐帧重建。
    size.cx=std::max(panel.size.cx,size.cx+2);
    size.cy=std::max(panel.size.cy,size.cy+2);
    if ((panel.size.cx!=size.cx || panel.size.cy!=size.cy) && !panel.resize(size)) return false;
    Bitmap bitmap(size.cx,size.cy,size.cx*4,PixelFormat32bppPARGB,panel.pixels);
    Graphics g(&bitmap);
    g.Clear(Color(0,0,0,0));
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.TranslateTransform(-float(left),-float(above));
    const Color ink=rgba(0x111420EF),tint=rgba(m.color);
    SolidBrush black(ink),color(tint),white(Color(255,255,255,255));
    if (m.onScreen) {
        Pen border(ink,height*.006f),line(tint,height*.0025f);
        g.DrawLine(&border,tx,ty,x,y);
        g.DrawLine(&line,tx,ty,x,y);
        diamond(g,tx,ty,height*.008f,black);
        diamond(g,tx,ty,height*.005f,color);
        diamond(g,x,y,height*.024f,black);
        diamond(g,x,y,height*.020f,color);
        diamond(g,x,y,height*.011f,black);
    }
    const RectF box(x-width*.5f,top,width,.034f*height);
    g.FillRectangle(&black,box);
    g.FillRectangle(&color,box.X,box.Y,width,.003f*height);
    wchar_t text[112]{};
    if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,m.text,-1,text,int(std::size(text)))) return false;
    FontFamily family(L"Microsoft YaHei");
    Font font(family.IsAvailable()?&family:FontFamily::GenericSansSerif(),height*.019f,FontStyleRegular,UnitPixel);
    StringFormat fmt;
    fmt.SetAlignment(StringAlignmentCenter);
    fmt.SetLineAlignment(StringAlignmentCenter);
    fmt.SetFormatFlags(StringFormatFlagsNoWrap);
    if (g.DrawString(text,-1,&font,box,&fmt,&white)!=Ok) return false;
    g.Flush(FlushIntentionSync);
    origin.x+=left;
    origin.y+=above;
    POINT from{};
    BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
    return UpdateLayeredWindow(panel.window,nullptr,&origin,&size,panel.dc,&from,0,&blend,ULW_ALPHA)!=FALSE;
}

// 地图暂停时脚本可能完全停帧。只读暂停标记和已复制的屏幕坐标，不在窗口线程调用 native。
inline bool paused(Cell base) {
    for (Cell offset:gameMenu::FLAGS) {
        BYTE flag{};
        if (!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(base+offset),&flag,1,nullptr)) {
            failure=GetLastError();
            return true;
        }
        if (flag) return true;
    }
    return false;
}
inline void render() {
    rideHud::Prompt panels[LIMIT]{};
    Cell last{};
    for (;;) {
        const Frame frame=snapshot();
        if (!frame.count || failure.load()) return;
        const bool pause=paused(frame.base);
        if (pause) sawPause=true;
        RECT bounds{};
        POINT origin{};
        const bool show=fresh(frame,GetTickCount64(),GetForegroundWindow(),pause) &&
            GetClientRect(frame.game,&bounds) && bounds.right>=160 && bounds.bottom>=120 &&
            ClientToScreen(frame.game,&origin);
        for (size_t i=0;i<LIMIT;++i) {
            auto& panel=panels[i];
            if (panel.window) {
                MSG msg{};
                while (PeekMessageW(&msg,panel.window,0,0,PM_REMOVE)) DispatchMessageW(&msg);
            }
            if (!show || i>=frame.count) {
                if (panel.window && IsWindowVisible(panel.window)) ShowWindow(panel.window,SW_HIDE);
                continue;
            }
            if (frame.at==last) continue;
            if ((!panel.window && !panel.create()) ||
                !paint(panel,frame.markers[i],origin,{bounds.right,bounds.bottom})) {
                const DWORD err=GetLastError();
                failure=err ? err : ERROR_GEN_FAILURE;
                return;
            }
            if (!IsWindowVisible(panel.window)) ShowWindow(panel.window,SW_SHOWNOACTIVATE);
        }
        last=show ? frame.at : 0;
        Sleep(show ? 16 : 40);
    }
}
inline void CALLBACK worker(PTP_CALLBACK_INSTANCE,void*) {
    const auto dpi=SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    render();
    if (dpi) SetThreadDpiAwarenessContext(dpi);
    running=false;
}
inline void publish(const Frame& frame) {
    AcquireSRWLockExclusive(&frameLock);
    latest=frame;
    ReleaseSRWLockExclusive(&frameLock);
    if (!owner || !frame.count || running || failure || running.exchange(true)) return;
    TP_CALLBACK_ENVIRON env{};
    InitializeThreadpoolEnvironment(&env);
    SetThreadpoolCallbackLibrary(&env,owner);
    if (!TrySubmitThreadpoolCallback(worker,nullptr,&env)) {
        failure=GetLastError();
        running=false;
    }
    DestroyThreadpoolEnvironment(&env);
}
}
