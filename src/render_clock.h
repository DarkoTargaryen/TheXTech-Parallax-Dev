#pragma once
#include <chrono>
#include <thread>
#include <cstdint>

// All deadlines are absolute. Rendering late drops presentation slots,
// never simulation steps. Discard wall time spent suspended or loading.
struct LevelClock
{
    using Time = int64_t;
    static constexpr Time tick = Time(1000000000.0 / 64.1025);
    static constexpr Time frame = 1000000000 / 120;
    Time start = 0, next = 0;
    bool active = false;
    bool continuous = false;
    bool presenting = false;
    double alpha = 1.0;

    static Time now()
    {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    static void wait(Time deadline)
    {
        Time remaining = deadline - now();
        if(remaining > 1500000)
            std::this_thread::sleep_for(std::chrono::nanoseconds(remaining - 1000000));
        while(now() < deadline)
            std::this_thread::yield();
    }

    void begin(Time time)
    {
        continuous = start && time >= start && time - start < tick * 4;
        if(!continuous)
            start = next = time;
        active = true;
    }

    double take(Time time)
    {
        if(time >= next + frame)
            next += ((time - next) / frame) * frame;
        if(next < start)
            next += ((start - next + frame - 1) / frame) * frame;
        if(next >= start + tick)
            return -1;
        double fraction = double(next - start) / tick;
        next += frame;
        return fraction;
    }

    void finish()
    {
        active = false;
        start += tick;
        wait(start);
    }
};
