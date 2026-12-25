#pragma once

namespace orderProbe {
using meditation::copyField;
constexpr Cell HEADER = sizeof(Cell);
constexpr Cell SPAN = HEADER + 0x380;
constexpr Cell CHUNK = meditation::CHUNK_BYTES;

struct Snapshot {
    U kind{}, request{}, flags{}, status{};
    float amount{}, fare{}, distance{}, x{}, y{};
    bool vehicle{};
    BYTE state{};
    bool operator==(const Snapshot&) const = default;
};

struct Search {
    meditation::InstanceSearch heap{};
    U space{}, hits{}, errors{};
    Cell cursor{};
    bool running{};
    U matches{};
    Cell candidate{};
};
Search search;
Cell object{};

bool typeOf(Cell address, U& index) {
    Cell header{}, program{}, table{};
    U module{};
    if (!copyField(address, header)) return false;
    const Cell record = header & 0x00FFFFFFFFFFFFFFULL;
    return record >= 65536 && record < meditation::MAX_ADDRESS && copyField(record + 0x50, program) &&
        program >= 65536 && program < meditation::MAX_ADDRESS && copyField(program + 0x10, module) &&
        module == 0x0E8E47D1 &&
        copyField(record + 0x1C, index) && copyField(program + 0x30, table) &&
        table + index * 0x88ULL == record;
}

bool read(Cell address, Snapshot& s) {
    const Cell data = address + HEADER;
    Cell machine{}, vehicle{};
    if (!copyField(data + 0xE8, machine) || machine >= meditation::MAX_ADDRESS ||
        !copyField(machine + HEADER + 0x20, s.state) ||
        !copyField(data + 0x1A8, s.kind) || !copyField(data + 0x1F8, vehicle) ||
        !copyField(data + 0x214, s.amount) || !copyField(data + 0x218, s.fare) ||
        !copyField(data + 0x21C, s.distance) || !copyField(data + 0x220, s.flags) ||
        !copyField(data + 0x250, s.x) || !copyField(data + 0x254, s.y) ||
        !copyField(data + 0x2E0, s.status) || !copyField(data + 0x330, s.request)) return false;
    s.vehicle = vehicle != 0;
    return s.kind <= 3 && (s.state <= 15 || s.state == 255) &&
        std::isfinite(s.x) && std::isfinite(s.y) && std::isfinite(s.amount) &&
        s.fare >= 0 && s.fare < 100000 && s.distance >= 0 && s.distance < 100000;
}

bool pointer(Cell value) {
    return value >= 65536 && value < meditation::MAX_ADDRESS && !(value & 7);
}

void inspect(Cell address, const Cell* words) {
    // 先在本地副本判断状态机、车型和计时器引用，避免逐地址读取游戏内存。
    const U kind = U(words[1 + 0x1A8 / 8]);
    if (kind > 2) return;
    if (!pointer(words[1 + 0xE8 / 8]) || !pointer(words[1 + 0x1C0 / 8]) ||
        !pointer(words[0] & 0x00FFFFFFFFFFFFFFULL)) return;
    U type{};
    Snapshot s{};
    // 上一轮实机对象 AC2 在接单后 req 已清零，空闲时也要能定位。
    if (!typeOf(address, type) || type != 0xAC2 || !read(address, s)) return;
    ++search.hits;
    ++search.matches;
    search.candidate = address;
}

void chunk(Cell now) {
    static Cell buffer[CHUNK / sizeof(Cell)]{};
    const auto range = search.heap.spaces[search.space];
    const Cell address = range.base + search.cursor;
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(reinterpret_cast<void*>(address), &info, sizeof info)) {
        trace(now, "order query failed error=%lu", GetLastError());
        search.running = false;
        return;
    }
    const Cell remaining = range.bytes - search.cursor;
    const Cell available = std::min(remaining, reinterpret_cast<Cell>(info.BaseAddress) + info.RegionSize - address);
    const Cell bytes = std::min(available, CHUNK);
    // 保留跨块对象的起始位置；单帧最多读取一个 512 KiB 分块。
    const Cell step = available > CHUNK ? CHUNK - SPAN + HEADER : available;
    if (info.State == MEM_COMMIT && !(info.Protect & PAGE_GUARD) &&
        (info.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE))) {
        if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), buffer, bytes, nullptr)) {
            for (Cell i = 0; i + SPAN <= bytes; i += HEADER)
                inspect(address + i, buffer + i / HEADER);
        } else if (++search.errors == 1) trace(now, "order read failed error=%lu", GetLastError());
    }
    search.cursor += step;
    if (search.cursor < range.bytes) return;
    search.cursor = 0;
    if (++search.space < std::size(search.heap.spaces)) return;
    search.running = false;
    trace(now, "order candidates=%u matches=%u errors=%u", search.hits, search.matches, search.errors);
    if (search.matches == 1 && !search.errors) object = search.candidate;
}

bool valid(Cell service, Snapshot& s) {
    U type{};
    return service && typeOf(service,type) && type == 0xAC2 && read(service,s);
}

bool locate(Cell now) {
    Snapshot s{};
    if (valid(object,s)) return true;
    object = 0;
    if (!search.running) {
        search = {};
        search.heap.begin();
        if (search.heap.done) return false;
        search.running = true;
        trace(now,"locating ride service");
    }
    chunk(now);
    return object != 0;
}
}
