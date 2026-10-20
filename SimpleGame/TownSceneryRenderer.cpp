#include "TownSceneryRenderer.h"
#include <cmath>

namespace prototype
{
    namespace
    {
        Color Paint(TownRgb rgb)
        {
            return Ink(rgb.r, rgb.g, rgb.b);
        }
    }

    TownSceneryRenderer::TownSceneryRenderer(SceneCanvas& canvas, float zoom, float time)
        : canvas(canvas), zoom(zoom), time(time)
    {
    }

    Vec2 TownSceneryRenderer::Point(Vec2 p, float x, float y, float height) const
    {
        return {p.x + (x - y) * TileHalfWidth * zoom,
                p.y + ((x + y) * TileHalfHeight - height) * zoom};
    }

    void TownSceneryRenderer::Draw(const SceneryActor& actor, Vec2 origin)
    {
        switch (actor.kind)
        {
        case SceneryKind::Fence:
            Fence(actor, origin);
            break;
        case SceneryKind::Gate:
            Gate(actor, origin);
            break;
        case SceneryKind::TownLandmark:
            Landmark(actor.town, origin);
            break;
        case SceneryKind::TownDetail:
            Detail(actor, origin);
            break;
        default:
            break;
        }
    }

    void TownSceneryRenderer::Fence(const SceneryActor& actor, Vec2 p)
    {
        const auto& theme = GetTownTheme(actor.town);
        const auto color = Paint(theme.boundary);
        auto segment = [&](bool alongX)
        {
            const auto edge = Point(p, alongX ? 0 : (actor.position.x < 1 ? .5f : -.5f),
                                    alongX ? (actor.position.y < 1 ? .5f : -.5f) : 0);
            const auto a = Point(edge, alongX ? -.5f : 0, alongX ? 0 : -.5f);
            const auto b = Point(edge, alongX ? .5f : 0, alongX ? 0 : .5f);
            const Vec2 at{a.x, a.y - 16 * zoom}, bt{b.x, b.y - 16 * zoom};
            if (theme.border == BorderStyle::Stone)
            {
                canvas.Quad(a, b, bt, at, color);
                canvas.Line(at, bt, 3 * zoom, Dim(color, 1.18f));
                canvas.Line({(a.x + b.x) * .5f, (a.y + b.y) * .5f}, {edge.x, edge.y - 16 * zoom},
                            zoom, Dim(color, .62f));
            }
            else
            {
                canvas.Line(a, at, 3 * zoom, color);
                canvas.Line(b, bt, 3 * zoom, color);
                if (theme.border == BorderStyle::Rope)
                {
                    const Vec2 middle{edge.x, edge.y - 7 * zoom};
                    canvas.Line({at.x, at.y + 4 * zoom}, middle, zoom, Paint(theme.accent));
                    canvas.Line(middle, {bt.x, bt.y + 4 * zoom}, zoom, Paint(theme.accent));
                }
                else
                {
                    for (float height : {6.f, 12.f})
                        canvas.Line({a.x, a.y - height * zoom}, {b.x, b.y - height * zoom},
                                    2 * zoom, Dim(color, .86f));
                }
            }
        };
        if (actor.position.y < 1 || actor.position.y >= ChunkSize - 1)
            segment(true);
        if (actor.position.x < 1 || actor.position.x >= ChunkSize - 1)
            segment(false);
    }

    void TownSceneryRenderer::Gate(const SceneryActor& actor, Vec2 p)
    {
        const auto& theme = GetTownTheme(actor.town);
        const bool alongX = actor.record < 2;
        p = Point(p,
                  actor.record == 2   ? .5f
                  : actor.record == 3 ? -.5f
                                      : 0,
                  actor.record == 0   ? .5f
                  : actor.record == 1 ? -.5f
                                      : 0);
        const auto a = Point(p, alongX ? -1.15f : 0, alongX ? 0 : -1.15f);
        const auto b = Point(p, alongX ? 1.15f : 0, alongX ? 0 : 1.15f);
        const Vec2 at{a.x, a.y - 52 * zoom}, bt{b.x, b.y - 52 * zoom};
        const auto material = Paint(theme.boundary);
        canvas.Line(a, at, 6 * zoom, material);
        canvas.Line(b, bt, 6 * zoom, Dim(material, .78f));
        canvas.Line(at, bt, 4 * zoom, material);
        canvas.Line({at.x, at.y - 2 * zoom}, {bt.x, bt.y - 2 * zoom}, zoom, Dim(material, 1.25f));
        canvas.Quad({bt.x + 3 * zoom, bt.y + 4 * zoom}, {bt.x + 15 * zoom, bt.y + 4 * zoom},
                    {bt.x + 13 * zoom, bt.y + 25 * zoom}, {bt.x + 3 * zoom, bt.y + 22 * zoom},
                    Paint(theme.accent));
        canvas.Line({bt.x + 7 * zoom, bt.y + 8 * zoom}, {bt.x + 7 * zoom, bt.y + 19 * zoom}, zoom,
                    Dim(material, .6f));
    }

    void TownSceneryRenderer::Landmark(int town, Vec2 p)
    {
        const auto& theme = GetTownTheme(town);
        const auto stone = Paint(theme.boundary), accent = Paint(theme.accent);
        const auto wall = Paint(theme.wall), roof = Paint(theme.roof);
        const float s = zoom;
        canvas.Oval(p, 24 * s, 10 * s, Ink(7, 15, 14, .28f));
        switch (town)
        {
        case 1: // Dry mill: a tapered tower and four turning sails.
        {
            canvas.Quad(Point(p, -.4f, .35f), Point(p, .4f, .35f), Point(p, .28f, .28f, 67),
                        Point(p, -.28f, .28f, 67), wall);
            canvas.Quad(Point(p, .4f, .35f), Point(p, .4f, -.35f), Point(p, .28f, -.28f, 67),
                        Point(p, .28f, .28f, 67), Dim(wall, .7f));
            canvas.Triangle({p.x - 19 * s, p.y - 66 * s}, {p.x, p.y - 87 * s},
                            {p.x + 18 * s, p.y - 66 * s}, roof);
            const Vec2 hub{p.x, p.y - 55 * s};
            for (int blade = 0; blade < 4; ++blade)
            {
                const float angle = time * .22f + blade * 1.57079633f;
                const Vec2 end{hub.x + std::cos(angle) * 38 * s, hub.y + std::sin(angle) * 38 * s};
                canvas.Line(hub, end, 4 * s, stone);
                const Vec2 mid{hub.x + std::cos(angle) * 25 * s, hub.y + std::sin(angle) * 25 * s};
                canvas.Line(mid, end, 9 * s, accent);
            }
            canvas.Oval(hub, 5 * s, 5 * s, stone);
            break;
        }
        case 2: // Forest shrine and carved pine trunk.
            canvas.Quad(Point(p, -.5f, 0), Point(p, 0, -.5f), Point(p, .5f, 0), Point(p, 0, .5f),
                        stone);
            canvas.Line(p, {p.x - 2 * s, p.y - 74 * s}, 9 * s, Dim(wall, .58f));
            for (int tier = 0; tier < 3; ++tier)
            {
                const float height = (40 + tier * 15) * s, width = (28 - tier * 6) * s;
                canvas.Triangle({p.x - width, p.y - height}, {p.x + width, p.y - height},
                                {p.x - 2 * s, p.y - height - 30 * s}, Dim(roof, 1 + tier * .12f));
            }
            canvas.Line({p.x - 6 * s, p.y - 20 * s}, {p.x + 6 * s, p.y - 26 * s}, 2 * s, accent);
            break;
        case 3: // Ash well: stone rim, dark water, rope and a low timber frame.
            canvas.Rect(p.x - 22 * s, p.y - 11 * s, 44 * s, 12 * s, stone);
            canvas.Oval({p.x, p.y - 11 * s}, 22 * s, 10 * s, wall);
            canvas.Oval({p.x, p.y - 11 * s}, 15 * s, 6 * s, Ink(24, 42, 52));
            for (float x : {-18.f, 18.f})
                canvas.Line({p.x + x * s, p.y - 5 * s}, {p.x + x * s, p.y - 49 * s}, 4 * s, roof);
            canvas.Line({p.x - 20 * s, p.y - 49 * s}, {p.x + 20 * s, p.y - 49 * s}, 4 * s, roof);
            canvas.Line({p.x, p.y - 49 * s}, {p.x, p.y - 16 * s}, s, accent);
            canvas.Rect(p.x - 4 * s, p.y - 22 * s, 8 * s, 6 * s, Dim(accent, .7f));
            break;
        case 4: // Limestone bell tower.
            canvas.Quad(Point(p, -.35f, .35f), Point(p, .35f, .35f), Point(p, .35f, .35f, 94),
                        Point(p, -.35f, .35f, 94), wall);
            canvas.Quad(Point(p, .35f, .35f), Point(p, .35f, -.35f), Point(p, .35f, -.35f, 94),
                        Point(p, .35f, .35f, 94), Dim(wall, .75f));
            canvas.Rect(p.x - 9 * s, p.y - 87 * s, 18 * s, 27 * s, Ink(37, 44, 42));
            canvas.Triangle({p.x - 7 * s, p.y - 67 * s}, {p.x, p.y - 81 * s},
                            {p.x + 7 * s, p.y - 67 * s}, accent);
            canvas.Oval({p.x, p.y - 67 * s}, 8 * s, 3 * s, accent);
            canvas.Triangle({p.x - 22 * s, p.y - 90 * s}, {p.x, p.y - 115 * s},
                            {p.x + 22 * s, p.y - 90 * s}, roof);
            canvas.Line({p.x, p.y - 121 * s}, {p.x, p.y - 108 * s}, 2 * s, accent);
            break;
        case 5: // Quarry entrance and hoist.
            canvas.Triangle({p.x - 29 * s, p.y}, {p.x + 2 * s, p.y - 45 * s},
                            {p.x + 30 * s, p.y - 4 * s}, stone);
            canvas.Rect(p.x - 12 * s, p.y - 28 * s, 24 * s, 27 * s, Ink(29, 26, 24));
            for (float x : {-15.f, 15.f})
                canvas.Line({p.x + x * s, p.y}, {p.x + x * s, p.y - 38 * s}, 5 * s, roof);
            canvas.Line({p.x - 19 * s, p.y - 38 * s}, {p.x + 19 * s, p.y - 38 * s}, 5 * s, roof);
            canvas.Line({p.x + 24 * s, p.y}, {p.x + 24 * s, p.y - 63 * s}, 4 * s, roof);
            canvas.Line({p.x + 24 * s, p.y - 63 * s}, {p.x - 2 * s, p.y - 53 * s}, 4 * s, roof);
            canvas.Line({p.x - 2 * s, p.y - 53 * s}, {p.x - 2 * s, p.y - 37 * s}, s, accent);
            break;
        case 6: // Harbor signal mast with rigging and a weathered blue pennant.
        {
            canvas.Quad(Point(p, -.7f, -.3f), Point(p, .7f, -.3f), Point(p, .7f, .3f),
                        Point(p, -.7f, .3f), Paint(theme.road));
            canvas.Line(p, {p.x, p.y - 83 * s}, 5 * s, stone);
            canvas.Line({p.x - 23 * s, p.y}, {p.x, p.y - 65 * s}, s, accent);
            canvas.Line({p.x + 23 * s, p.y}, {p.x, p.y - 65 * s}, s, accent);
            const float flutter = std::sin(time * 1.2f) * 3 * s;
            canvas.Triangle({p.x + 2 * s, p.y - 79 * s}, {p.x + 31 * s, p.y - 70 * s + flutter},
                            {p.x + 2 * s, p.y - 59 * s}, accent);
            canvas.Oval({p.x, p.y - 36 * s}, 6 * s, 5 * s, wall);
            break;
        }
        default:
            break;
        }
    }

    void TownSceneryRenderer::Detail(const SceneryActor& actor, Vec2 p)
    {
        const auto& theme = GetTownTheme(actor.town);
        const float s = zoom;
        const auto color = Paint(theme.accent), base = Paint(theme.boundary);
        if (actor.town == 1)
        {
            for (int bag = 0; bag < 3; ++bag)
            {
                const Vec2 q{p.x + (bag - 1) * 9 * s, p.y - (bag % 2) * 5 * s};
                canvas.Oval({q.x, q.y - 7 * s}, 7 * s, 9 * s, Dim(color, .8f + bag * .07f));
                canvas.Line({q.x - 3 * s, q.y - 14 * s}, {q.x + 3 * s, q.y - 14 * s}, s, base);
            }
        }
        else if (actor.town == 2 || actor.town == 4)
        {
            for (int leaf = 0; leaf < 5; ++leaf)
            {
                const float angle = leaf * .8f;
                const Vec2 tip{p.x + std::cos(angle) * 13 * s, p.y - std::sin(angle) * 13 * s};
                canvas.Line(p, tip, 2 * s, actor.town == 2 ? color : Ink(107, 144, 103));
                if (actor.town == 4)
                    canvas.Oval(tip, 2 * s, 2 * s, actor.record % 2 ? color : Ink(156, 128, 166));
            }
        }
        else if (actor.town == 6 && actor.record == 0)
        {
            canvas.Oval(p, 25 * s, 8 * s, Ink(105, 163, 174, .25f));
            canvas.Quad({p.x - 23 * s, p.y - 5 * s}, {p.x + 24 * s, p.y - 5 * s},
                        {p.x + 15 * s, p.y + 4 * s}, {p.x - 12 * s, p.y + 4 * s}, base);
            canvas.Line({p.x, p.y - 4 * s}, {p.x, p.y - 27 * s}, 2 * s, Paint(theme.roof));
            canvas.Triangle({p.x, p.y - 27 * s}, {p.x + 15 * s, p.y - 8 * s}, {p.x, p.y - 8 * s},
                            Dim(color, .8f));
        }
        else if (actor.town == 6)
        {
            for (int board = 0; board < 4; ++board)
                canvas.Line(Point(p, -.45f, -.4f + board * .2f), Point(p, .45f, -.4f + board * .2f),
                            4 * s, Paint(theme.road));
            canvas.Line(Point(p, -.4f, -.4f), Point(p, -.4f, -.4f, 22), 3 * s, base);
            canvas.Line(Point(p, .4f, .4f), Point(p, .4f, .4f, 22), 3 * s, base);
        }
        else
        {
            for (int piece = 0; piece < 3; ++piece)
            {
                const Vec2 q{p.x + (piece - 1) * 10 * s, p.y - (piece % 2) * 4 * s};
                if (actor.town == 0)
                    canvas.Line({q.x - 5 * s, q.y}, {q.x + 6 * s, q.y - 8 * s}, 5 * s, base);
                else
                    canvas.Triangle({q.x - 7 * s, q.y}, {q.x, q.y - 12 * s},
                                    {q.x + 8 * s, q.y - 2 * s}, Dim(base, .9f + piece * .1f));
            }
        }
    }
}
