// Included by sound.cpp on Windows. The game thread owns emitter positions.
// Mixer callbacks see only the atomic pan/level pair and their own DSP state.
#include "screen.h"
#include "sound/speaker_pan.h"
#include "sound/fx/fx_common.hpp"
#include <atomic>
#include <bitset>

namespace SpeakerMix
{
using namespace SpeakerPan;

static int channels = 0;
static int sampleBytes = 0;
static float lowPass = 0.f;
static ReadSampleCB readSample = nullptr;
static WriteSampleCB writeSample = nullptr;

struct Voice
{
    std::atomic<bool> used{false};
    std::atomic<unsigned> target{0};
    Mix_Music* stream = nullptr;
    int player = 0, npc = 0, npcType = 0;
    float x = 0, y = 0;
    bool spatial = false, impact = false;
    Gains gain{};
    float bass = 0;
};

// Extra slots cover long streamed SFX, which don't use chunk channels.
static Voice voices[maxSfxChannels + 32];

// Allow different players to trigger the same effect in the same tick
// without disabling the original per-effect cooldown.
static std::bitset<maxPlayers + 1> heard[numSounds + 1];

static bool anotherPlayer(int alias, int player)
{
    return player && heard[alias].any() && !heard[alias][player];
}

static void remember(int alias, int player)
{
    if(player)
        heard[alias].set(player);
}

static void configure(int count, int format, int rate)
{
    channels = 0;
    for(auto& h : heard)
        h.reset();
    for(auto& v : voices)
        v.used = false;
    if((count == 2 || count == 6) && rate > 0 &&
       initFormat(readSample, writeSample, sampleBytes, format))
    {
        channels = count;
        lowPass = 1.f - std::exp(-6.2831853f * 100.f / rate);
    }
}

static void position(Voice& v)
{
    if(v.player && v.player <= numPlayers)
    {
        const auto& loc = Player[v.player].Location;
        v.x = loc.X + loc.Width / 2;
        v.y = loc.Y + loc.Height / 2;
    }
    if(v.npc)
    {
        // Slots may be recycled. Freeze the last position on removal,
        // transformation or a discontinuous move.
        if(v.npc > numNPCs || !NPC[v.npc].Active || NPC[v.npc].Type != v.npcType)
            v.npc = 0;
        else
        {
            const auto& loc = NPC[v.npc].Location;
            float x = loc.X + loc.Width / 2, y = loc.Y + loc.Height / 2;
            if(std::fabs(x - v.x) > 96 || std::fabs(y - v.y) > 96)
                v.npc = 0;
            else
            {
                v.x = x;
                v.y = y;
            }
        }
    }

    float x = 0.f, level = v.spatial ? 0.f : 1.f;
    if(v.spatial && l_screen)
    {
        const Screen_t& screen = *l_screen;
        for(int i = screen.active_begin(); i < screen.active_end(); ++i)
        {
            const auto& view = vScreen[screen.vScreen_refs[i]];
            if(view.Width <= 0 || view.Height <= 0)
                continue;
            const float dx = 2 * (v.x + view.X) / view.Width - 1;
            const float dy = 2 * (v.y + view.Y) / view.Height - 1;
            const float volume = attenuation(dx, dy);
            if(volume > level)
            {
                level = volume;
                x = dx;
                if(screen.active_end() - screen.active_begin() > 1 && screen.W > 0)
                    x = 2 * (view.ScreenLeft + v.x + view.X) / screen.W - 1;
            }
        }
    }
    // A single atomic read gives the mixer a consistent position and volume.
    const unsigned p = unsigned((clamp(x, -2.f, 2.f) + 2.f) * 16384.f);
    v.target.store((p << 15) | unsigned(level * 32767.f));
}

static Gains targetFor(const Voice& v)
{
    const unsigned pair = v.target.load();
    const float level = float(pair & 32767u) / 32767.f;
    Gains g = pan(float(pair >> 15) / 16384.f - 2.f, level, channels);
    if(v.impact && channels == 6)
        g[Lfe] = level * 0.25f;
    return g;
}

static void mix(void* data, int len, Voice& v)
{
    auto* out = static_cast<uint8_t*>(data);
    const int frames = len / (sampleBytes * channels);
    if(frames <= 0)
        return;
    const Gains next = targetFor(v);
    Gains step{};
    for(int c = 0; c < channels; ++c)
        step[c] = (next[c] - v.gain[c]) / frames;

    for(int i = 0; i < frames; ++i)
    {
        // SDL expands ordinary mono/stereo assets into the front pair.
        const float mono = clamp((readSample(out, Left) + readSample(out, Right)) * 0.5f, -1.f, 1.f);
        if(v.impact)
            v.bass += lowPass * (mono - v.bass);
        for(int c = 0; c < channels; ++c)
        {
            const float value = (c == Lfe ? v.bass : mono) * v.gain[c];
            writeSample(&out, clamp(value, -1.f, 1.f));
            v.gain[c] += step[c];
        }
    }
    v.gain = next;
}

static void SDLCALL chunkFx(int, void* data, int len, void* arg)
{
    mix(data, len, *static_cast<Voice*>(arg));
}

static void SDLCALL streamFx(Mix_Music*, void* data, int len, void* arg)
{
    mix(data, len, *static_cast<Voice*>(arg));
}

static void SDLCALL done(int, void* arg)
{
    static_cast<Voice*>(arg)->used = false;
}

static void SDLCALL streamDone(Mix_Music*, void* arg)
{
    done(0, arg);
}

static void update()
{
    for(auto& h : heard)
        h.reset();
    for(auto& v : voices)
    {
        if(!v.used)
            continue;
        if(v.stream && !Mix_PlayingMusicStream(v.stream) && !Mix_PausedMusicStream(v.stream))
            Mix_UnregisterMusicEffect(v.stream, streamFx);
        else if(v.spatial)
            position(v);
    }
}

static int playerAt(const Location_t* loc)
{
    for(int i = 1; loc && i <= numPlayers; ++i)
        if(loc == &Player[i].Location)
            return i;
    return 0;
}

static void play(int alias, int loops, int volume, bool spatial = false,
                 float x = 0, float y = 0, const Location_t* loc = nullptr, int player = 0)
{
    const int vol = volume * g_config.audio_sfx_volume / 100;
    if(vol <= 0)
        return;
    auto it = sound.find(alias);
    if(it == sound.end() || (!it->second.chunk && !it->second.music && !it->second.isSilent))
        it = sound.find(getFallbackSfx(alias));
    if(it == sound.end())
        return;
    auto& s = it->second;
    if(!s.music && !s.chunk)
        return;

    int ch = s.channel;
    if(s.chunk)
    {
        // Install routing before playback so the attack goes to the correct
        // speaker even if an audio buffer is requested immediately.
        if(ch < 0 || (player && Mix_Playing(ch)))
        {
            ch = g_reservedChannels;
            while(ch < maxSfxChannels && Mix_Playing(ch))
                ++ch;
        }
        if(ch >= maxSfxChannels)
            return;
        Mix_HaltChannel(ch);
    }
    else
    {
        if(Mix_PlayingMusicStream(s.music))
            Mix_HaltMusicStream(s.music);
        for(auto& old : voices)
            if(old.used && old.stream == s.music)
                Mix_UnregisterMusicEffect(s.music, streamFx);
    }

    for(auto& v : voices)
    {
        if(v.used)
            continue;
        v.stream = s.chunk ? nullptr : s.music;
        v.spatial = spatial;
        v.player = player;
        v.npc = 0;
        v.x = x;
        v.y = y;
        if(loc && !player && numNPCs > 0)
        {
            // Validate by exact address. Never retain a caller's Location_t*.
            const auto first = reinterpret_cast<uintptr_t>(&NPC[1].Location);
            const auto addr = reinterpret_cast<uintptr_t>(loc);
            const auto offset = (addr - first) / sizeof(NPC_t);
            if(offset < uintptr_t(numNPCs) && loc == &NPC[1 + int(offset)].Location)
            {
                v.npc = 1 + int(offset);
                v.npcType = NPC[v.npc].Type;
            }
        }
        v.impact = channels == 6 && (alias == SFX_SMExplosion || alias == SFX_Smash);
        v.bass = 0;
        position(v);
        v.gain = targetFor(v);
        v.used = true;
        if(s.chunk)
        {
            if(!Mix_RegisterEffect(ch, chunkFx, done, &v))
                v.used = false;
            if(Mix_PlayChannelVol(ch, s.chunk, loops, vol) < 0 && v.used)
                Mix_UnregisterEffect(ch, chunkFx);
        }
        else
        {
            if(!Mix_RegisterMusicEffect(s.music, streamFx, streamDone, &v))
                v.used = false;
            Mix_VolumeMusicStream(s.music, vol);
            if(Mix_PlayMusicStream(s.music, loops) < 0 && v.used)
                Mix_UnregisterMusicEffect(s.music, streamFx);
        }
        return;
    }
}
}
