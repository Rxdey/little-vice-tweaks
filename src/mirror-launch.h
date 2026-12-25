#pragma once

namespace mirror {
constexpr U SALON_MODULE=0x08D17348;
inline std::atomic<U> launchKey{};
inline Cell invokedAt{};

inline bool salonHost() {
    constexpr Cell THREAD=0x9410969FAAADA3CB, HASH=0xA3D9B69F43D36D80;
    if (getGameVersion()!=1794606036 || !nativeExists(THREAD) || !nativeExists(HASH)) return false;
    nativeInit(THREAD);
    const auto thread=nativeCall();
    const U id=thread ? U(*thread) : 0;
    nativeInit(HASH);
    const auto script=nativeCall();
    return id && script && U(*script)==0x5B5EEFFE && runtime::hasModule(id,SALON_MODULE);
}
}
