#pragma once

// 对象类型校验依据 ViceHook v0.20.0 src/flow.cpp 的 typeOf 和 typeRecord。
// 脚本字段相对数据区，GC 类型指针占首个单元。只接受当前版本的冥想模块。
constexpr Cell HEADER_BYTES = sizeof(Cell);
constexpr U MEDITATION_MODULE = 0x3B13D5CD;
constexpr U FINISH_BIT = 1u << 14;

bool meditationType(Cell object, U& index) {
    Cell header{}, program{}, table{};
    U module{};
    if (!copyField(object, header)) return false;
    const Cell record = header & 0x00FFFFFFFFFFFFFFULL;
    return record >= 65536 && record < 0x800000000000ULL &&
           copyField(record + 0x50, program) && program >= 65536 && program < 0x800000000000ULL &&
           copyField(program + 0x10, module) && module == MEDITATION_MODULE &&
           copyField(record + 0x1C, index) && index < 116 &&
           copyField(program + 0x30, table) && table >= 65536 && table < 0x800000000000ULL &&
           table + index * 0x88ULL == record;
}

struct QuickFinish {
    bool sent{};
    Cell stableSince{};

    bool eligible(const Progress& p) const {
        return !sent && p.target > 0 && p.target <= 100 && p.completed < p.target &&
            p.mainState == 2 && p.subState == 0 && p.result == 0 &&
            !(p.flags & (FINISH_BIT | (1u << 19))) &&
            p.fraction == float(p.completed) / float(p.target);
    }

    void track(const Progress& p, Cell now) {
        if (!eligible(p)) stableSince = 0;
        else if (!stableSince) stableSince = now;
    }

    bool available(Cell now) const {
        return !sent && stableSince && now >= stableSince + 150;
    }

    // 仅脚本纤程内由用户主动请求。若此帧标志位已有变化就放弃，绝不覆盖新状态。
    bool request(Cell object, const Progress& current, Cell now) {
        U type{};
        if (!available(now) || !eligible(current) || !meditationType(object, type)) return false;
        auto* flagAddress = reinterpret_cast<volatile LONG*>(object + HEADER_BYTES + 0x28);
        __try {
            const LONG old = InterlockedCompareExchange(flagAddress, LONG(current.flags | FINISH_BIT), LONG(current.flags));
            sent = U(old) == current.flags;
            return sent;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            trace("quick finish access failed code=%08X", U(GetExceptionCode()));
            return false;
        }
    }
};
