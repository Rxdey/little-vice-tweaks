#pragma once
#include "headlights.h"
#include "menu-input.h"

namespace menu {
enum Row { Meditation, Enabled, Lighting, Light, Ride, RideEnabled, Salon, SalonList, SalonMode, Tag, TagEnabled, CaseLink, CaseLinkEnabled, CaseInterval, Jewelry, JewelryMode, RandomEvent, EventNotify, EventManual, EventCount, EventRadius, EventKey, General, MenuKey, Language, Reset, Count };
inline Row row = Meditation;
inline bool expanded[Count]{};
constexpr Row group(Row item) {
    return item < Lighting ? Meditation : item < Ride ? Lighting : item < Salon ? Ride :
        item < Tag ? Salon : item < CaseLink ? Tag : item < Jewelry ? CaseLink : item < RandomEvent ? Jewelry :
        item < General ? RandomEvent : General;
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
constexpr ui::Label GROUP_HELP{"确认展开或收起，收起后功能保持原设置。", "Confirm to expand or collapse this group."};
constexpr ui::Label HELP[]{
    GROUP_HELP,
    {"关闭后不再查找冥想对象，也不会显示长按完成提示。", "Turn off to disable both the meditation lookup and the hold-to-finish prompt."},
    GROUP_HELP,
    {"左右切换补光档位。", "Use left or right to adjust lighting."},
    GROUP_HELP,
    {"设置目的地后，长按 T 或手柄 Y 一秒叫车。", "Set a waypoint, then hold T or Y for 1 second."},
    GROUP_HELP,
    {"关闭后在家庭镜子中不注入沙龙列表，恢复原版镜子（可能避免卡顿）。", "Turn off to restore the vanilla home mirror without the salon list (may avoid the pause)."},
    {"访问模式下，到店打开服务菜单即可解锁。", "Visit a salon and open its menu to unlock it."},
    GROUP_HELP,
    {"开启后，用望远镜标记据点敌人会联动标记或取消同据点敌人。", "Tag or untag an outpost enemy to tag or untag the whole outpost."},
    {"未检测到的展柜实体可能被遗漏，可手动击碎。", "Undetected cases may be skipped. Smash them manually."},
    {"关闭后，击碎展柜只会影响该展柜本身。", "Turn off to break only the case you smash."},
    {"左右调整联动时相邻两个展柜的击碎间隔，范围 50–1000 毫秒。", "Use left or right to set the delay between linked cases, 50–1000 ms."},
    {"展开设置珠宝拾取模式。", "Choose a jewelry pickup mode."},
    {"左右切换原版、单柜或同店已碎展柜填包。", "Choose vanilla, one case or fill a bag in this shop."},
    GROUP_HELP,
    {"游戏判定随机事件发生时弹出通知和约 6 秒横幅，显示距离和相对角色朝向的方向。", "Show a notification and a 6-second banner with distance and direction when the game reports a random event."},
    {"按快捷键显示范围内最近的候选事件标记，持续 3 分钟，再次按下清除。", "Press its shortcut to pin the nearest candidates in range for 3 minutes; press again to clear."},
    {"左右调整主动检索显示的候选数量，范围 3–5。", "Use left or right to set how many candidates manual search shows, 3–5."},
    {"左右切换主动检索的检索范围：1、1.5 或 2 公里。", "Use left or right to set the manual search range: 1, 1.5 or 2 km."},
    {"按回车录入主动检索的快捷键，支持单键或带 Ctrl、Shift、Alt 的组合键。", "Press Enter to change the manual search shortcut; single keys or Ctrl, Shift, Alt combos are accepted."},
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
               (row == Enabled || row == RideEnabled || row == Light || row == SalonList || row == SalonMode || row == TagEnabled || row == CaseLinkEnabled || row == CaseInterval || row == JewelryMode || row == EventNotify || row == EventManual || row == EventCount || row == EventRadius || row == Language))) {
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
    const float spacing = std::min(.046f,.798f / rows);
    const float height = .178f + spacing * rows;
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
        if (selected) drawRect(x+pad*.45f,y,width-pad*.9f,spacing-.003f,WHITE);
        const std::string name = std::string(header ? (expanded[i] ? "−  " : "+  ") : "    ") + NAMES[i].get();
        drawText(name.c_str(),x+pad,y+.007f,.020f,selected ? INK : header ? PINK : WHITE,0);
        const auto text = selected && mode == Mode::Capture ? ui::text("等待按键", "Press a key") :
            selected && mode == Mode::Confirm ? ui::text("再次回车确认", "Confirm again") : value(Row(i));
        drawText(text.c_str(),x+width-pad,y+.007f,.020f,selected ? INK : GRAY,2);
        y += spacing;
    }
    const char* help = mode == Mode::Capture ?
        (row == EventKey ? ui::text("按下字母、数字或 F1 至 F12，可加 Ctrl、Shift 或 Alt，Esc 取消。", "Press a letter, digit or F1–F12, optionally with Ctrl, Shift or Alt. Esc cancels.")
                         : ui::text("按 Ctrl、Shift 或 Alt 加主键，Esc 取消。", "Use Ctrl, Shift or Alt with a key. Esc cancels.")) :
        mode == Mode::Confirm ? ui::text("按回车恢复全部默认设置，Esc 取消。", "Confirm to reset all settings. Esc cancels.") : row == Light ? headlights::status() : HELP[row].get();
    drawText(message ? message : help,x+pad,y+.012f,.016f,message ? PINK : GRAY,0);
    drawRect(x+pad,y+.054f,width-2*pad,.001f,0xFFFFFF38);
    const char* footer = usingPad ? ui::text("方向键  选择 / 调整    A / ×  确认    B / ○  返回", "D-pad  Navigate / Adjust    A / ×  Select    B / ○  Back") :
        ui::text("↑ ↓ 选择   ← → 调整   回车 确认   Esc / 退格 返回", "↑ ↓ Select   ← → Adjust   Enter Confirm   Esc / Backspace Back");
    drawText(footer,x+pad,y+.070f,.016f,WHITE,0);
}
}
