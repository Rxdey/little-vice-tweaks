#pragma once
#include <array>
#include <cmath>
#include "settings.h"

namespace headlights {
struct Zone { float distance, height, radius; };
struct Profile { int count; float nearPower, farPower; };
// 远处抬高光源并扩大半径，让相邻照明区域重叠。近处单独限亮，减少前景过曝。
constexpr Zone ZONES[]{
    {6, 2.6f, 8}, {9, 3, 9}, {12.6f, 3.5f, 11}, {17, 4, 13},
    {23, 5, 16}, {30, 6, 19}, {38, 7, 22}, {47, 8, 25},
    {57, 9, 28}, {69, 10, 31}, {81, 11, 34}, {95, 12, 37}
};
constexpr Profile PROFILES[]{
    // 每升一档多覆盖一个区域，保留最高档的光源布局和强度。
    {0,0,0}, {3,3,5}, {4,8,12}, {5,16,35}, {6,45,110}, {7,110,280},
    {8,125,480}, {9,135,700}, {10,150,1000}, {11,155,1400}, {12,165,1900}
};
static_assert(std::size(PROFILES) == settings::MAX_LIGHT_LEVEL + 1);

inline float powerAt(Profile profile, int index) {
    const float weight = (ZONES[index].distance - ZONES[0].distance) /
        (ZONES[profile.count - 1].distance - ZONES[0].distance);
    return std::lerp(profile.nearPower, profile.farPower, weight);
}
}
