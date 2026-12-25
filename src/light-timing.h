#pragma once
#include <bit>
#include <cstdio>

namespace lightTiming {
constexpr Cell FRAME_COUNT = 0x030EFF3E882056A7, SPEED = 0x5ACC207E04945AEF;
struct Window {
    Cell start{}, last{}, longest{};
    U frame{}, samples{}, repeated{}, skipped{}, stopped{}, slow{};
    void record(Cell now, U id, float speed) {
        if (!samples) start = now;
        else {
            const U delta = id - frame;
            if (!delta) ++repeated;
            else if (delta > 1 && delta < 10000) skipped += delta - 1;
            if (now - last > longest) longest = now - last;
        }
        ++samples;
        if (speed < .3f) ++stopped;
        else if (speed < 5.f) ++slow;
        frame = id;
        last = now;
    }
};
inline Window batch;

// 仅记录脚本提交的节奏，无法直接测量渲染器最终显示的光照。
inline void sample(Cell first, Cell second, U hour, int level) {
    static bool supported = nativeExists(FRAME_COUNT) && nativeExists(SPEED);
    if (!supported) return;
    const Cell now = GetTickCount64();
    static Cell nextSpeed{};
    static float speed{};
    if (!batch.samples) {
        lightStage::cycles = 0;
        lightStage::submissions = 0;
    }
    if (!batch.samples || now >= nextSpeed) {
        nativeInit(SPEED);
        nativePush64(first);
        nativePush64(second);
        const auto* value = nativeCall();
        if (!value) { supported = false; logLine("[Headlights] Cannot read speed"); return; }
        speed = std::bit_cast<float>(U(*value));
        nextSpeed = now + 250;
    }
    nativeInit(FRAME_COUNT);
    const auto* value = nativeCall();
    if (!value) { supported = false; logLine("[Headlights] Cannot read frame counter"); return; }
    batch.record(now, U(*value), speed);
    if (now - batch.start < 10000) return;
    static U failures{};
    const U total = lightStage::rejected.load();
    char line[280]{};
    std::snprintf(line, sizeof line,
        "[Headlights] timing hour=%u level=%d updates=%u stopped=%u slow=%u skipped=%u repeated=%u maxGapMs=%llu stage=%u submitted=%u rejected=%u",
        hour, level, batch.samples, batch.stopped, batch.slow, batch.skipped, batch.repeated, batch.longest,
        lightStage::cycles.exchange(0), lightStage::submissions.exchange(0), total - failures);
    failures = total;
    logLine(line);
    batch = {};
}
}
