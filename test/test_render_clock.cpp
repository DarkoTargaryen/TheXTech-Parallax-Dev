// Standalone regression test: c++ -std=c++14 -pthread test/test_render_clock.cpp && ./a.out
#include "../src/render_clock.h"
#include <cassert>
#include <cmath>
#include <iostream>

int main()
{
    LevelClock clock;
    const auto epoch = LevelClock::Time(1000000000);
    int presents = 0;
    for(int tick = 0; tick < 6410; ++tick)
    {
        auto time = epoch + tick * LevelClock::tick;
        clock.begin(time);
        int draws = 0;
        for(double a = clock.take(time); a >= 0; a = clock.take(time))
        {
            assert(a >= 0 && a < 1);
            ++draws;
            ++presents;
            time = clock.next - LevelClock::frame;
        }
        assert(draws == 1 || draws == 2);
        // Advance the fixed simulation deadline without wall-clock waiting.
        clock.start += LevelClock::tick;
    }
    assert(std::abs(presents - 12000) <= 1);

    // Stalls drop outdated render deadlines and preserve the tick duration.
    LevelClock late;
    late.begin(epoch);
    assert(late.take(epoch) == 0);
    assert(late.take(epoch + LevelClock::tick * 2) < 0);
    late.start += LevelClock::tick;
    late.begin(epoch + LevelClock::tick * 10);
    assert(!late.continuous);
    assert(late.next == late.start);
    assert(late.take(late.start) == 0);

    // Exercise actual pacing and verify two seconds of normal-speed updates.
    LevelClock live;
    auto start = LevelClock::now();
    int frames = 0;
    for(int i = 0; i < 128; ++i)
    {
        live.begin(LevelClock::now());
        for(int j = 0; j < 2; ++j)
        {
            if(live.take(LevelClock::now()) < 0)
                break;
            LevelClock::wait(live.next - LevelClock::frame);
            ++frames;
        }
        live.finish();
    }
    auto elapsed = (LevelClock::now() - start) / 1000000000.0;
    std::cout << presents << " simulated presents; " << frames
              << " live presents, 128 simulation ticks in " << elapsed << " seconds\n";
    assert(elapsed >= 1.99 && elapsed < 2.15);
    assert(frames >= 220 && frames <= 241);
}
