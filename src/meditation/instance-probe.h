#pragma once

constexpr Cell CREATE_ACTION = 0x80354D9FD1E3C19F;
constexpr Cell REMOVE_ACTION = 0x00F6E2618E1D85F7;
constexpr U ACTIONS[]{0x5B38252B, 0x57F5A7C7, 0x0649069F};

// 回调只同步三个句柄。移除任意一个就废弃整个会话，避免跨角色复用旧对象。
struct ActionSet {
    SRWLOCK lock = SRWLOCK_INIT;
    std::atomic<U> revision{};
    U ids[3]{};

    void snapshot(U (&out)[3], U& version) {
        AcquireSRWLockShared(&lock);
        std::copy_n(ids, 3, out);
        version = revision.load();
        ReleaseSRWLockShared(&lock);
    }

    void update(U slot, U handle) {
        AcquireSRWLockExclusive(&lock);
        if (slot < 3) {
            if (slot == 0) std::fill_n(ids, 3, 0u);
            ids[slot] = handle;
            ++revision;
        } else if (std::find(ids, ids + 3, handle) != ids + 3) {
            std::fill_n(ids, 3, 0u);
            ++revision;
        }
        ReleaseSRWLockExclusive(&lock);
    }
};
ActionSet actions;

void observeInstance(Cell id, const Cell* args, int count, const Cell* ret) {
    if (!args) return;
    if (id == REMOVE_ACTION && count == 1 && U(args[0])) {
        actions.update(3, U(args[0]));
    } else if (id == CREATE_ACTION && count == 11 && ret) {
        const auto slot = std::find(std::begin(ACTIONS), std::end(ACTIONS), U(args[0]));
        if (slot != std::end(ACTIONS)) actions.update(U(slot - ACTIONS), U(*ret));
    }
}

// 只复制当前进程中固定大小的候选字段。引用失效时放弃。
template<class T> bool copyField(Cell address, T& out) {
    if (address < 65536 || address > 0x00007FFFFFFFFFFFULL - sizeof(T)) return false;
    SIZE_T copied{};
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address),
                             &out, sizeof(T), &copied) && copied == sizeof(T);
}

struct Progress {
    U flags, result, completed, target, stage;
    float fraction;
    BYTE mainState, subState;
    bool operator==(const Progress&) const = default;
};

#include "quick-finish.h"
#include "instance-search.h"

struct InstanceProbe {
    InstanceSearch search{};
    QuickFinish quick{};
    U handles[3]{};
    Cell object{}, next{};
    U revision{};
    Progress last{};
    bool valid{}, failed{};

    bool complete() const {
        return handles[0] && handles[1] && handles[2] && handles[0] != handles[1] &&
            handles[1] != handles[2] && handles[0] != handles[2];
    }

    bool matches(Cell candidate) const {
        U ids[3]{};
        return candidate >= 65536 && candidate < 0x0000800000000000ULL && !(candidate & 7) &&
               copyField(candidate + HEADER_BYTES + 0x88, ids) && std::equal(std::begin(ids), std::end(ids), handles);
    }

    bool readProgress(Progress& p) const {
        Cell config{}, main{}, sub{};
        const Cell data = object + HEADER_BYTES;
        if (!matches(object) || !copyField(data + 8, config) ||
            !copyField(data + 0x1B8, main) || !copyField(data + 0x1C0, sub)) return false;
        return config >= 65536 && main >= 65536 && sub >= 65536 &&
            config < 0x800000000000ULL && main < 0x800000000000ULL && sub < 0x800000000000ULL &&
            copyField(config + HEADER_BYTES + 0x14, p.target) && copyField(data + 0x28, p.flags) &&
            copyField(data + 0x94, p.result) && copyField(data + 0xB0, p.completed) &&
            copyField(data + 0xB4, p.fraction) && copyField(data + 0x108, p.stage) &&
            copyField(main + HEADER_BYTES + 0x20, p.mainState) && copyField(sub + HEADER_BYTES + 0x20, p.subState) &&
            matches(object);
    }

    void poll(Cell now) {
        if (now < next) return;
        if (!object) {
            object = search.step(handles);
            if (!search.done) return;
            if (!object) {
                trace("session=%u no unique object", revision);
                failed = true;
                return;
            }
        }
        next = now + 100;
        Progress p{};
        U type{};
        if (!meditationType(object, type) || !readProgress(p)) {
            trace("session=%u invalid object", revision);
            failed = true;
            valid = false;
            return;
        }
        if (!valid || last.target != p.target || last.completed != p.completed)
            quick.stableSince = 0;
        quick.track(p, now);
        last = p;
        valid = true;
    }

    bool canFinish(Cell now) const {
        return valid && !failed && quick.available(now);
    }

    bool requestFinish(Cell now) {
        Progress current{};
        if (!canFinish(now) || !readProgress(current) || !(current == last) ||
            actions.revision.load() != revision) return false;
        return quick.request(object, current, now);
    }
};
InstanceProbe instance;
