#pragma once
#include "headlights.h"
#include "menu-input.h"

namespace menu {
enum Row { Meditation, Enabled, Lighting, Light, Ride, RideEnabled, Salon, SalonList, SalonMode, Tag, TagEnabled, General, MenuKey, Language, Reset, Count };
inline Row row = Meditation;
inline bool expanded[Count]{};
constexpr Row group(Row item) {
    return item < Lighting ? Meditation : item < Ride ? Lighting : item < Salon ? Ride :
        item < Tag ? Salon : item < General ? Tag : General;
}
inline bool visible(Row item) { return group(item) == item || expanded[group(item)]; }
inline void move(int direction) {
    do { row = Row((int(row) + Count + direction) % Count); } while (!visible(row));
}
enum class Mode { Browse, Capture, Confirm };
inline bool open{};
inline Mode mode{};
inline const char* message = nullptr;
inline bool swallowFrame{};
constexpr ui::Label NAMES[]{
    {"快速冥想", "Quick Meditation"},
    {"启用快速冥想", "Enable Quick Meditation"},
    {"车辆灯光", "Vehicle Lights"},
    {"车前补光（实验）", "Extra lighting (beta)"},
    {"坐我行", "RydeMe"},
    {"启用地图叫车", "Enable map rides"},
    {"家庭镜子", "Home Mirror"},
    {"沙龙列表", "Salon list"},
    {"沙龙解锁方式", "Salon access"},
    {"据点联动标记", "Group tagging"},
    {"启用据点联动标记", "Enable group tagging"},
    {"通用设置", "General"},
    {"菜单快捷键", "Menu shortcut"},
    {"语言 / Language", "Language / 语言"},
    {"恢复默认设置", "Restore defaults"},
};
constexpr ui::Label GROUP_HELP{"确认展开或收起，收起后功能保持原设置。", "Confirm to expand or collapse this group."};
constexpr ui::Label HELP[]{
    GROUP_HELP,
    {"关闭后不再查找冥想对象，也不会响应完成按键。", "Turn off to disable both finish shortcuts."},
    GROUP_HELP,
    {"左右切换补光档位。", "Use left or right to adjust lighting."},
    GROUP_HELP,
    {"设置目的地后，长按 T 或手柄 Y 一秒叫车。", "Set a waypoint, then hold T or Y for 1 second."},
    GROUP_HELP,
    {"关闭后在家庭镜子中不注入沙龙列表，恢复原版镜子（可能避免卡顿）。", "Turn off to restore the vanilla home mirror without the salon list (may avoid the pause)."},
    {"访问模式下，到店打开服务菜单即可解锁。", "Visit a salon and open its menu to unlock it."},
    GROUP_HELP,
    {"开启后，用望远镜标记据点敌人会联动标记或取消同据点敌人。", "Tag or untag an outpost enemy to tag or untag the whole outpost."},
    GROUP_HELP,
    {"按回车录入打开或关闭本菜单的组合键。", "Press Enter to change the menu shortcut."},
    {"左右切换语言，立即生效。", "Use left or right to switch languages instantly."},
    {"恢复所有设置，包括语言和快捷键。", "Reset all settings, including language and shortcuts."},
};
static_assert(std::size(NAMES) == Count && std::size(HELP) == Count);

inline std::string value(Row item) {
    const auto& o = settings::current;
    switch (item) {
    case Meditation:
    case Enabled: return o.enabled ? ui::text("已开启", "On") : ui::text("已关闭", "Off");
    case Lighting:
    case Light: return o.lightLevel ? std::to_string(o.lightLevel) + ui::text(" 档", "") : ui::text("关闭", "Off");
    case Ride:
    case RideEnabled: return o.rideEnabled ? ui::text("已开启", "On") : ui::text("已关闭", "Off");
    case Salon:
    case SalonList: return o.salonEnabled ? ui::text("已开启", "On") : ui::text("已关闭", "Off");
    case SalonMode: return o.visitedOnly ? ui::text("访问后解锁", "Visited only") : ui::text("全部解锁", "All salons");
    case Tag:
    case TagEnabled: return o.tagEnabled ? ui::text("已开启", "On") : ui::text("已关闭", "Off");
    case Language: return o.english ? "English" : "简体中文";
    case General:
    case MenuKey: return settings::label(o.menu);
    default: return ui::text("重置", "Reset");
    }
}

inline void apply(const settings::Options& next) {
    if (!settings::save(next)) {
        logLine("[LittleViceTweaks] Failed to save LittleViceTweaks/settings.ini");
        message = ui::text("保存失败，请检查 LittleViceTweaks 文件夹的写入权限。", "Save failed. Check write access to the LittleViceTweaks folder.");
        return;
    }
    settings::current = next;
    mode = Mode::Browse;
    message = row == Light ? nullptr : ui::text("已保存", "Saved");
}

inline void capture(unsigned combo) {
    auto next = settings::current;
    if (!settings::valid(combo)) { message = ui::text("请使用修饰键和字母、数字或 F1 至 F12。", "Use a modifier with a letter, digit or F1–F12."); return; }
    next.menu = combo;
    if (next.menu == next.finish) { message = ui::text("两个快捷键不能相同，请重新输入。", "Choose a different shortcut for each action."); return; }
    apply(next);
}

inline void change(int direction) {
    auto next = settings::current;
    switch (row) {
    case Enabled: next.enabled = !next.enabled; break;
    case RideEnabled: next.rideEnabled = !next.rideEnabled; break;
    case Light: next.lightLevel = std::clamp(next.lightLevel + direction, 0, settings::MAX_LIGHT_LEVEL); break;
    case SalonList: next.salonEnabled = !next.salonEnabled; break;
    case SalonMode: next.visitedOnly = !next.visitedOnly; break;
    case TagEnabled: next.tagEnabled = !next.tagEnabled; break;
    case Language: next.english = !next.english; break;
    case Reset: mode = Mode::Confirm; return;
    default: mode = Mode::Capture; return;
    }
    apply(next);
}

// ViceHook 的键盘回调与脚本在同一线程。改键模式优先，避免触发原快捷键。
inline void dismiss() {
    open = swallowFrame = usingPad = false;
    mode = Mode::Browse;
    message = nullptr;
    guard = {};
}

inline bool handle(unsigned combo) {
    if (combo == VK_GAMEPAD_MENU && open) {
        dismiss();
        return true;
    }
    const bool pad = combo >= VK_GAMEPAD_A && combo <= VK_GAMEPAD_RIGHT_THUMBSTICK_LEFT;
    if (pad) {
        if (!open) return false;
        combo = navigation(combo);
        if (!combo || (mode == Mode::Capture && combo != VK_ESCAPE)) return true;
    }
    const auto key = combo & 255;
    if (!open && combo != settings::current.menu) return false;
    usingPad = pad;
    swallowFrame = true;
    message = nullptr;
    if (open && key == VK_ESCAPE) {
        if (mode == Mode::Browse) open = false;
        mode = Mode::Browse;
    } else if (open && mode == Mode::Capture) {
        capture(combo);
    } else if (combo == settings::current.menu) {
        open = !open;
        mode = Mode::Browse;
    } else if (mode == Mode::Confirm) {
        if (key == VK_RETURN) apply(settings::Options{});
    } else if (key == VK_UP || key == VK_DOWN) {
        move(key == VK_UP ? -1 : 1);
    } else if (group(row) == row) {
        if (key == VK_RETURN) expanded[row] = !expanded[row];
        if (key == VK_LEFT || key == VK_RIGHT) expanded[row] = key == VK_RIGHT;
    } else if (pad && key == VK_RETURN && row == MenuKey) {
        message = ui::text("修改键盘快捷键请使用键盘。", "Use the keyboard to change shortcuts.");
    } else if (key == VK_RETURN || ((key == VK_LEFT || key == VK_RIGHT) &&
               (row == Enabled || row == RideEnabled || row == Light || row == SalonList || row == SalonMode || row == TagEnabled || row == Language))) {
        change(key == VK_LEFT ? -1 : 1);
    }
    return true;
}

inline void draw(const RECT& bounds) {
    const float unit = std::min(1.35f, float(bounds.bottom) / float(bounds.right));
    const float x = .045f, width = (settings::current.english ? .54f : .46f) * unit, pad = .021f * unit;
    constexpr U WHITE = 0xFAF8FFFF, GRAY = 0xC2C0D1FF, PINK = 0xFF88B7FF, INK = 0x191524FF;
    int rows = 0;
    for (int i = 0; i < Count; ++i) rows += visible(Row(i));
    // 展开多个分组时向上移动面板，保留底部操作提示。
    const float height = .178f + .046f * rows;
    const float top = std::min(.135f, (1.f-height)/2);
    drawRect(x,top,width,height,0x14111EF5);
    drawRect(x,top,width,.004f,PINK);
    drawText("Little Vice Tweaks",x+pad,top+.016f,.031f,WHITE,0);
    drawText(ui::text("设置", "Settings"),x+width-pad,top+.023f,.020f,PINK,2);
    float y = top+.064f;
    for (int i = 0; i < Count; ++i) {
        if (!visible(Row(i))) continue;
        const bool header = group(Row(i)) == Row(i);
        const bool selected = int(row) == i;
        if (selected) drawRect(x+pad*.45f,y,width-pad*.9f,.043f,WHITE);
        const std::string name = std::string(header ? (expanded[i] ? "−  " : "+  ") : "    ") + NAMES[i].get();
        drawText(name.c_str(),x+pad,y+.007f,.020f,selected ? INK : header ? PINK : WHITE,0);
        const auto text = selected && mode == Mode::Capture ? ui::text("等待按键", "Press a key") :
            selected && mode == Mode::Confirm ? ui::text("再次回车确认", "Confirm again") : value(Row(i));
        drawText(text.c_str(),x+width-pad,y+.007f,.020f,selected ? INK : GRAY,2);
        y += .046f;
    }
    const char* help = mode == Mode::Capture ?
        ui::text("按 Ctrl、Shift 或 Alt 加主键，Esc 取消。", "Use Ctrl, Shift or Alt with a key. Esc cancels.") :
        mode == Mode::Confirm ? ui::text("按回车恢复全部默认设置，Esc 取消。", "Confirm to reset all settings. Esc cancels.") : row == Light ? headlights::status() : HELP[row].get();
    drawText(message ? message : help,x+pad,y+.012f,.016f,message ? PINK : GRAY,0);
    drawRect(x+pad,y+.054f,width-2*pad,.001f,0xFFFFFF38);
    const char* footer = usingPad ? ui::text("方向键  选择 / 调整    A / ×  确认    B / ○  返回", "D-pad  Navigate / Adjust    A / ×  Select    B / ○  Back") :
        ui::text("↑ ↓  选择     ← →  调整     回车  确认     Esc  返回", "↑ ↓  Select    ← →  Adjust    Enter  Confirm    Esc  Back");
    drawText(footer,x+pad,y+.070f,.016f,WHITE,0);
}
}
