// Display-only positions between two consecutive simulation ticks.
// Restore every location before the game loop processes sound or events.
namespace LevelMotion
{
struct Point
{
    double x, y;
    int type;
    Point(double x_ = 0, double y_ = 0, int type_ = -1) :
        x(x_), y(y_), type(type_) {}
};

struct Move
{
    double *x, *y;
    Point from, to;
};

static std::vector<Move> moves;
static std::vector<Point> players, npcs, effects, blocks, backgrounds, views;
static std::vector<Point> dimensions;
static bool ready = false;
static bool blend = false;
static bool extra = false;
static std::vector<Point> drawViews;
static bool pixelAligned = false;

template<class T>
static void capture(std::vector<Point>& history, int index, T& loc, int type)
{
    Point& p = history[index];
    if(blend && p.type == type && (p.x != loc.X || p.y != loc.Y) &&
       std::abs(p.x - loc.X) < 64 && std::abs(p.y - loc.Y) < 64)
        moves.push_back({&loc.X, &loc.Y, p, {loc.X, loc.Y, type}});
    p = {loc.X, loc.Y, type};
}

static void snapshot(bool smooth)
{
    moves.clear();
    const int first = l_screen->active_begin();
    const int end = l_screen->active_end();
    static int lastFirst = -1, lastEnd = -1, lastSection = -1;
    const int section = numPlayers ? Player[1].Section : -1;
    blend = smooth && ready && g_levelClock.continuous && lastFirst == first &&
            lastEnd == end && lastSection == section && !qScreen;
    lastFirst = first;
    lastEnd = end;
    lastSection = section;
    ready = smooth && !qScreen;
    views.resize(c_vScreenCount + 1);
    for(int i = first; i < end; ++i)
    {
        int z = l_screen->vScreen_refs[i];
        auto& view = vScreen[z];
        const Point& prev = views[z];
        if(std::abs(prev.x - view.X) >= 64 || std::abs(prev.y - view.Y) >= 64)
            blend = false;
        capture(views, z, view, section);
    }
    if(!blend)
        moves.clear();

    players.resize(numPlayers + 1);
    dimensions.resize(numPlayers + 1);
    for(int i = 1; i <= numPlayers; ++i)
    {
        auto& loc = Player[i].Location;
        // Express the previous pose in the current hitbox. A change of
        // stance alone must never move the feet or horizontal centre.
        players[i].x += (dimensions[i].x - loc.Width) * 0.5;
        players[i].y += dimensions[i].y - loc.Height;
        dimensions[i] = {loc.Width, loc.Height, 0};
        capture(players, i, loc, Player[i].Section * 16 + Player[i].Character);
    }
    if(!smooth)
        return;

    npcs.resize(numNPCs + 1);
    for(int i = 1; i <= numNPCs; ++i)
    {
        if(NPC[i].Active)
            capture(npcs, i, NPC[i].Location, NPC[i].Type);
        else
            npcs[i].type = -1;
    }
    effects.resize(numEffects + 1);
    for(int i = 1; i <= numEffects; ++i)
        capture(effects, i, Effect[i].Location, Effect[i].Type);

    blocks.resize(numBlock + 1);
    for(int i = 1; i <= numBlock; ++i)
        capture(blocks, i, Block[i].Location, Block[i].Type);
    backgrounds.resize(numBackground + 1);
    for(int i = 1; i <= numBackground; ++i)
        capture(backgrounds, i, Background[i].Location, Background[i].Type);
}

static void restore()
{
    for(const Move& m : moves)
    {
        *m.x = m.to.x;
        *m.y = m.to.y;
    }
    for(int i = 1; i <= numPlayers; ++i)
    {
        Player[i].Location.X = players[i].x;
        Player[i].Location.Y = players[i].y;
    }
    for(int i = l_screen->active_begin(); i < l_screen->active_end(); ++i)
    {
        int z = l_screen->vScreen_refs[i];
        vScreen[z].X = views[z].x;
        vScreen[z].Y = views[z].y;
    }
}

static void draw(double alpha)
{
    for(const Move& m : moves)
    {
        *m.x = m.from.x + (m.to.x - m.from.x) * alpha;
        *m.y = m.from.y + (m.to.y - m.from.y) * alpha;
    }

    if(g_config.pixel_camera || (g_levelClock.presenting && numPlayers == 1 && Player[1].Vine))
    {
        drawViews.resize(c_vScreenCount + 1);
        pixelAligned = true;
        const int first = l_screen->active_begin();
        const int end = l_screen->active_end();
        for(int i = first; i < end; ++i)
        {
            auto& view = vScreen[l_screen->vScreen_refs[i]];
            drawViews[l_screen->vScreen_refs[i]] = {view.X, view.Y, 0};
            const int cx = view.CameraAddX(), cy = view.CameraAddY();
            // Quantise the final player/camera difference once. Separate
            // rounding can make a tracked character vibrate by one pixel.
            if(end - first == 1)
            {
                for(int p = 1; p <= numPlayers; ++p)
                {
                    auto& loc = Player[p].Location;
                    loc.X = std::floor(loc.X + view.X + 0.5) - cx;
                    loc.Y = std::floor(loc.Y + view.Y + 0.5) - cy;
                }
            }
            view.X = cx;
            view.Y = cy;
        }
    }

    UpdateGraphicsDraw(false);
    pixelAligned = false;
    restore();
}

static void present(bool smooth)
{
    snapshot(smooth);
    if(!smooth)
    {
        draw(1.0);
        return;
    }
    // A normal tick contains one or two presentation deadlines.
    for(int i = 0; i < 2; ++i)
    {
        double alpha = g_levelClock.take(LevelClock::now());
        if(alpha < 0)
            break;
        LevelClock::wait(g_levelClock.next - LevelClock::frame);
        extra = (i != 0);
        g_levelClock.presenting = true;
        g_levelClock.alpha = blend ? alpha : 1.0;
        draw(alpha);
        g_levelClock.presenting = false;
    }
    extra = false;
}
}
