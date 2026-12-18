// Optional camera-relative positioning. Channel order follows SDL2.
#pragma once
#include <array>
#include <cmath>

namespace SpeakerPan
{
using Gains = std::array<float, 6>;
enum Channel { Left, Right, Centre, Lfe, SurroundLeft, SurroundRight };

inline float clamp(float x, float lo, float hi)
{
    return x < lo ? lo : (x > hi ? hi : x);
}

// x = -1 at the left edge, 0 at centre and 1 at the right edge.
// Crossfade to the surround over the next quarter screen on either side.
inline Gains pan(float x, float level, int channels)
{
    Gains g{};
    int a = Left, b = Right;
    float t = (x + 1.f) * 0.5f;
    if(channels == 6)
    {
        const int side = x < 0 ? Left : Right;
        if(std::fabs(x) <= 1.f)
        {
            a = Centre;
            b = side;
            t = std::fabs(x);
        }
        else
        {
            a = side;
            b = x < 0 ? SurroundLeft : SurroundRight;
            t = (std::fabs(x) - 1.f) * 2.f;
        }
    }
    t = clamp(t, 0.f, 1.f);
    g[a] = t == 1.f ? 0.f : level * std::cos(t * 1.570796327f);
    g[b] = level * std::sin(t * 1.570796327f);
    return g;
}

inline float attenuation(float x, float y)
{
    const float dx = clamp(std::fabs(x) - 1.f, 0.f, 100.f);
    const float dy = clamp(std::fabs(y) - 1.f, 0.f, 100.f);
    return 1.f / (1.f + 4.f * (dx * dx + dy * dy));
}
}
