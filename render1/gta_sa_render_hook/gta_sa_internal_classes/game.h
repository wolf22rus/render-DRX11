#pragma once
#include <stdint.h>
class CGame
{
public:
    static void Process();
    static void Shutdown(); // 0x547D90, vstack 0xB72960 (v1.0 US)
    static uint32_t &TimeMillisecondsFromStart;
};
