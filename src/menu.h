#pragma once
#include "headlights.h"
#include "menu-input.h"
#include "menu-pages.h"

namespace menu {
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
    {"展柜联动（实验）", "Case linking (Experimental)"},
    {"启用展柜联动", "Enable case linking"},
    {"击碎间隔", "Break interval"},
    {"珠宝拾取（实验）", "Jewelry pickup (Experimental)"},
    {"拾取模式", "Pickup mode"},
    {"随机事件（实验）", "Random events (Experimental)"},
    {"附近事件通知", "Nearby event notifications"},
    {"主动检索附近随机事件", "Find nearby events"},
    {"显示数量", "Pin count"},
    {"检索范围", "Search range"},
    {"检索快捷键", "Search shortcut"},
    {"通用设置", "General"},
    {"菜单快捷键", "Menu shortcut"},
    {"语言 / Language", "Language / 语言"},
    {"恢复默认设置", "Restore defaults"},
};
constexpr ui::Label HELP[]{
    {"设置冥想快速完成。", "Set up quick meditation."},
    {"关闭后停止查找冥想点并隐藏提示。", "Turn off to stop checking for meditation and hide the prompt."},
    {"调整夜间驾驶时的车前补光。", "Adjust extra lighting for night driving."},
    {"左右切换补光档位。", "Use left or right to adjust lighting."},
    {"设置地图快捷叫车。", "Set up ride requests from the map."},
    {"设置目的地后，长按 T 或手柄 Y 一秒叫车。", "Set a waypoint, then hold T or Y for 1 second."},
    {"选择家庭镜子中可用的沙龙。", "Choose which salons appear in the home mirror."},
    {"关闭后恢复原版镜子，可能缓解卡顿。", "Turn off to restore the original mirror and reduce stutter."},
    {"访问模式下，到店打开服务菜单即可解锁。", "Visit a salon and open its menu to unlock it."},
    {"设置同一据点内的批量标记。", "Set up group tagging at outposts."},
    {"用望远镜标记或取消标记时联动同据点敌人。", "Tag or untag enemies together at the same outpost."},
    {"未检测到的展柜可能被遗漏，可手动击碎。", "Undetected cases may be skipped. Smash them manually."},
    {"关闭后只击碎当前展柜。", "Turn off to break only the case you smash."},
    {"左右调整击碎间隔，范围 50–1000 毫秒。", "Set the delay between cases from 50 to 1000 ms."},
    {"选择单柜拾取或同店填包。", "Choose a jewelry pickup mode."},
    {"左右切换原版、单柜或同店已碎展柜填包。", "Choose vanilla, one case or fill a bag in this shop."},
    {"设置附近通知、主动检索和快捷键。", "Configure alerts, manual search and the search shortcut."},
    {"弹出通知，用约 6 秒的横幅显示距离和方向。", "Show a notification and a 6s distance and direction banner."},
    {"按快捷键标记附近候选 3 分钟，再按清除。", "Pin nearby candidates for 3 minutes. Press again to clear."},
    {"左右调整候选标记数量，范围 3–5。", "Choose how many pins to show, from 3 to 5."},
    {"可选 1、1.5 或 2 公里。", "Choose a search radius of 1, 1.5 or 2 km."},
    {"回车修改检索键，支持单键或组合键。", "Press Enter to set a single key or a key combination."},
    {"设置菜单快捷键、语言或恢复默认设置。", "Change the menu shortcut, language or restore defaults."},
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
    case CaseLink:
    case CaseLinkEnabled: return o.caseLinkEnabled ? ui::text("已开启", "On") : ui::text("已关闭", "Off");
    case CaseInterval: return std::to_string(o.caseInterval) + " ms";
    case Jewelry:
    case JewelryMode: return o.jewelryMode==2 ? ui::text("填满背包拾取","Fill bag") :
        o.jewelryMode==1 ? ui::text("展柜合并拾取","One case") : ui::text("关闭","Off");
    case RandomEvent: return o.eventNotify || o.eventManual ? ui::text("已开启", "On") : ui::text("已关闭", "Off");
    case EventNotify: return o.eventNotify ? ui::text("已开启", "On") : ui::text("已关闭", "Off");
    case EventManual: return o.eventManual ? ui::text("已开启", "On") : ui::text("已关闭", "Off");
    case EventCount: return std::to_string(o.eventCount);
    case EventRadius: {
        char text[16]{};
        std::snprintf(text, sizeof text, "%.1f km", o.eventRadius / 1000.0);
        return text;
    }
    case EventKey: return o.eventKey ? settings::label(o.eventKey) : ui::text("未设置", "Not set");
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
    if (row == EventKey) {
        if (!settings::validEventKey(combo)) {
            message = ui::text("请按下字母、数字或 F1 至 F12，可加 Ctrl、Shift 或 Alt。", "Press a letter, digit or F1–F12, optionally with Ctrl, Shift or Alt.");
            return;
        }
        if (combo == (settings::ALT | '4') || combo == (settings::ALT | '5')) {
            message = ui::text("Alt+4 和 Alt+5 是调试键，请换一个。", "Alt+4 and Alt+5 are reserved. Choose another.");
            return;
        }
        next.eventKey = combo;
    } else {
        if (!settings::valid(combo)) {
            message = ui::text("请使用修饰键和字母、数字或 F1 至 F12。", "Use a modifier with a letter, digit or F1–F12.");
            return;
        }
        next.menu = combo;
    }
    if (next.eventKey == next.menu) {
        message = ui::text("快捷键不能与其他功能相同，请重新输入。", "Choose a different shortcut for each action.");
        return;
    }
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
    case CaseLinkEnabled: next.caseLinkEnabled = !next.caseLinkEnabled; break;
    case CaseInterval: next.caseInterval = std::clamp(next.caseInterval + direction * settings::CASE_INTERVAL_STEP,
        settings::MIN_CASE_INTERVAL, settings::MAX_CASE_INTERVAL); break;
    case JewelryMode: next.jewelryMode = (next.jewelryMode + direction + 3) % 3; break;
    case EventNotify: next.eventNotify = !next.eventNotify; break;
    case EventManual: next.eventManual = !next.eventManual; break;
    case EventCount: next.eventCount = std::clamp(next.eventCount + direction,
        settings::MIN_EVENT_COUNT, settings::MAX_EVENT_COUNT); break;
    case EventRadius: next.eventRadius = settings::eventRadiusAt(settings::eventRadiusTier(next.eventRadius) + direction); break;
    case Language: next.english = !next.english; break;
    case Reset: mode = Mode::Confirm; return;
    default: mode = Mode::Capture; return;
    }
    apply(next);
}

// ViceHook 的键盘回调与脚本在同一线程。改键模式优先，避免触发原快捷键。
inline void dismiss() {
    returnToRoot();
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
    if (open && (key == VK_ESCAPE || key == VK_BACK)) {
        // 先取消录入或重置确认，再退回分类，最后关闭主菜单。
        if (mode == Mode::Browse) {
            if (atRoot()) open = false;
            else returnToRoot();
        }
        mode = Mode::Browse;
    } else if (open && mode == Mode::Capture) {
        capture(combo);
    } else if (combo == settings::current.menu) {
        returnToRoot();
        open = !open;
        mode = Mode::Browse;
    } else if (mode == Mode::Confirm) {
        if (key == VK_RETURN) apply(settings::Options{});
    } else if (key == VK_UP || key == VK_DOWN) {
        move(key == VK_UP ? -1 : 1);
    } else if (atRoot()) {
        if (key == VK_RETURN) enterGroup();
    } else if (pad && key == VK_RETURN && (row == MenuKey || row == EventKey)) {
        message = ui::text("修改键盘快捷键请使用键盘。", "Use the keyboard to change shortcuts.");
    } else if (key == VK_RETURN || ((key == VK_LEFT || key == VK_RIGHT) &&
               row != MenuKey && row != EventKey && row != Reset)) {
        change(key == VK_LEFT ? -1 : 1);
    }
    return true;
}

inline void draw(const RECT& bounds) {
    const auto page = currentPage();
    const bool root = atRoot();
    const float unit = std::min(1.35f, float(bounds.bottom) / float(bounds.right));
    const float x = .045f, width = .56f * unit, pad = .021f * unit;
    constexpr U WHITE = 0xFAF8FFFF, GRAY = 0xC2C0D1FF, PINK = 0xFF88B7FF, INK = 0x191524FF;
    constexpr float TOP = .135f, SPACING = .046f;
    const int count = std::min(page.size, MAX_ROWS), first = page.first();
    const float height = .214f + SPACING * count;
    drawRect(x,TOP,width,height,0x14111EF5);
    drawRect(x,TOP,width,.004f,PINK);
    drawText("Little Vice Tweaks",x+pad,TOP+.016f,.031f,WHITE,0);
    drawText(root ? ui::text("设置", "Settings") : NAMES[group(row)].get(),x+pad,TOP+.060f,.021f,PINK,0);
    char counter[32]{};
    std::snprintf(counter,sizeof counter,"%d / %d",page.selected+1,page.size);
    drawText(counter,x+width-pad,TOP+.061f,.019f,GRAY,2);
    float y = TOP+.100f;
    for (int i = first; i < first + count; ++i) {
        const Row item = page.items[i];
        const bool selected = row == item;
        if (selected) drawRect(x+pad*.45f,y,width-pad*.9f,SPACING-.003f,WHITE);
        drawText(NAMES[item].get(),x+pad,y+.007f,.020f,selected ? INK : WHITE,0);
        auto text = selected && mode == Mode::Capture ? ui::text("等待按键", "Press a key") :
            selected && mode == Mode::Confirm ? ui::text("再次确认", "Confirm again") : value(item);
        if (root) text += "   >";
        drawText(text.c_str(),x+width-pad,y+.007f,.020f,selected ? INK : GRAY,2);
        y += SPACING;
    }
    const char* help = mode == Mode::Capture ?
        (row == EventKey ? ui::text("字母、数字或 F1–F12，可加 Ctrl、Shift 或 Alt。", "Letter, digit or F1–F12. Ctrl, Shift and Alt are optional.")
                         : ui::text("按 Ctrl、Shift 或 Alt 加主键，Esc 取消。", "Use Ctrl, Shift or Alt with a key. Esc cancels.")) :
        mode == Mode::Confirm ? ui::text("再次确认恢复默认设置，返回取消。", "Confirm to restore defaults. Go back to cancel.") : row == Light ? headlights::status() : HELP[row].get();
    drawText(message ? message : help,x+pad,y+.012f,.016f,message ? PINK : GRAY,0);
    drawRect(x+pad,y+.054f,width-2*pad,.001f,0xFFFFFF38);
    const char* footer = usingPad ?
        (root ? ui::text("↑ ↓ 选择    A / × 进入    B / ○ 关闭", "D-pad Select    A / × Open    B / ○ Close") :
                ui::text("方向键 选择 / 调整    A / × 确认    B / ○ 返回", "D-pad Navigate / Adjust    A / × Select    B / ○ Back")) :
        (root ? ui::text("↑ ↓ 选择    回车 进入    Esc / 退格 关闭", "↑ ↓ Select    Enter Open    Esc / Backspace Close") :
                ui::text("↑ ↓ 选择   ← → 调整   回车 确认   Esc / 退格 返回", "↑ ↓ Select   ← → Adjust   Enter Confirm   Esc / Backspace Back"));
    drawText(footer,x+pad,y+.070f,.016f,WHITE,0);
}
}
