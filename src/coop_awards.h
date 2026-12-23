#pragma once
#include <string>

namespace CoopAwards
{
enum Metric { PointsEarned, Enemies, CoinsTaken, Deaths, Hits, Riding, Count };
struct Result
{
    int value[Count] = {};
    int award = -1;
    std::string title;
    int buttons = 3;
};
extern Result result[5];
extern int owner, ticks, closing;
extern bool waiting, dismissed;
void reset();
void tick();
bool hold();
bool advance();
void draw();
void add(int slot, Metric metric, int amount = 1);

// Nested hits and pickups must restore the outer event's owner.
struct Credit
{
    int previous;
    explicit Credit(int slot) : previous(owner) { owner = slot; }
    ~Credit() { owner = previous; }
};
}
