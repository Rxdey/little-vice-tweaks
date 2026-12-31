#pragma once
#include <algorithm>
#include <cstdio>
#include <cwctype>
#include <optional>
#include <string>
#include <string_view>

namespace settings {
constexpr unsigned CTRL = 0x100, SHIFT = 0x200, ALT = 0x400;
constexpr int MIN_RIGHT = 90, MAX_RIGHT = 700, MIN_BOTTOM = 26, MAX_BOTTOM = 500;

constexpr int MAX_LIGHT_LEVEL = 10;
constexpr int MIN_CASE_INTERVAL = 50, MAX_CASE_INTERVAL = 1000, CASE_INTERVAL_STEP = 50;
constexpr int MIN_EVENT_COUNT = 3, MAX_EVENT_COUNT = 5;
constexpr int EVENT_RADIUS_TIERS = 3, MIN_EVENT_RADIUS = 1000, EVENT_RADIUS_STEP = 500;
constexpr int MAX_EVENT_RADIUS = MIN_EVENT_RADIUS + EVENT_RADIUS_STEP * (EVENT_RADIUS_TIERS - 1);
constexpr unsigned DEFAULT_EVENT_KEY = ALT | '6';
struct Options {
    bool english = true;
    int lightLevel = 0;
    bool enabled = true;
    bool rideEnabled = true;
    bool visitedOnly = false;
    bool salonEnabled = true;
    bool tagEnabled = true;
    bool caseLinkEnabled = true;
    int caseInterval = 100;
    int jewelryMode = 0; // 0 原版，1 单柜，2 同店填包
    bool eventNotify = true, eventManual = true;
    int eventCount = 3, eventRadius = 1000;
    unsigned eventKey = DEFAULT_EVENT_KEY;
    unsigned menu = CTRL | '8';
    char key[2] = "E";
    bool useY = false;
    int right = 180, bottom = 43;
};
inline Options current;
inline wchar_t file[MAX_PATH]{};

inline bool eventEnabled() { return current.eventNotify || current.eventManual; }
// 范围保存为 1、1.5、2 公里三档，其他值就近吸附。
inline int eventRadiusTier(int radius) {
    const int offset = std::clamp(radius, MIN_EVENT_RADIUS, MAX_EVENT_RADIUS) - MIN_EVENT_RADIUS;
    return std::clamp((offset + EVENT_RADIUS_STEP / 2) / EVENT_RADIUS_STEP, 0, EVENT_RADIUS_TIERS - 1);
}
inline int eventRadiusAt(int tier) {
    return MIN_EVENT_RADIUS + std::clamp(tier, 0, EVENT_RADIUS_TIERS - 1) * EVENT_RADIUS_STEP;
}

// 旧版只有一个实验总开关；新段缺失时按它迁移，true 或缺失都按默认开启。
inline std::optional<bool> readLegacyEventSetting() {
    wchar_t value[32]{};
    if (!GetPrivateProfileStringW(L"Experimental",L"RandomEventAlert",L"",value,32,file))
        return std::nullopt;
    if (!_wcsicmp(value,L"true") || !wcscmp(value,L"1")) return true;
    if (!_wcsicmp(value,L"false") || !wcscmp(value,L"0")) return false;
    logLine("[LittleViceTweaks] Invalid RandomEventAlert, disabled");
    return false;
}

inline bool primary(unsigned key) {
    return (key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9') ||
           (key >= VK_F1 && key <= VK_F12);
}

inline bool valid(unsigned combo) {
    return combo < 0x800 && (combo & 0x700) && primary(combo & 255) &&
           combo != (ALT | VK_F4);
}

// 随机事件检索键允许不带修饰符的单键。
inline bool validEventKey(unsigned combo) {
    return combo < 0x800 && primary(combo & 255) && combo != (ALT | VK_F4);
}

inline std::string label(unsigned combo) {
    std::string result;
    if (combo & CTRL) result += "Ctrl+";
    if (combo & SHIFT) result += "Shift+";
    if (combo & ALT) result += "Alt+";
    const unsigned k = combo & 255;
    if (k >= VK_F1) return result + "F" + std::to_string(k - VK_F1 + 1);
    return result + char(k);
}

inline unsigned parse(std::wstring_view text, bool allowPlain = false) {
    unsigned flags{};
    for (;;) {
        const auto end = text.find(L'+');
        if (end == text.npos) break;
        const auto part = text.substr(0, end);
        const unsigned bit = part == L"CTRL" ? CTRL : part == L"ALT" ? ALT : part == L"SHIFT" ? SHIFT : 0;
        if (!bit || flags & bit) return 0;
        flags |= bit;
        text.remove_prefix(end + 1);
    }
    unsigned code{};
    if (text.size() == 1 && text[0] < 128) code = text[0];
    else if (text.size() >= 2 && text.size() <= 3 && text[0] == L'F') {
        unsigned n{};
        for (auto c : text.substr(1)) {
            if (c < L'0' || c > L'9') return 0;
            n = n * 10 + unsigned(c - L'0');
        }
        if (n && n <= 12) code = VK_F1 + n - 1;
    }
    const unsigned combo = flags | code;
    return (allowPlain ? validEventKey(combo) : valid(combo)) ? combo : 0;
}

// 写入同目录临时文件，替换成功后才更新内存设置。
inline bool save(const Options& o) {
    if (!file[0]) return false;
    const std::wstring temp = std::wstring(file) + L".tmp";
    char data[1280]{};
    const int n = std::snprintf(data, sizeof data,
        "[General]\r\nMenu=%s\r\nLanguage=%s\r\n\r\n[Meditation]\r\nEnabled=%d\r\n"
        "HoldKey=%s\r\nPad=%s\r\nRight=%d\r\nBottom=%d\r\n\r\n[Headlights]\r\nLevel=%d\r\n"
        "\r\n[RydeMe]\r\nEnabled=%d\r\n\r\n[Salon]\r\nEnabled=%d\r\nVisitedOnly=%d\r\n"
        "\r\n[TagLink]\r\nEnabled=%d\r\n\r\n[CaseLink]\r\nEnabled=%d\r\nInterval=%d\r\n"
        "\r\n[Jewelry]\r\nMode=%d\r\n\r\n[RandomEvent]\r\nNotify=%d\r\nManual=%d\r\nCount=%d\r\nRadius=%d\r\nKey=%s\r\n",
        label(o.menu).c_str(), o.english ? "en" : "zh", int(o.enabled), o.key,
        o.useY ? "Y" : "X", o.right, o.bottom, o.lightLevel, int(o.rideEnabled), int(o.salonEnabled),
        int(o.visitedOnly), int(o.tagEnabled), int(o.caseLinkEnabled), o.caseInterval, o.jewelryMode,
        int(o.eventNotify), int(o.eventManual), o.eventCount, o.eventRadius, label(o.eventKey).c_str());
    if (n <= 0 || n >= int(sizeof data)) return false;
    HANDLE handle = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return false;
    DWORD written{};
    const bool ok = WriteFile(handle, data, DWORD(n), &written, nullptr) && written == DWORD(n) && FlushFileBuffers(handle);
    const bool closed = CloseHandle(handle) != FALSE;
    return ok && closed && MoveFileExW(temp.c_str(), file, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

inline std::wstring read(const wchar_t* section, const wchar_t* key, const wchar_t* fallback) {
    wchar_t text[64]{};
    GetPrivateProfileStringW(section, key, fallback, text, 64, file);
    std::wstring value;
    for (auto c : text) {
        if (!c) break;
        if (c != L' ') value += wchar_t(towupper(c));
    }
    return value;
}

inline bool readEnglish() {
    const auto language = read(L"General", L"Language", L"en");
    if (language == L"ZH") return false;
    if (language != L"EN") logLine("[LittleViceTweaks] Invalid Language, using en");
    return true;
}

// 所有模组自有数据统一放在 ASI 同级的 LittleViceTweaks 目录。
inline std::wstring dataDirectory;

inline bool ensureDirectory(const std::wstring& folder) {
    if (CreateDirectoryW(folder.c_str(),nullptr)) return true;
    const DWORD error=GetLastError();
    if (error==ERROR_ALREADY_EXISTS) {
        const DWORD attr=GetFileAttributesW(folder.c_str());
        if (attr!=INVALID_FILE_ATTRIBUTES && (attr&FILE_ATTRIBUTE_DIRECTORY)) return true;
    }
    char message[96]{};
    std::snprintf(message,sizeof message,"[LittleViceTweaks] Data directory unavailable error=%lu",error);
    logLine(message);
    return false;
}

inline bool loadFrom(const std::wstring& parent) {
    dataDirectory.clear();
    file[0]=0;
    const auto folder=parent+L"\\LittleViceTweaks";
    const auto path=folder+L"\\settings.ini";
    if (path.size()+4>=MAX_PATH || !ensureDirectory(folder)) return false;
    dataDirectory=folder;
    wcscpy_s(file,path.c_str());
    if (GetFileAttributesW(file) == INVALID_FILE_ATTRIBUTES)
        return GetLastError() == ERROR_FILE_NOT_FOUND && save(current);

    current.english = readEnglish();
    current.salonEnabled = GetPrivateProfileIntW(L"Salon", L"Enabled", 1, file) != 0;
    current.visitedOnly = GetPrivateProfileIntW(L"Salon", L"VisitedOnly", 0, file) == 1;
    current.tagEnabled = GetPrivateProfileIntW(L"TagLink", L"Enabled", 1, file) != 0;
    current.caseLinkEnabled = GetPrivateProfileIntW(L"CaseLink", L"Enabled", 1, file) != 0;
    current.caseInterval = std::clamp(int(GetPrivateProfileIntW(L"CaseLink", L"Interval", 100, file)),
        MIN_CASE_INTERVAL, MAX_CASE_INTERVAL);
    const auto pickup = GetPrivateProfileIntW(L"Jewelry", L"Mode", 0, file);
    current.jewelryMode = pickup <= 2 ? int(pickup) : 0;
    if (pickup > 2) logLine("[Jewelry] Invalid mode, disabled");
    const auto level = GetPrivateProfileIntW(L"Headlights", L"Level", 0, file);
    current.lightLevel = level <= MAX_LIGHT_LEVEL ? int(level) : 0;
    if (level > MAX_LIGHT_LEVEL) logLine("[Headlights] Invalid Level, disabled");
    const auto menu = parse(read(L"General", L"Menu", L"Ctrl+8"));
    if (menu) current.menu = menu;
    else logLine("[LittleViceTweaks] Invalid Menu shortcut, using Ctrl+8");
    const bool legacyEvent = readLegacyEventSetting().value_or(true);
    current.eventNotify = GetPrivateProfileIntW(L"RandomEvent", L"Notify", legacyEvent ? 1 : 0, file) != 0;
    current.eventManual = GetPrivateProfileIntW(L"RandomEvent", L"Manual", legacyEvent ? 1 : 0, file) != 0;
    const auto eventCount = int(GetPrivateProfileIntW(L"RandomEvent", L"Count", 3, file));
    if (eventCount < MIN_EVENT_COUNT || eventCount > MAX_EVENT_COUNT)
        logLine("[RandomEvent] Invalid Count, using 3");
    current.eventCount = eventCount >= MIN_EVENT_COUNT && eventCount <= MAX_EVENT_COUNT ? eventCount : 3;
    const auto eventRadius = int(GetPrivateProfileIntW(L"RandomEvent", L"Radius", MIN_EVENT_RADIUS, file));
    if (eventRadius < MIN_EVENT_RADIUS || eventRadius > MAX_EVENT_RADIUS)
        logLine("[RandomEvent] Invalid Radius, using nearest range");
    current.eventRadius = eventRadiusAt(eventRadiusTier(eventRadius));
    auto eventKey = parse(read(L"RandomEvent", L"Key", L"Alt+6"), true);
    if (!eventKey) {
        logLine("[LittleViceTweaks] Invalid RandomEvent shortcut, using Alt+6");
        eventKey = DEFAULT_EVENT_KEY;
    }
    if (eventKey == current.menu || eventKey == (ALT | '4') || eventKey == (ALT | '5')) {
        logLine("[LittleViceTweaks] Conflicting RandomEvent shortcut, using Alt+6");
        eventKey = DEFAULT_EVENT_KEY;
        if (eventKey == current.menu) {
            logLine("[LittleViceTweaks] Default RandomEvent shortcut conflicts with Menu; disabled");
            eventKey = 0;
        }
    }
    current.eventKey = eventKey;
    const auto key = read(L"Meditation", L"HoldKey", L"E");
    if (key.size() == 1 && key[0] >= 'A' && key[0] <= 'Z') current.key[0] = char(key[0]);
    else logLine("[LittleViceTweaks] Invalid HoldKey, using E");
    current.enabled = GetPrivateProfileIntW(L"Meditation", L"Enabled", 1, file) != 0;
    current.rideEnabled = GetPrivateProfileIntW(L"RydeMe", L"Enabled", 1, file) != 0;
    current.useY = read(L"Meditation", L"Pad", L"X") == L"Y";
    current.right = std::clamp(int(GetPrivateProfileIntW(L"Meditation", L"Right", 180, file)), MIN_RIGHT, MAX_RIGHT);
    current.bottom = std::clamp(int(GetPrivateProfileIntW(L"Meditation", L"Bottom", 43, file)), MIN_BOTTOM, MAX_BOTTOM);
    return true;
}

inline bool load(HMODULE module) {
    wchar_t path[MAX_PATH]{};
    const DWORD length=GetModuleFileNameW(module,path,MAX_PATH);
    if (!length || length>=MAX_PATH) return false;
    const auto slash=std::wcsrchr(path,L'\\');
    return slash && loadFrom(std::wstring(path,size_t(slash-path)));
}
}
