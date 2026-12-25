#pragma once

// ViceHook v0.20.0 src/patterns.cpp，Xbox 1.0.2.1。只读脚本堆的逻辑范围。
struct HeapRange { Cell base, bytes; };
constexpr Cell CHUNK_BYTES = 512 * 1024;
constexpr Cell ACTION_OFFSET = HEADER_BYTES + 0x88;
constexpr Cell MAX_ADDRESS = 0x0000800000000000ULL;

struct InstanceSearch {
    HeapRange spaces[2]{};
    Cell cursor{}, match{};
    U space{}, verified{}, failures{};
    bool started{}, done{};

    void begin() {
        started = true;
        const Cell image = reinterpret_cast<Cell>(getGameBase());
        if (getGameVersion() != 1794606036 || !image || image >= MAX_ADDRESS - 0xABCE200 ||
            !copyField(image + 0xABCE178, spaces[0].base) ||
            !copyField(image + 0xABCE1E8, spaces[1].base)) {
            trace("heap unavailable: version or globals");
            done = true;
            return;
        }
        spaces[0].bytes = 2 * 1024 * 1024;
        spaces[1].bytes = 16 * 1024 * 1024;
        for (const auto& r : spaces) {
            if (r.base < 65536 || r.base >= MAX_ADDRESS - r.bytes || (r.base & 7)) {
                trace("heap invalid range");
                done = true;
                return;
            }
        }
    }

    void consider(Cell address, const U* handles) {
        U ids[3]{}, type{};
        if (!copyField(address, ids) || !std::equal(ids, ids + 3, handles)) return;
        if (address < spaces[space].base + ACTION_OFFSET) return;
        const Cell obj = address - ACTION_OFFSET;
        if (!meditationType(obj, type)) return;
        if (obj != match) {
            ++verified;
            match = obj;
        }
    }

    void chunk(const U* handles) {
        static U words[CHUNK_BYTES / sizeof(U)];
        const auto& r = spaces[space];
        const Cell address = r.base + cursor;
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(reinterpret_cast<void*>(address), &info, sizeof(info))) {
            trace("heap query failed error=%u", U(GetLastError()));
            ++failures;
            cursor = r.bytes;
            return;
        }
        const Cell end = reinterpret_cast<Cell>(info.BaseAddress) + info.RegionSize;
        const Cell size = std::min({CHUNK_BYTES, r.bytes - cursor, end - address});
        cursor += size;
        if (info.State != MEM_COMMIT || (info.Protect & PAGE_GUARD) ||
            !(info.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE))) return;
        SIZE_T bytes{};
        if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), words, size, &bytes)
            || bytes != size) {
            ++failures;
            trace("heap read failed error=%u", U(GetLastError()));
            return;
        }
        // 首个句柄按八字节对齐。独立校验完整三元组，包含跨分块的情况。
        for (Cell i = 0; i < size / sizeof(U); i += 2) {
            if (words[i] == handles[0] && address + i * sizeof(U) + 12 <= r.base + r.bytes)
                consider(address + i * sizeof(U), handles);
        }
    }

    Cell step(const U* handles) {
        if (!started) begin();
        if (done) return 0;
        chunk(handles);
        if (cursor >= spaces[space].bytes) { ++space; cursor = 0; }
        if (space < std::size(spaces)) return 0;
        done = true;
        return verified == 1 && !failures ? match : 0;
    }
};
