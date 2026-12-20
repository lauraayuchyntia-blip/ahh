#pragma once
#include "core/core.h"
namespace hb {
struct Audio {
    bool init(const Pak& pak);
    void play(int ev);            // EV_* event
    void setRoll(float vol);      // 0..1 rolling loop volume
    void pause(bool p);
    void shutdown();
};
}
