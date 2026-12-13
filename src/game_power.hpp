#pragma once
#include <memory>

// A sleep/wake pair can both arrive during one event pump. Keep the wake
// even when the game never observed an iteration in the sleeping state.
struct PowerChange {
    bool sleeping = false;
    bool woke = false;
};
#ifdef __APPLE__
class PowerMonitor {
  public:
    virtual ~PowerMonitor() = default;
    virtual PowerChange poll() = 0;
};
std::unique_ptr<PowerMonitor> make_power_monitor();
#endif
