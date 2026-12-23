// Included by game_main.cpp. Presentation randomness never advances game RNG.
#include <algorithm>
#include <random>
#include <vector>
namespace CoopAwards
{
Result result[5];
int owner, ticks, closing;
bool waiting, dismissed;

void reset()
{
    for(auto &r : result)
        r = Result{};
    ticks = closing = owner = 0;
    waiting = dismissed = false;
}

static bool eligible()
{
    return numPlayers >= 2 && numPlayers <= 4 && !GameMenu && !GameOutro &&
           !BattleMode && !g_ClonedPlayerMode && !SingleCoop && g_config.multiplayer_awards;
}

void add(int slot, Metric metric, int amount)
{
    if(slot > 0 && slot <= numPlayers && slot <= 4 && !ticks && eligible())
        result[slot].value[metric] += amount;
}

static std::string pick(int category)
{
    static const std::vector<const char*> pool[] = {
        {"Mother Is Mothering", "Main Character Energy", "Ate and Left No Crumbs",
         "Super Slay Bros.", "It's-a Me, the Moment", "Mushroom Kingdom Royalty",
         "Serving Superiority", "Bowser Is Shaking", "The Princess Is in THIS Castle"},
        {"Slay Queen", "Literally Slaying", "Certified Menace", "It's Giving Goomba Smashing",
         "Woke Up and Chose Violence", "Goomba Stomper", "Koopa, Bye", "Goombas Found Shaking"},
        {"Material Girl", "Securing the Bag", "It's Giving Mushroom Kingdom Money",
         "Rich Behaviour", "Capitalist Queen", "Princess Paycheck", "Mushroom Millionaire"},
        {"Flop Era", "Respawn Queen", "Diva Down", "It's Giving Game Over", "Gagged Since Spawn",
         "Mamma Mia, Again?", "1-Up Addict", "It's-a Me, Deceased", "Fifty Shades of Game Over",
         "Another Day, Another Pit", "The Pit Is Deep and Full of Terrors"},
        {"Untouched & Unbothered", "Flawless Behaviour", "Plot Armour", "Serving Immunity",
         "Can't Touch This", "Too Peachy to Perish", "Not Today, Bowser", "Flawless, Darling",
         "Invincible Behaviour", "Zero Hits, All Hits", "Star Power Without the Star"},
        {"Passenger Princess", "Born to Ride", "Uber Yoshi", "Riding in Style", "Carried Literally",
         "Yoshi, Take the Wheel", "Saddle Up, Diva", "Dino Diva", "It's Giving Chauffeur",
         "Yoshi's Favourite Bottom", "Mother of Yoshis"}
    };
    static int last[Count] = {};
    static std::mt19937 rng(std::random_device{}());
    int index;
    do
        index = std::uniform_int_distribution<int>(1, int(pool[category].size()))(rng);
    while(index == last[category]);
    last[category] = index;
    return pool[category][index - 1];
}

// At most four players. Maximise genuine awards first, then prefer clear leads.
struct Assignment
{
    int weight[5][Count] = {};
    int choice[5] = {}, best[5] = {}, high = -1;
    void search(int slot, int used, int total)
    {
        if(slot > numPlayers)
        {
            if(total > high)
            {
                high = total;
                std::copy(choice, choice + 5, best);
            }
            return;
        }
        for(int m = 0; m < Count; ++m)
        {
            if(weight[slot][m] && !(used & (1 << m)))
            {
                choice[slot] = m;
                search(slot + 1, used | (1 << m), total + weight[slot][m]);
            }
        }
        choice[slot] = -1;
        search(slot + 1, used, total);
    }
    void assign()
    {
        for(int i = 1; i <= numPlayers; ++i)
        {
            for(int m = 0; m < Count; ++m)
            {
                int v = result[i].value[m], other = 0;
                for(int j = 1; j <= numPlayers; ++j)
                    if(i != j)
                        other = std::max(other, result[j].value[m]);
                if(m == Hits)
                {
                    if(!v && !result[i].value[Deaths])
                        weight[i][m] = 1050;
                }
                else if(v > 0 && v >= other)
                    weight[i][m] = 1000 + int(100.0 * (v - other) / v);
            }
        }
        search(1, 0, 0);
        for(int i = 1; i <= numPlayers; ++i)
        {
            result[i].award = best[i];
            result[i].title = best[i] < 0 ? "Level Clear!" : pick(best[i]);
        }
    }
};

void tick()
{
    if(!ticks)
    {
        if(!eligible() || LevelMacro < LEVELMACRO_CARD_ROULETTE_EXIT ||
           LevelMacro > LEVELMACRO_GOAL_TAPE_EXIT || (LevelMacro == LEVELMACRO_CARD_ROULETTE_EXIT && LevelMacroWhich == -1))
            return;
        Assignment{}.assign();
    }
    if(ticks < 1000000)
        ++ticks;
    else
        ticks = 160;
}

bool hold()
{
    if(!ticks || dismissed)
        return false;
    waiting = true;
    return true;
}

bool advance()
{
    tick();
    if(closing)
    {
        if(++closing >= 20)
        {
            dismissed = true;
            waiting = false;
            return true;
        }
        return false;
    }
    for(int i = 1; i <= numPlayers && i <= 4; ++i)
    {
        auto &c = Player[i].Controls;
        int now = (c.Jump ? 1 : 0) | (c.Start ? 2 : 0);
        if(ticks > 110 + 10 * (numPlayers - 1) && (now & ~result[i].buttons))
            closing = 1;
        result[i].buttons = now;
    }
    return false;
}
}
