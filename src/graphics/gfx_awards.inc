// One viewport-wide results layer, even when the players are split.
#include "fontman/hardcoded_font.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <vector>
namespace CoopAwards
{
// Render the engine's 2x message glyphs at the requested size.
static void small(const std::string &text, int x, int y, XTColor colour, int advance = 9)
{
    auto &font = GFX.Font2[3];
    if(!font.d.hasTexture())
        LoadHardcodedFont(font);
    for(char ch : text)
    {
        if(ch >= 33 && ch <= 126)
            XRender::renderTextureScaleEx(x, y, advance, (advance * 8 + 4) / 9, font, 0, (ch - 33) * 16,
                                         18, 16, 0.0, nullptr, 0, colour);
        x += advance;
    }
}

static int widthOf(const std::string &text, bool tiny = false)
{
    if(tiny)
        return int(text.size()) * 9;
    return SuperTextPixLen(int(text.size()), text.c_str(), 4);
}

static std::vector<std::string> wrap(const std::string &text, int width, bool tiny)
{
    std::istringstream input(text);
    std::vector<std::string> lines;
    std::string word, line;
    while(input >> word)
    {
        if(!line.empty() && widthOf(line + " " + word, tiny) > width)
        {
            lines.push_back(line);
            line.clear();
        }
        if(!line.empty())
            line += ' ';
        for(char ch : word)
        {
            if(!line.empty() && widthOf(line + ch, tiny) > width)
            {
                lines.push_back(line);
                line.clear();
            }
            line += ch;
        }
    }
    if(!line.empty())
        lines.push_back(line);
    return lines;
}

static std::string stat(int metric, int n)
{
    if(metric == Riding)
    {
        const int seconds = (n + 32) / 65;
        return std::to_string(seconds / 60) + (seconds % 60 < 10 ? ":0" : ":") +
               std::to_string(seconds % 60) + " Yoshi";
    }
    static const char *units[] = {" pts", " enemies", " coins", " deaths", " hits"};
    if(n == 1 && metric != PointsEarned)
    {
        static const char *one[] = {"", "enemy", "coin", "death", "hit"};
        return std::string("1 ") + one[metric];
    }
    return std::to_string(n) + units[metric];
}

void draw()
{
    const int w = XRender::TargetW, h = XRender::TargetH;
    double t = ticks;
#ifdef _WIN32
    if(g_levelClock.presenting)
        t += g_levelClock.alpha - 1.0;
#endif
    const auto clamp01 = [](double x){ return std::max(0.0, std::min(x, 1.0)); };
    const int dim = int(170 * clamp01((t - 28) / 22));
    XRender::renderRect(0, 0, w, h, XTColor(8, 8, 26, dim));
    if(t < 44 || numPlayers < 2 || numPlayers > 4)
        return;

    const int col = std::min(276, (w - 2 * XRender::TargetOverscanX - 20) / numPlayers);
    const int usable = std::max(32, col - 14);
    const bool tiny = usable < 196 || h < 410;
    std::vector<std::string> lines[5];
    int rows = 1;
    for(int i = 1; i <= numPlayers; ++i)
    {
        lines[i] = wrap(result[i].title, usable, tiny);
        rows = std::max(rows, int(lines[i].size()));
    }
    const int gap = std::max(11, std::min(24, (h - 141) / (rows + 10)));
    const int top = std::max(2, (h - (140 + (rows + 8) * gap)) / 2);
    const int nameY = top + gap + 20, titleY = nameY + 92;
    const int awardY = titleY + rows * gap + 4;
    const int statsY = awardY + 2 * gap;
    const int promptY = std::min(h - 22, statsY + 5 * gap + 6);
    const XTColor gold(255, 215, 91), white(255, 255, 255);
    const XTColor colours[] = {{255,255,255}, {255,103,103}, {114,238,137},
                               {255,153,213}, {113,185,255}, {134,241,192}};
    const char *names[] = {"", "Mario", "Luigi", "Peach", "Toad", "Link"};
    const char *labels[] = {"Enemies", "Coins", "Deaths", "Hits taken"};
    auto centred = [](const std::string &text, int cx, int y, XTColor colour, bool compact)
    {
        if(compact)
            small(text, cx - int(text.size()) * 9 / 2, y + 4, colour);
        else
            SuperPrintCenter(text, 4, cx, y, colour);
    };
    SuperPrintScreenCenter("LEVEL COMPLETE!", 3, top - int(14 * (1 - clamp01((t - 44) / 14))),
                           XTAlphaF(float(clamp01((t - 44) / 12))));
    for(int i = 1; i <= numPlayers; ++i)
    {
        const double age = t - 46 - (i - 1) * 10;
        if(age < 0)
            continue;
        const double u = clamp01(age / 23) - 1.0;
        const int dy = int(48 * u * u * (2.65 * u + 1.65)) - closing;
        const int x = (w - col * numPlayers) / 2 + (i - 1) * col + col / 2;
        const int c = Player[i].Character;
        if(c < 1 || c > 5)
            continue;
        std::string name = "P" + std::to_string(i) + " " + names[c];
        centred(name, x, nameY + dy, colours[c], widthOf(name) > usable);
        const int jump = int(12 * std::sin(3.14159265 * clamp01((age - 17) / 22)));
        DrawPlayerRaw(x - 12, nameY + 31 + dy - jump, c, 2, jump > 0 ? 4 : 1, 1);
        if(age < 12)
            continue;
        int y = titleY + dy + (rows - int(lines[i].size())) * gap / 2;
        for(const auto &line : lines[i])
        {
            centred(line, x, y, XTAlphaF(float(clamp01((age - 12) / 8))), tiny);
            y += gap;
        }
        if(age < 20)
            continue;
        const auto &r = result[i];
        const int m = r.award < 0 ? int(PointsEarned) : r.award;
        const double progress = clamp01((age - 20) / 29);
        auto count = [progress](int n){ return int(n * progress * (2 - progress) + 0.5); };
        const int amount = count(r.value[m]);
        std::string mainStat = stat(m, amount);
        centred(mainStat, x, awardY + dy, gold, tiny || widthOf(mainStat) > usable);
        const int span = std::min(usable, 204);
        const int size = std::min(14, std::min(gap - 1, std::max(10, span / 12)));
        for(int k = Enemies; k < Riding; ++k)
        {
            const int row = statsY + (k - Enemies) * gap + dy;
            const std::string number = std::to_string(count(r.value[k]));
            std::string label = labels[k - Enemies];
            const int digits = int(std::to_string(r.value[k]).size());
            if((int(label.size()) + digits + 1) * size > span)
                label = k == Hits ? "Hits" : k == Enemies ? "Foes" : label;
            const int step = std::min(size, span / (int(label.size()) + digits + 1));
            bool best = k == Hits ? !r.value[Hits] && !r.value[Deaths] : r.value[k] > 0;
            for(int j = 1; j <= numPlayers && best; ++j)
                if(k != Hits && result[j].value[k] > r.value[k])
                    best = false;
            small(label, x - span / 2, row, white, step);
            small(number, x + span / 2 - int(number.size()) * step, row, best ? gold : white, step);
        }
    }
    if(waiting && !closing && ticks >= 110 + 10 * (numPlayers - 1))
    {
        const char *prompt = "Press Jump or Start to continue";
        centred(prompt, w / 2, promptY, XTAlphaF(float(0.8 + 0.2 * std::cos(t / 13))), widthOf(prompt) > w - 24 || h < 410);
    }
    if(closing)
        XRender::renderRect(0, 0, w, h, XTColor(0, 0, 0, closing * 255 / 20));
}
}
