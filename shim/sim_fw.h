// WAVE OS simulator - forced into every firmware source file.
// The device keeps its own clock (system time set from the CLOCK app); on a PC we must not touch the
// PC's clock, so the firmware sees PC time + an offset that the simulator stores.
#pragma once
#include <time.h>
#include <sys/time.h>
time_t simTime(time_t* t);
int simSetTimeOfDay(const struct timeval* tv, const void* tz);
#define time(x) simTime(x)
#define settimeofday(a, b) simSetTimeOfDay(a, b)
