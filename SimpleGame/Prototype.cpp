#include "stdafx.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Prototype.h"
#include "FrameProfiler.h"
#include "PerformanceLog.h"
#include "SceneCanvas.h"
#include "PostProcessor.h"
#include "PrototypeWorld.h"
#include "CitizenActor.h"
#include "WorldMonitor.h"
#include "Dependencies/freeglut.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

namespace prototype
{
    namespace
    {
        const wchar_t* MoodNames[] = {L"희망", L"슬픔", L"분노"};
        const wchar_t* PatternNames[] = {
            L"불 곁에 머무는 이", L"길을 걷는 이", L"어둠을 달리는 이"};

        Color MoodColor(int mood)
        {
            return mood == 0   ? Ink(228, 177, 94)
                   : mood == 1 ? Ink(118, 167, 192)
                               : Ink(205, 104, 89);
        }

        class Application
        {
        public:
            SceneCanvas canvas;
            PostProcessor post;
            PrototypeWorld world;
            WorldMonitor monitor;
            std::array<bool, 256> keys{};
            float zoom = 1.0f;
            bool running = true, journal = false, visible = true;
            bool showRange = true;
            bool societyPanel = true;
            int citizenPage = 0;
            unsigned lastTick = 0;

            Color Light(Color color, float energy) const
            {
                return post.Ready() && post.settings.enabled ? Emissive(color, energy) : color;
            }

            Vec2 Project(Position position) const
            {
                const double dx =
                    double(position.cx - world.Player().WorldPosition().cx) * ChunkSize +
                    position.x - world.Player().WorldPosition().x;
                const double dy =
                    double(position.cy - world.Player().WorldPosition().cy) * ChunkSize +
                    position.y - world.Player().WorldPosition().y;
                return {640.0f + float(dx - dy) * 24 * zoom, 398.0f + float(dx + dy) * 12 * zoom};
            }

            bool OnScreen(Vec2 p) const
            {
                return p.x > -150 && p.x < 1430 && p.y > -80 && p.y < 950;
            }

            void Tree(Vec2 p, bool pine)
            {
                const float s = zoom;
                canvas.Oval(p, 17 * s, 7 * s, Ink(8, 15, 18, .45f));
                canvas.Line(p, {p.x - 3 * s, p.y - 67 * s}, 5 * s, Ink(42, 46, 43));
                canvas.Line({p.x - 2 * s, p.y - 32 * s},
                            {p.x - 21 * s, p.y - 56 * s},
                            3 * s,
                            Ink(45, 49, 44));
                canvas.Line({p.x - 1 * s, p.y - 46 * s},
                            {p.x + 15 * s, p.y - 73 * s},
                            2 * s,
                            Ink(51, 55, 47));
                if (pine)
                {
                    for (int i = 0; i < 3; ++i)
                    {
                        const float y = p.y - (40 + i * 15) * s, width = (27 - i * 6) * s;
                        canvas.Triangle({p.x - width, y},
                                        {p.x + width, y},
                                        {p.x - 3 * s, y - 34 * s},
                                        Ink(32 + i * 3, 49 + i * 3, 47 + i * 3));
                    }
                }
                else
                {
                    canvas.Line({p.x - 17 * s, p.y - 50 * s},
                                {p.x - 20 * s, p.y - 69 * s},
                                1.5f * s,
                                Ink(58, 60, 52));
                    canvas.Line({p.x + 9 * s, p.y - 63 * s},
                                {p.x + 23 * s, p.y - 66 * s},
                                1.5f * s,
                                Ink(58, 60, 52));
                }
            }

            void Rock(Vec2 p)
            {
                const float s = zoom;
                canvas.Oval(p, 18 * s, 7 * s, Ink(8, 15, 18, .4f));
                canvas.Quad({p.x - 16 * s, p.y - 2 * s},
                            {p.x - 10 * s, p.y - 17 * s},
                            {p.x + 7 * s, p.y - 22 * s},
                            {p.x + 18 * s, p.y - 5 * s},
                            Ink(67, 74, 71));
                canvas.Triangle({p.x - 16 * s, p.y - 2 * s},
                                {p.x + 7 * s, p.y - 22 * s},
                                {p.x + 1 * s, p.y + 4 * s},
                                Ink(48, 58, 57));
                canvas.Line(
                    {p.x - 7 * s, p.y - 17 * s}, {p.x + 6 * s, p.y - 20 * s}, s, Ink(90, 94, 80));
            }

            void Ruin(Vec2 p)
            {
                const float s = zoom;
                canvas.Oval(p, 42 * s, 12 * s, Ink(5, 13, 17, .4f));
                canvas.Quad({p.x - 25 * s, p.y - 8 * s},
                            {p.x, p.y + 4 * s},
                            {p.x, p.y - 89 * s},
                            {p.x - 25 * s, p.y - 100 * s},
                            Ink(63, 69, 66));
                canvas.Quad({p.x, p.y + 4 * s},
                            {p.x + 26 * s, p.y - 9 * s},
                            {p.x + 26 * s, p.y - 102 * s},
                            {p.x, p.y - 89 * s},
                            Ink(43, 54, 54));
                canvas.Quad({p.x - 25 * s, p.y - 100 * s},
                            {p.x, p.y - 89 * s},
                            {p.x + 26 * s, p.y - 102 * s},
                            {p.x + 2 * s, p.y - 113 * s},
                            Ink(86, 88, 77));
                canvas.Rect(p.x - 22 * s, p.y - 112 * s, 9 * s, 16 * s, Ink(69, 74, 68));
                canvas.Rect(p.x + 13 * s, p.y - 116 * s, 10 * s, 18 * s, Ink(58, 67, 62));
                for (int i = 1; i < 6; ++i)
                {
                    canvas.Line({p.x - 24 * s, p.y - i * 15 * s},
                                {p.x, p.y + (12 - i * 15) * s},
                                s,
                                Ink(38, 47, 47));
                    canvas.Line({p.x, p.y + (12 - i * 15) * s},
                                {p.x + 25 * s, p.y - i * 15 * s},
                                s,
                                Ink(29, 42, 43));
                }
                canvas.Rect(p.x - 17 * s, p.y - 79 * s, 7 * s, 22 * s, Ink(15, 28, 31));
                canvas.Line({p.x + 7 * s, p.y - 59 * s},
                            {p.x + 15 * s, p.y - 63 * s},
                            2 * s,
                            Ink(131, 150, 135));
                canvas.Line({p.x + 11 * s, p.y - 69 * s},
                            {p.x + 11 * s, p.y - 54 * s},
                            2 * s,
                            Ink(131, 150, 135));
                canvas.Line({p.x + 4 * s, p.y - 66 * s},
                            {p.x + 18 * s, p.y - 58 * s},
                            s,
                            Ink(131, 150, 135));
            }

            void Fire(Vec2 p)
            {
                const float s = zoom, t = float(std::fmod(world.clock, 100.0));
                // Render only the emitter; its halo is generated by the HDR bloom pass.
                for (int i = 0; i < 8; ++i)
                {
                    const float a = i * 6.2831853f / 8;
                    canvas.Oval({p.x + std::cos(a) * 16 * s, p.y + std::sin(a) * 7 * s},
                                5 * s,
                                3 * s,
                                Ink(88, 87, 70));
                }
                canvas.Line({p.x - 12 * s, p.y - 2 * s},
                            {p.x + 11 * s, p.y + 3 * s},
                            4 * s,
                            Ink(81, 51, 35));
                const float flicker = std::sin(t * 7) * 3;
                canvas.Triangle({p.x - 10 * s, p.y},
                                {p.x + 11 * s, p.y},
                                {p.x + (2 + flicker) * s, p.y - 36 * s},
                                Light(Ink(222, 109, 44, .95f), 2.5f));
                canvas.Triangle({p.x - 6 * s, p.y},
                                {p.x + 7 * s, p.y},
                                {p.x - flicker * s, p.y - 25 * s},
                                Light(Ink(255, 194, 86), 5));
                canvas.Triangle({p.x - 3 * s, p.y},
                                {p.x + 4 * s, p.y},
                                {p.x + 2 * s, p.y - 16 * s},
                                Light(Ink(255, 230, 149), 8));
                for (int i = 0; i < 5; ++i)
                {
                    const float rise = std::fmod(t * 17 + i * 11, 57.0f);
                    canvas.Rect(p.x + std::sin(t + i * 2.3f) * 9 * s,
                                p.y - rise * s,
                                2 * s,
                                2 * s,
                                Light(Ink(245, 179, 92, (1 - rise / 57) * .8f), 4));
                }
            }

            void Grave(Vec2 p)
            {
                const float s = zoom;
                canvas.Oval(p, 18 * s, 7 * s, Ink(28, 35, 36));
                canvas.Quad({p.x - 7 * s, p.y},
                            {p.x + 7 * s, p.y - 2 * s},
                            {p.x + 5 * s, p.y - 23 * s},
                            {p.x - 6 * s, p.y - 20 * s},
                            Ink(74, 87, 84));
                canvas.Line({p.x - 3 * s, p.y - 13 * s},
                            {p.x + 3 * s, p.y - 15 * s},
                            s,
                            Ink(156, 169, 149));
                canvas.Line({p.x, p.y - 18 * s}, {p.x, p.y - 10 * s}, s, Ink(156, 169, 149));
            }

            void Person(Vec2 p, Color cloak, bool player, bool guide = false)
            {
                const float s = zoom;
                canvas.Oval(p, 11 * s, 4 * s, Ink(7, 14, 17, .7f));
                canvas.Line({p.x - 3 * s, p.y - 9 * s}, {p.x - 4 * s, p.y}, 3 * s, Ink(31, 36, 36));
                canvas.Line({p.x + 3 * s, p.y - 9 * s}, {p.x + 5 * s, p.y}, 3 * s, Ink(31, 36, 36));
                canvas.Triangle({p.x, p.y - 32 * s},
                                {p.x - 12 * s, p.y - 5 * s},
                                {p.x + 11 * s, p.y - 7 * s},
                                cloak);
                canvas.Triangle({p.x, p.y - 31 * s},
                                {p.x + 1 * s, p.y - 7 * s},
                                {p.x + 11 * s, p.y - 7 * s},
                                Dim(cloak, .68f));
                canvas.Oval({p.x, p.y - 32 * s}, 7 * s, 8 * s, Dim(cloak, .85f));
                canvas.Oval({p.x + 1 * s, p.y - 31 * s}, 3 * s, 4 * s, Ink(187, 165, 133));
                canvas.Line({p.x - 5 * s, p.y - 37 * s}, {p.x + 6 * s, p.y - 35 * s}, 3 * s, cloak);
                if (player || guide)
                {
                    canvas.Line({p.x + 14 * s, p.y - 32 * s},
                                {p.x + 13 * s, p.y + 1 * s},
                                2 * s,
                                Ink(122, 104, 74));
                    canvas.Rect(
                        p.x + 11 * s, p.y - 25 * s, 6 * s, 8 * s, Light(Ink(230, 179, 92), 4));
                }
                if (player)
                    canvas.Oval({p.x, p.y + 2 * s}, 3 * s, 1.5f * s, Ink(215, 193, 133));
            }

            void DrawGround(const SceneryActor& actor, Position position)
            {
                const auto p = Project(position);
                const bool road = actor.road;
                const float fade = std::max(
                    .45f, 1.0f - Distance(position, world.Player().WorldPosition()) * .016f);
                const Color ground =
                    Dim(road ? Ink(65, 65, 54) : Ink(43, 57, 54), actor.tone * fade);
                canvas.Quad({p.x, p.y - 12 * zoom},
                            {p.x + 24 * zoom, p.y},
                            {p.x, p.y + 12 * zoom},
                            {p.x - 24 * zoom, p.y},
                            ground);
                const auto hash = actor.variation;
                if (hash % 3 == 0)
                    canvas.Line({p.x - 6 * zoom, p.y + 2 * zoom},
                                {p.x + 7 * zoom, p.y - 2 * zoom},
                                zoom,
                                Dim(ground, .75f));
                if (!road && hash % 4 == 0)
                {
                    canvas.Line(
                        {p.x, p.y}, {p.x - 3 * zoom, p.y - 5 * zoom}, zoom, Ink(59, 70, 59, .7f));
                    canvas.Line(
                        {p.x, p.y}, {p.x + 2 * zoom, p.y - 7 * zoom}, zoom, Ink(63, 75, 63, .7f));
                }
            }

            void DrawShot(const ProjectileActor& shot, Position position)
            {
                const auto p = Project(position);
                Position tail = position;
                tail.x -= shot.dx * .32f;
                tail.y -= shot.dy * .32f;
                const auto t = Project(tail);
                const auto color = Light(Ink(120, 217, 245), 4);
                canvas.Line({t.x, t.y - 17 * zoom}, {p.x, p.y - 17 * zoom}, 3 * zoom, color);
                canvas.Oval({p.x, p.y - 17 * zoom}, 3 * zoom, 3 * zoom, color);
            }

            void DrawScenery(const SceneryActor& actor, Position position)
            {
                const auto p = Project(position);
                switch (actor.kind)
                {
                case SceneryKind::Tree:
                    Tree(p, actor.variation % 3 == 0);
                    break;
                case SceneryKind::Rock:
                    Rock(p);
                    break;
                case SceneryKind::Ruin:
                    Ruin(p);
                    break;
                case SceneryKind::Fire:
                    Fire(p);
                    break;
                case SceneryKind::House:
                    Building(p, false);
                    break;
                case SceneryKind::Market:
                    Building(p, true);
                    break;
                case SceneryKind::Shrine:
                {
                    const int town = SettlementWorld::TownAt(position);
                    const bool restored = town >= 0 && world.society.towns[town].restored;
                    canvas.Rect(
                        p.x - 8 * zoom, p.y - 29 * zoom, 16 * zoom, 27 * zoom, Ink(93, 98, 85));
                    canvas.Line({p.x, p.y - 42 * zoom},
                                {p.x, p.y - 20 * zoom},
                                3 * zoom,
                                restored ? Light(Ink(229, 187, 92), 3) : Ink(154, 162, 143));
                    canvas.Line({p.x - 8 * zoom, p.y - 35 * zoom},
                                {p.x + 8 * zoom, p.y - 35 * zoom},
                                3 * zoom,
                                Ink(180, 176, 145));
                    break;
                }
                case SceneryKind::HuntingGround:
                    WorldRing(position, 1.1f, Ink(154, 174, 106, .5f), 2);
                    canvas.Line(p, {p.x, p.y - 35 * zoom}, 3 * zoom, Ink(116, 88, 59));
                    canvas.Rect(p.x, p.y - 34 * zoom, 24 * zoom, 13 * zoom, Ink(94, 119, 78));
                    break;
                case SceneryKind::Grave:
                    Grave(p);
                    break;
                case SceneryKind::Guide:
                    Person(p, Ink(137, 113, 71), false, true);
                    break;
                case SceneryKind::Echo:
                    Person(p,
                           Dim(MoodColor(world.echoes[actor.record].inherited.Mood()), .65f),
                           false);
                    break;
                default:
                    break;
                }
            }

            void Building(Vec2 p, bool market)
            {
                const float s = zoom;
                canvas.Oval(p, 24 * s, 9 * s, Ink(7, 14, 16, .65f));
                canvas.Quad({p.x - 18 * s, p.y - 9 * s},
                            {p.x, p.y},
                            {p.x, p.y - 38 * s},
                            {p.x - 18 * s, p.y - 47 * s},
                            Ink(95, 80, 61));
                canvas.Quad({p.x, p.y},
                            {p.x + 19 * s, p.y - 10 * s},
                            {p.x + 19 * s, p.y - 48 * s},
                            {p.x, p.y - 38 * s},
                            Ink(65, 66, 56));
                const Color roof = market ? Ink(115, 70, 55) : Ink(57, 65, 62);
                canvas.Triangle({p.x - 25 * s, p.y - 43 * s},
                                {p.x + 2 * s, p.y - 68 * s},
                                {p.x + 25 * s, p.y - 42 * s},
                                roof);
                canvas.Rect(p.x + 6 * s, p.y - 33 * s, 7 * s, 14 * s, Light(Ink(225, 169, 73), 2));
                if (market)
                {
                    canvas.Rect(p.x - 22 * s, p.y - 19 * s, 44 * s, 8 * s, Ink(140, 106, 64));
                    canvas.Oval({p.x - 9 * s, p.y - 22 * s}, 5 * s, 4 * s, Ink(167, 135, 75));
                    canvas.Oval({p.x + 7 * s, p.y - 23 * s}, 5 * s, 4 * s, Ink(119, 151, 83));
                }
            }

            void DrawCitizen(const CitizenActor& actor, Position position)
            {
                if (actor.record >= world.society.citizens.size())
                    return;
                const auto& c = world.society.citizens[actor.record];
                const auto p = Project(position);
                if (c.health <= 0)
                {
                    Grave(p);
                    return;
                }
                const Color colors[] = {Ink(165, 124, 65),
                                        Ink(94, 137, 91),
                                        Ink(174, 141, 66),
                                        Ink(147, 65, 63),
                                        Ink(109, 105, 165),
                                        Ink(85, 129, 160)};
                Person(p, colors[int(c.profession)], false, c.profession == Profession::Keeper);
                canvas.Rect(p.x - 13 * zoom, p.y - 49 * zoom, 26 * zoom, 3 * zoom, Ink(29, 31, 34));
                canvas.Rect(p.x - 13 * zoom,
                            p.y - 49 * zoom,
                            26 * zoom * c.health / c.maximumHealth,
                            3 * zoom,
                            c.crime > 0 ? Ink(218, 97, 81) : Ink(126, 181, 134));
                if (c.activity == Activity::Raid)
                    WorldRing(position, .5f, Ink(228, 85, 64, .8f), 2);
                if (c.goods > 0)
                    canvas.Rect(
                        p.x + 7 * zoom, p.y - 17 * zoom, 7 * zoom, 9 * zoom, Ink(158, 122, 67));
            }

            void DrawWorld()
            {
                struct DrawItem
                {
                    const Actor* actor;
                    Position position;
                    float depth;
                };

                std::vector<DrawItem> groundEffects, objects, shots;
                world.Scene().VisitVisible(
                    [&](const Actor& actor, const Position& position)
                    {
                        const auto p = Project(position);
                        const auto scenery = dynamic_cast<const SceneryActor*>(&actor);
                        if (scenery && scenery->kind == SceneryKind::Ground)
                        {
                            if (OnScreen(p))
                                DrawGround(*scenery, position);
                            return;
                        }
                        if (dynamic_cast<const LootActor*>(&actor) ||
                            (scenery && (scenery->kind == SceneryKind::Altar ||
                                         scenery->kind == SceneryKind::Camp)))
                        {
                            if (OnScreen(p))
                                groundEffects.push_back({&actor, position, p.y});
                        }
                        else if (dynamic_cast<const ProjectileActor*>(&actor))
                        {
                            if (OnScreen(p))
                                shots.push_back({&actor, position, p.y});
                        }
                        else if (dynamic_cast<const EnemyActor*>(&actor) ||
                                 dynamic_cast<const CitizenActor*>(&actor) ||
                                 dynamic_cast<const PlayerActor*>(&actor) || scenery)
                        {
                            if (OnScreen(p))
                                objects.push_back(
                                    {&actor,
                                     position,
                                     p.y - (scenery && scenery->kind == SceneryKind::Grave ? .1f
                                                                                           : 0)});
                        }
                    });
                for (const auto& item : groundEffects)
                {
                    if (auto drop = dynamic_cast<const LootActor*>(item.actor))
                        DrawDrop(*drop, item.position);
                    else
                        DrawLandmark(static_cast<const SceneryActor&>(*item.actor), item.position);
                }
                if (world.Scene().Visible(world.Player().Id()) && showRange &&
                    LevelOne::InRegion(world.Player().WorldPosition()))
                    WorldRing(world.Scene().WorldPosition(world.Player().Id()),
                              world.combat.AttackRange(),
                              Ink(109, 181, 192, .23f));
                for (const auto& item : objects)
                    if (auto enemy = dynamic_cast<const EnemyActor*>(item.actor))
                        DrawWarning(*enemy);
                std::stable_sort(objects.begin(),
                                 objects.end(),
                                 [](const DrawItem& a, const DrawItem& b)
                                 {
                                     return a.depth < b.depth;
                                 });
                for (const auto& item : objects)
                {
                    if (auto enemy = dynamic_cast<const EnemyActor*>(item.actor))
                        DrawEnemy(*enemy, item.position);
                    else if (auto citizen = dynamic_cast<const CitizenActor*>(item.actor))
                        DrawCitizen(*citizen, item.position);
                    else if (dynamic_cast<const PlayerActor*>(item.actor))
                    {
                        const bool flash =
                            world.combat.invulnerable > 0 && int(world.clock * 14) % 2 == 0;
                        Person(Project(item.position),
                               flash ? Ink(215, 217, 188) : Ink(98, 128, 128),
                               true);
                    }
                    else
                        DrawScenery(static_cast<const SceneryActor&>(*item.actor), item.position);
                }
                for (const auto& item : shots)
                    DrawShot(static_cast<const ProjectileActor&>(*item.actor), item.position);
                DrawScreenLayer(ScreenLayer::Atmosphere);
            }

            void DrawAtmosphere()
            {
                // Screen-space particles are a single effect, not individual world objects.
                for (int i = 0; i < 36; ++i)
                {
                    const float t = float(std::fmod(world.clock, 1000.0));
                    const float x = std::fmod(i * 137.3f + t * (2 + i % 3), 1280.0f);
                    const float y = std::fmod(i * 71.1f + t * 4, 800.0f);
                    canvas.Rect(x, y, 1.5f, 1.5f, Ink(154, 163, 147, .16f));
                }
            }

            void WorldRing(Position center, float radius, Color color, float width = 1)
            {
                // Isometric projection of a world-space circle: sqrt(2) times the tile axes.
                canvas.Ring(Project(center),
                            radius * 33.9411255f * zoom,
                            radius * 16.9705627f * zoom,
                            color,
                            width);
            }

            void DrawLandmark(const SceneryActor& actor, Position position)
            {
                if (actor.kind == SceneryKind::Camp)
                {
                    WorldRing(position, 3.3f, Ink(164, 186, 114, .35f));
                    return;
                }
                const auto altar = Project(position);
                const bool unlocked = world.combat.kills >= 12;
                canvas.Oval(altar, 35 * zoom, 18 * zoom, Ink(37, 38, 43));
                WorldRing(
                    position, 1.1f, unlocked ? Light(Ink(189, 86, 104), 2) : Ink(104, 98, 88), 2);
                canvas.Line({altar.x - 15 * zoom, altar.y},
                            {altar.x + 15 * zoom, altar.y},
                            2 * zoom,
                            Ink(159, 103, 100));
                canvas.Line({altar.x, altar.y - 8 * zoom},
                            {altar.x, altar.y + 8 * zoom},
                            2 * zoom,
                            Ink(159, 103, 100));
            }

            void DrawDrop(const LootActor& drop, Position position)
            {
                const auto p = Project(position);
                if (!OnScreen(p))
                    return;
                Color color = Ink(131, 185, 249);
                if (drop.kind == DropKind::Weapon)
                    color = Ink(249, 193, 86);
                if (drop.kind == DropKind::Healing)
                    color = Ink(232, 95, 102);
                if (drop.kind == DropKind::Magnet)
                    color = Ink(158, 244, 172);
                color = Light(color, 1.5f);
                const float bob = float(std::sin(world.clock * 3)) * 2;
                const float y = p.y - (7 + bob) * zoom;
                canvas.Quad({p.x, y - 5 * zoom},
                            {p.x + 4 * zoom, y},
                            {p.x, y + 5 * zoom},
                            {p.x - 4 * zoom, y},
                            color);
                if (drop.kind == DropKind::Healing)
                {
                    canvas.Line({p.x - 3 * zoom, y}, {p.x + 3 * zoom, y}, zoom, Ink(255, 240, 223));
                    canvas.Line({p.x, y - 3 * zoom}, {p.x, y + 3 * zoom}, zoom, Ink(255, 240, 223));
                }
                if (drop.kind == DropKind::Weapon)
                    canvas.Line({p.x - 5 * zoom, y + 6 * zoom},
                                {p.x + 5 * zoom, y - 6 * zoom},
                                2 * zoom,
                                color);
                if (drop.kind == DropKind::Magnet)
                    WorldRing(position, .26f, color);
            }

            void DrawWarning(const EnemyActor& enemy)
            {
                if (enemy.warning <= 0)
                    return;
                const float radius = enemy.boss ? 2.2f : .9f;
                const auto p = Project(enemy.strike);
                canvas.Oval(
                    p, radius * 33.94f * zoom, radius * 16.97f * zoom, Ink(215, 54, 61, .16f));
                WorldRing(enemy.strike, radius, Light(Ink(237, 80, 70), 1.4f), 2);
                const float progress = 1.f - enemy.warning / (enemy.boss ? 1.1f : .5f);
                WorldRing(
                    enemy.strike, radius * (std::max)(.05f, progress), Ink(255, 180, 100, .8f), 2);
            }

            void DrawEnemy(const EnemyActor& enemy, Position position)
            {
                const auto p = Project(position);
                const float size = (enemy.boss ? 2.1f : 1.f) * zoom;
                const Color cloak = enemy.flash > 0 ? Ink(248, 225, 174)
                                    : enemy.boss    ? Ink(118, 63, 77)
                                                    : Ink(110, 99, 83);
                canvas.Oval(p, 13 * size, 5 * size, Ink(7, 12, 14, .65f));
                canvas.Triangle({p.x, p.y - 35 * size},
                                {p.x - 13 * size, p.y - 3 * size},
                                {p.x + 13 * size, p.y - 3 * size},
                                cloak);
                canvas.Oval({p.x, p.y - 33 * size}, 7 * size, 8 * size, Dim(cloak, .7f));
                canvas.Rect(p.x - 4 * size,
                            p.y - 34 * size,
                            2 * size,
                            2 * size,
                            Light(Ink(245, 102, 92), 2));
                canvas.Rect(p.x + 2 * size,
                            p.y - 34 * size,
                            2 * size,
                            2 * size,
                            Light(Ink(245, 102, 92), 2));
                if (enemy.boss)
                {
                    canvas.Line({p.x + 15 * size, p.y},
                                {p.x + 14 * size, p.y - 50 * size},
                                2 * size,
                                Ink(125, 119, 106));
                    canvas.Triangle({p.x + 14 * size, p.y - 50 * size},
                                    {p.x - 10 * size, p.y - 45 * size},
                                    {p.x + 12 * size, p.y - 42 * size},
                                    Ink(179, 183, 170));
                }
                canvas.Rect(p.x - 14 * size, p.y - 47 * size, 28 * size, 3 * zoom, Ink(27, 28, 34));
                canvas.Rect(p.x - 14 * size,
                            p.y - 47 * size,
                            28 * size * (std::max)(0.f, enemy.health) / enemy.maximumHealth,
                            3 * zoom,
                            Ink(208, 92, 88));
            }

            void DrawCombatUI()
            {
                const auto& fight = world.combat;
                if (!journal && !world.dialogueOpen && !societyPanel)
                {
                    Panel(30, 157, 360, 230);
                    canvas.Text(48, 169, L"레벨 1 · 재의 벌판", 21, Ink(234, 207, 155), 330, true);
                    canvas.Text(48,
                                205,
                                L"성장 Lv." + std::to_wstring(fight.level) + L"  /  무기 +" +
                                    std::to_wstring(fight.weapon),
                                17,
                                Ink(211, 214, 190),
                                325);
                    canvas.Text(48,
                                233,
                                L"경험치 " + std::to_wstring(fight.experience) + L" / " +
                                    std::to_wstring(fight.ExperienceNeeded()),
                                14,
                                Ink(155, 191, 224),
                                325);
                    canvas.Rect(48, 259, 321, 5, Ink(35, 53, 67));
                    canvas.Rect(48,
                                259,
                                321.f * fight.experience / fight.ExperienceNeeded(),
                                5,
                                Ink(115, 177, 229));
                    canvas.Text(48,
                                276,
                                L"공격력 " + std::to_wstring(int(fight.Damage())) +
                                    L"  /  발사 간격 " +
                                    std::to_wstring(int(fight.ShotInterval() * 1000)) + L"ms",
                                15,
                                Ink(200, 188, 157),
                                325);
                    canvas.Text(48,
                                306,
                                std::wstring(L"T 자동 사격 ") +
                                    (fight.autoAttack ? L"ON" : L"OFF") + L"  /  R 사거리 표시",
                                15,
                                Ink(169, 191, 184),
                                325);
                    canvas.Text(48,
                                338,
                                fight.magnetTime > 0
                                    ? L"자석 효과 " + std::to_wstring(int(fight.magnetTime)) + L"초"
                                    : L"드랍 근처로 이동하면 자동 습득",
                                15,
                                Ink(157, 219, 168),
                                325);
                    Panel(30, 405, 360, 81);
                    canvas.Text(
                        48, 416, L"파랑: 영혼석  ·  금색: 무기 강화", 14, Ink(197, 191, 159), 325);
                    canvas.Text(
                        48, 446, L"빨강: 체력 회복  ·  초록: 자석", 14, Ink(181, 195, 175), 325);
                }
                if (!world.dialogueOpen)
                {
                    Panel(420, 145, 534, 74);
                    canvas.Text(437, 155, fight.Objective(), 16, Ink(228, 204, 161), 497);
                    if (!LevelOne::InRegion(world.Player().WorldPosition()))
                        canvas.Text(437,
                                    194,
                                    L"파밍 구역 밖 · 지역 (0, 0)으로 돌아가세요",
                                    12,
                                    Ink(158, 176, 174),
                                    495);
                    else if (!fight.bossActive && fight.kills >= 12)
                    {
                        const auto altar = Project(LevelOne::Altar());
                        std::wstring direction = altar.x > 660   ? L"오른쪽"
                                                 : altar.x < 620 ? L"왼쪽"
                                                                 : L"정면";
                        canvas.Text(437,
                                    194,
                                    L"제단: 화면 " + direction + L" · 거리 " +
                                        std::to_wstring(int(Distance(world.Player().WorldPosition(),
                                                                     LevelOne::Altar()))),
                                    12,
                                    Ink(181, 155, 175),
                                    495);
                    }
                    for (const auto& enemy : fight.enemies)
                    {
                        if (!enemy.boss)
                            continue;
                        Panel(450, 235, 470, 54);
                        canvas.Text(467,
                                    241,
                                    L"그라브  " + std::to_wstring(int(enemy.health)) + L" / 620",
                                    18,
                                    Ink(233, 146, 145),
                                    435,
                                    true);
                        canvas.Rect(467,
                                    276,
                                    436 * enemy.health / enemy.maximumHealth,
                                    5,
                                    Ink(194, 74, 95));
                    }
                }
            }

            void DrawScreenLayer(ScreenLayer layer)
            {
                for (const auto& entry : world.Scene().OfType(std::type_index(typeid(ScreenActor))))
                {
                    const auto& actor = static_cast<const ScreenActor&>(*entry.second);
                    if (actor.layer != layer || !world.Scene().Visible(actor.Id()))
                        continue;
                    if (layer == ScreenLayer::Atmosphere)
                        DrawAtmosphere();
                    else
                    {
                        DrawLabels();
                        DrawUI();
                    }
                }
            }

            void DrawLabels()
            {
                for (std::size_t i = 0; i < world.society.citizens.size(); ++i)
                {
                    const auto& citizen = world.society.citizens[i];
                    if (Distance(citizen.position, world.Player().WorldPosition()) > 5)
                        continue;
                    const auto p = Project(citizen.position);
                    canvas.Text(p.x - 52,
                                p.y - 69 * zoom,
                                world.society.Name(i) + L" · " +
                                    SettlementWorld::ActivityName(citizen.activity),
                                12,
                                citizen.health > 0 ? Ink(201, 205, 174) : Ink(142, 139, 135),
                                190);
                }
                for (int town = 0; town < 2; ++town)
                {
                    const auto p = Project(SettlementWorld::Market(town));
                    if (OnScreen(p))
                        canvas.Text(p.x - 65,
                                    p.y - 86 * zoom,
                                    SettlementWorld::TownName(town),
                                    14,
                                    Ink(224, 191, 131),
                                    210);
                }
                world.Scene().VisitVisible(
                    [&](const Actor& actor, const Position& position)
                    {
                        const auto npc = dynamic_cast<const SceneryActor*>(&actor);
                        if (!npc || Distance(position, world.Player().WorldPosition()) >= 5)
                            return;
                        const auto p = Project(position);
                        if (npc->kind == SceneryKind::Guide)
                            canvas.Text(p.x - 51,
                                        p.y - 65 * zoom,
                                        L"라우 · 모닥불지기",
                                        14,
                                        Ink(213, 196, 148),
                                        150);
                        else if (npc->kind == SceneryKind::Echo)
                            canvas.Text(p.x - 38,
                                        p.y - 61 * zoom,
                                        L"계승자 " + std::to_wstring(npc->record + 1),
                                        14,
                                        MoodColor(world.echoes[npc->record].inherited.Mood()),
                                        180);
                    });
            }

            void Panel(float x, float y, float w, float h)
            {
                canvas.Rect(x, y, w, h, Ink(11, 21, 26, .94f));
                canvas.Rect(x, y, 3, h, Ink(153, 129, 85, .8f));
                canvas.Rect(x + 3, y, w - 3, 1, Ink(100, 112, 105, .4f));
            }

            void DrawSocietyUI()
            {
                const auto& society = world.society;
                Panel(30, 157, 360, 470);
                canvas.Text(48,
                            168,
                            L"N 주민 현황 · 생존 " + std::to_wstring(society.Living()) + L" / " +
                                std::to_wstring(society.citizens.size()),
                            19,
                            Ink(224, 207, 160),
                            325,
                            true);
                canvas.Text(48,
                            203,
                            L"소지금 " + std::to_wstring(society.playerCoins) + L" · 물품 " +
                                std::to_wstring(society.playerGoods) +
                                (society.pk ? L" · PK ON" : L" · PK OFF"),
                            15,
                            society.pk ? Ink(231, 134, 107) : Ink(160, 203, 177),
                            325);
                canvas.Text(48,
                            229,
                            L"수배 " + std::to_wstring(society.playerCrime) + L" · 사건 " +
                                std::to_wstring(society.history.size()) + L" · PgUp/PgDn",
                            14,
                            Ink(175, 184, 178),
                            325);
                const std::size_t first = std::size_t(citizenPage) * 12;
                for (std::size_t i = first; i < (std::min)(first + 12, society.citizens.size());
                     ++i)
                {
                    const auto& c = society.citizens[i];
                    canvas.Text(48,
                                263 + float(i - first) * 23,
                                society.Name(i) + L" · " +
                                    SettlementWorld::ActivityName(c.activity) + L" · " +
                                    std::to_wstring(int(c.health)) + L"HP / " +
                                    std::to_wstring(c.coins) + L"전",
                                13,
                                c.health > 0 ? Ink(192, 198, 177) : Ink(132, 118, 111),
                                325);
                }
                const int town = SettlementWorld::TownAt(world.Player().WorldPosition());
                canvas.Text(48,
                            555,
                            town >= 0 ? SettlementWorld::TownName(town) : L"야외 · 사냥터와 교역로",
                            15,
                            Ink(225, 190, 133),
                            325);
                if (town >= 0)
                    canvas.Text(48,
                                584,
                                L"시장 재고 " + std::to_wstring(society.towns[town].stock) +
                                    L" · 매입 " + std::to_wstring(society.Price(town)) +
                                    L" / 판매 " + std::to_wstring(society.Price(town) + 2),
                                13,
                                Ink(174, 188, 173),
                                325);
                else
                    canvas.Text(48,
                                584,
                                L"초록 깃발: 사냥터 · 붉은 원: 교전 중",
                                13,
                                Ink(174, 188, 173),
                                325);
                Panel(982, 176, 268, 370);
                const int nearestCitizenIndex = society.Nearest(world.Player().WorldPosition(), 6);
                if (nearestCitizenIndex >= 0)
                {
                    const auto& c = society.citizens[nearestCitizenIndex];
                    canvas.Text(999,
                                190,
                                society.Name(nearestCitizenIndex) + L" · " +
                                    SettlementWorld::JobName(c.profession),
                                17,
                                Ink(225, 202, 151),
                                235,
                                true);
                    canvas.Text(
                        999,
                        235,
                        L"목표: " + std::wstring(SettlementWorld::AmbitionName(c.ambition)) +
                            L"\n거점: " + SettlementWorld::TownName(c.home) + L"\n체력 " +
                            std::to_wstring(int(c.health)) + L" / " +
                            std::to_wstring(int(c.maximumHealth)) + L"\n자산 " +
                            std::to_wstring(c.coins) + L" · 물품 " + std::to_wstring(c.goods) +
                            L"\n깨달음 " + std::to_wstring(int(c.insight)) + L" · 약탈 가중치 " +
                            std::to_wstring(int(c.weights[1] * 100)) + L"%" + L"\n신뢰 " +
                            std::to_wstring(int(c.relationship[0])) + L" / 원한 " +
                            std::to_wstring(int(c.relationship[3])),
                        14,
                        Ink(184, 198, 183),
                        235);
                }
                else
                    canvas.Text(999,
                                192,
                                L"주변 6칸 안에 살아 있는 주민이 없습니다.",
                                16,
                                Ink(184, 198, 183),
                                230);
                canvas.Text(999,
                            468,
                            society.ledger == 2   ? L"장부 공개: 완료 · 영속 기록"
                            : society.ledger == 1 ? L"장부 확보: 공개 여부 확인"
                                                  : L"방앗간 마을에서 장부를 찾으세요.",
                            14,
                            Ink(187, 174, 208),
                            235);
                if (!society.history.empty())
                {
                    Panel(420, 568, 534, 79);
                    canvas.Text(438, 578, L"최근 세계 기록", 14, Ink(224, 203, 160), 495);
                    canvas.Text(438,
                                606,
                                society.EventText(society.history.back()),
                                14,
                                Ink(182, 196, 181),
                                495);
                }
            }

            void DrawUI()
            {
                DrawCombatUI();
                if (societyPanel && !journal && !world.dialogueOpen)
                    DrawSocietyUI();
                Panel(30, 28, 360, 106);
                canvas.Text(50, 40, L"재의 계보", 29, Ink(233, 219, 184), 320, true);
                canvas.Text(51, 83, L"에르디아 · 두 마을과 독립된 삶", 15, Ink(152, 173, 168), 310);
                canvas.Text(51,
                            108,
                            L"2026GSE01  /  하나의 죽음, 하나의 생명",
                            12,
                            Ink(132, 143, 133),
                            320);
                Panel(420, 28, 534, 106);
                const auto& fx = post.settings;
                const std::wstring status = !post.Ready() ? L"후처리 초기화 실패 · 기본 렌더링"
                                            : fx.enabled  ? L"HDR 후처리 켜짐"
                                                          : L"후처리 꺼짐 · 기본 렌더링";
                canvas.Text(438, 40, L"F6  " + status, 17, Ink(211, 196, 159), 505);
                canvas.Text(438,
                            72,
                            std::wstring(L"F7 블룸 ") + (fx.bloom ? L"ON" : L"OFF") +
                                L"   F8 비네트 " + (fx.vignette ? L"ON" : L"OFF") +
                                L"   F9 가장자리 블러 " + (fx.edgeBlur ? L"ON" : L"OFF"),
                            13,
                            Ink(153, 174, 172),
                            505);
                const int exposureTenths = int(std::round(fx.exposure * 10));
                canvas.Text(438,
                            103,
                            L"[ / ] 노출 " + std::to_wstring(exposureTenths / 10) + L"." +
                                std::to_wstring(exposureTenths % 10) + L"  ·  UI는 후처리 제외",
                            13,
                            Ink(132, 150, 147),
                            505);
                Panel(982, 28, 268, 134);
                canvas.Text(1000,
                            40,
                            L"삶 " + std::to_wstring(world.echoes.size() + 1) + L"  ·  계승자 " +
                                std::to_wstring(world.echoes.size()),
                            19,
                            Ink(217, 217, 191),
                            230,
                            true);
                canvas.Text(1000,
                            72,
                            L"체력  " + std::to_wstring(int(world.Player().health)) + L" / " +
                                std::to_wstring(int(world.combat.MaximumHealth())),
                            14,
                            Ink(174, 181, 166),
                            230);
                canvas.Rect(1000, 98, 230, 5, Ink(44, 57, 58));
                canvas.Rect(1000,
                            98,
                            230 * world.Player().health / world.combat.MaximumHealth(),
                            5,
                            Ink(215, 160, 90));
                canvas.Text(1000,
                            114,
                            std::wstring(L"현재 감정 · ") + MoodNames[world.feeling],
                            16,
                            MoodColor(world.feeling),
                            230);
                if (world.NearestFire() < 2.5f && !world.dialogueOpen)
                    canvas.Text(515,
                                466,
                                L"E를 누르고 있으면 불 곁에서 쉽니다",
                                15,
                                Ink(229, 187, 120),
                                320);
                Panel(30, 668, 1220, 104);
                canvas.Text(50, 681, world.notice, 17, Ink(216, 208, 180), 1170);
                canvas.Text(
                    50,
                    719,
                    L"WASD 이동 · Space 달리기 · F 대화 / 게시판 · B 구매 · V 판매 · H 치료/벌금 · P PK · X NPC 공격",
                    15,
                    Ink(164, 187, 183),
                    1150);
                canvas.Text(
                    50,
                    746,
                    L"N 주민 현황/전투 현황 · E 모닥불 회복 · T 자동 사격 · R 사거리 · K 죽음 · J 기록 · F5 저장 · Esc 종료",
                    13,
                    Ink(123, 146, 147),
                    1150);
                if (journal && !world.dialogueOpen)
                {
                    Panel(30, 157, 380, 390);
                    canvas.Text(50, 175, L"삶의 기록", 23, Ink(219, 204, 171), 330, true);
                    canvas.Text(50,
                                216,
                                L"걷기 " + std::to_wstring(int(world.life.walking)) +
                                    L"초 / 달리기 " + std::to_wstring(int(world.life.running)) +
                                    L"초",
                                16,
                                Ink(176, 192, 184),
                                330);
                    canvas.Text(50,
                                246,
                                L"휴식 " + std::to_wstring(int(world.life.resting)) + L"초 · " +
                                    PatternNames[world.life.Pattern()],
                                16,
                                Ink(176, 192, 184),
                                330);
                    canvas.Text(50,
                                278,
                                std::wstring(L"이번 삶의 짙은 감정: ") +
                                    MoodNames[world.life.Mood()],
                                16,
                                MoodColor(world.life.Mood()),
                                330);
                    canvas.Text(50,
                                309,
                                L"지역 (" + std::to_wstring(world.Player().WorldPosition().cx) +
                                    L", " + std::to_wstring(world.Player().WorldPosition().cy) +
                                    L") · 활성 청크 " + std::to_wstring(world.chunks.size()),
                                14,
                                Ink(139, 158, 154),
                                330);
                    const std::wstring mystery =
                        world.mysteryStage == 0
                            ? L"두 번의 죽음 뒤, 불씨지기에게 다시 말을 걸어 보세요."
                        : world.mysteryStage == 1
                            ? L"묘비와 폐탑의 문양이 닮았습니다. 시작 모닥불 오른쪽의 탑에 다가가 F로 조사하세요."
                            : L"폐탑과 묘비에서 같은 문양을 확인했습니다. 누가 먼저 남긴 것일까요?";
                    canvas.Text(50, 352, mystery, 17, Ink(198, 185, 153), 330);
                    if (!world.echoes.empty())
                    {
                        const auto& last = world.echoes.back();
                        canvas.Text(50,
                                    445,
                                    L"마지막 죽음: 지역 (" + std::to_wstring(last.birth.cx) +
                                        L", " + std::to_wstring(last.birth.cy) + L") · 거리 " +
                                        std::to_wstring(int(
                                            Distance(last.birth, world.Player().WorldPosition()))),
                                    14,
                                    Ink(141, 169, 174),
                                    330);
                    }
                    canvas.Text(50,
                                507,
                                L"대화: 로컬 사실 / 주민: 목표 기반 행동",
                                12,
                                Ink(121, 144, 143),
                                330);
                }
                if (world.dialogueOpen)
                {
                    Panel(190, 370, 900, 274);
                    canvas.Text(215, 389, world.dialogueName, 23, Ink(231, 196, 133), 845, true);
                    canvas.Text(215, 431, world.dialogueText, 19, Ink(211, 218, 204), 840);
                    canvas.Text(
                        215,
                        563,
                        world.society.speaker >= 0
                            ? L"1 물품 기부 (1개)      2 알려진 단서 / 방앗간 장부      3 삶의 목표 묻기"
                            : L"1 희망을 믿어요.       2 잃어버린 것이 슬퍼요.       3 이 운명에 분노해요.",
                        16,
                        Ink(228, 197, 147),
                        850);
                    canvas.Text(
                        215,
                        614,
                        L"F / Esc 닫기 · 대화 중에도 주민은 활동합니다. 위협이 있으면 대화를 닫고 이동하세요.",
                        13,
                        Ink(134, 158, 159),
                        840);
                }
                if (world.deathEffect > 0)
                {
                    const float alpha = std::min(1.0f, world.deathEffect);
                    canvas.Rect(0, 0, 1280, 800, Ink(6, 12, 18, .85f * alpha));
                    canvas.Text(430,
                                324,
                                L"하나의 죽음, 하나의 생명",
                                32,
                                Ink(230, 217, 185, alpha),
                                650,
                                true);
                    canvas.Text(432,
                                381,
                                L"당신이 남긴 삶을 품고, 누군가 눈을 뜹니다.",
                                19,
                                Ink(166, 190, 185, alpha),
                                620);
                }
                if (!world.storageError.empty())
                {
                    Panel(270, 176, 740, 85);
                    canvas.Text(290, 189, world.storageError, 16, Ink(241, 153, 132), 700);
                }
            }

            void Display()
            {
                FrameProfiler::Get().BeginFrame();
                FrameProfiler::Get().SceneState(world.Scene().Size(),
                                                world.chunks.size(),
                                                world.combat.enemies.size(),
                                                world.combat.projectiles.size(),
                                                world.combat.drops.size(),
                                                canvas.UnifiedBatching(),
                                                post.Ready() && post.settings.enabled,
                                                post.settings.bloom,
                                                post.settings.edgeBlur);
                // Flush every batch before changing targets; UI and names stay outside the effects.
                canvas.Flush();
                const bool hdr = post.BeginScene();
                canvas.SetLinearOutput(hdr);
                canvas.Begin();
                {
                    ScopedCpuTime time(CpuStage::World);
                    DrawWorld();
                    canvas.Flush();
                }
                if (hdr)
                {
                    ScopedCpuTime time(CpuStage::Post);
                    post.Composite();
                }
                canvas.SetLinearOutput(false);
                {
                    ScopedCpuTime time(CpuStage::UI);
                    DrawScreenLayer(ScreenLayer::Interface);
                    canvas.Flush();
                }
                FrameProfiler::Get().EndRendering();
                glutSwapBuffers();
                FrameProfiler::Get().EndFrame();
            }

            void Tick()
            {
                const unsigned now = static_cast<unsigned>(glutGet(GLUT_ELAPSED_TIME));
                const float dt = std::min(.05f, (now - lastTick) * .001f);
                lastTick = now;
                {
                    ScopedCpuTime time(CpuStage::Update);
                    world.Update(dt,
                                 visible ? float(keys['d']) - float(keys['a']) : 0,
                                 visible ? float(keys['s']) - float(keys['w']) : 0,
                                 visible && keys[' '],
                                 visible && keys['e']);
                }
                monitor.Update(world);
                glutPostRedisplay();
            }

            void Key(unsigned char input, bool down)
            {
                const unsigned char key = input >= 'A' && input <= 'Z' ? input - 'A' + 'a' : input;
                if (down && keys[key])
                    return;
                keys[key] = down;
                if (!down)
                    return;
                if (key == 27)
                {
                    if (world.dialogueOpen)
                        world.CloseDialogue();
                    else if (!world.SaveEnabled() || world.Save())
                        glutLeaveMainLoop();
                }
                if (world.deathEffect > 0)
                    return;
                if (key == 'n')
                    societyPanel = !societyPanel;
                if (key == 'p')
                {
                    world.society.pk = !world.society.pk;
                    world.notice =
                        world.society.pk
                            ? L"PK 모드 ON · X로 NPC 공격. 사망과 관계 변화는 되돌아오지 않습니다."
                            : L"PK 모드 OFF · 자동 사격은 야생 적만 공격합니다.";
                }
                if (key == 'x')
                    world.society.PlayerAttack(world);
                if (key == 'b')
                    world.society.PlayerTrade(world, true);
                if (key == 'v')
                    world.society.PlayerTrade(world, false);
                if (key == 'h')
                    world.society.PlayerRest(world);
                if (key == 'f')
                    world.Interact();
                if (key >= '1' && key <= '3')
                    world.Choose(key - '1');
                if (key == 'k')
                    world.Die();
                if (key == 'j')
                    journal = !journal;
                if (key == 't')
                    world.combat.autoAttack = !world.combat.autoAttack;
                if (key == 'r')
                    showRange = !showRange;
                if (key == '+' || key == '=')
                    zoom = std::min(1.5f, zoom + .1f);
                if (key == '-')
                    zoom = std::max(.8f, zoom - .1f);
                if (key == '[')
                    post.settings.exposure = std::max(.2f, post.settings.exposure - .1f);
                if (key == ']')
                    post.settings.exposure = std::min(3.f, post.settings.exposure + .1f);
                if (key == '+' || key == '=' || key == '-' || key == '[' || key == ']')
                    PerformanceLog::Get().Event("view zoom=" + std::to_string(zoom) + " exposure=" +
                                                std::to_string(post.settings.exposure));
            }

            void Special(int key)
            {
                if (key == GLUT_KEY_PAGE_UP)
                    citizenPage = (std::max)(0, citizenPage - 1);
                if (key == GLUT_KEY_PAGE_DOWN)
                    citizenPage =
                        (std::min)((std::max)(0, (int(world.society.citizens.size()) - 1) / 12),
                                   citizenPage + 1);
                if (key == GLUT_KEY_F5 && world.Save())
                    world.notice = L"삶의 기록을 저장했습니다.";
                if (key == GLUT_KEY_F6)
                    post.settings.enabled = !post.settings.enabled;
                if (key == GLUT_KEY_F7)
                    post.settings.bloom = !post.settings.bloom;
                if (key == GLUT_KEY_F8)
                    post.settings.vignette = !post.settings.vignette;
                if (key == GLUT_KEY_F9)
                    post.settings.edgeBlur = !post.settings.edgeBlur;
                if (key == GLUT_KEY_F10)
                    canvas.SetUnifiedBatching(!canvas.UnifiedBatching());
                if (key >= GLUT_KEY_F6 && key <= GLUT_KEY_F9)
                    PerformanceLog::Get().Event(
                        "post_settings enabled=" + std::to_string(post.settings.enabled) +
                        " bloom=" + std::to_string(post.settings.bloom) +
                        " vignette=" + std::to_string(post.settings.vignette) +
                        " edge_blur=" + std::to_string(post.settings.edgeBlur));
            }

            void Close()
            {
                if (!running)
                    return;
                running = false;
                monitor.Stop();
                if (world.SaveEnabled() && !world.Save())
                    MessageBoxW(nullptr,
                                world.storageError.c_str(),
                                L"2026GSE01 · 저장 실패",
                                MB_OK | MB_ICONWARNING);
                canvas.Shutdown();
                post.Shutdown();
                PerformanceLog::Get().Event("normal_shutdown");
                PerformanceLog::Get().Shutdown();
            }
        };

        Application* app = nullptr;

        void Timer(int)
        {
            if (!app || !app->running)
                return;
            app->Tick();
            glutTimerFunc(16, Timer, 0);
        }
    }
}

int RunPrototype(int argc, char** argv)
{
    using namespace prototype;
    if (argc > 1 && std::string(argv[1]) == "--check-level1")
        return RunLevelOneChecks();
    if (argc > 1 && std::string(argv[1]) == "--check-scenegraph")
        return RunSceneGraphChecks();
    if (argc > 1 && std::string(argv[1]) == "--check-profiler")
        return RunFrameProfilerChecks();
    if (argc > 1 && std::string(argv[1]) == "--check-renderer")
        return RunRendererChecks();
    if (argc > 1 && std::string(argv[1]) == "--check-settlements")
        return RunSettlementChecks();
    glutInit(&argc, argv);
    glutInitContextVersion(3, 3);
    glutInitContextProfile(GLUT_CORE_PROFILE);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA);
    glutInitWindowSize(1280, 800);
    glutInitWindowPosition(70, 40);
    glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE, GLUT_ACTION_GLUTMAINLOOP_RETURNS);
    const int window = glutCreateWindow("2026GSE01 - Ashes and Embers");
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK || !GLEW_VERSION_3_3)
    {
        fprintf(stderr, "OpenGL 3.3 initialization failed. Check your graphics driver.\n");
        glutDestroyWindow(window);
        return 1;
    }
    while (glGetError() != GL_NO_ERROR)
    {
    }
    Application instance;
    FrameProfiler::Get().InitializeLogging();
    PerformanceLog::Get().Event("compiled=" __DATE__ " " __TIME__);
    const auto gpu = glGetString(GL_RENDERER);
    const auto vendor = glGetString(GL_VENDOR);
    const auto version = glGetString(GL_VERSION);
    PerformanceLog::Get().Event(
        std::string("gpu=") + (gpu ? reinterpret_cast<const char*>(gpu) : "unknown") +
        " vendor=" + (vendor ? reinterpret_cast<const char*>(vendor) : "unknown") +
        " opengl=" + (version ? reinterpret_cast<const char*>(version) : "unknown"));
#ifdef _DEBUG
    PerformanceLog::Get().Event("build=Debug timer_ms=16 internal_resolution=1280x800");
#else
    PerformanceLog::Get().Event("build=Release timer_ms=16 internal_resolution=1280x800");
#endif
    app = &instance;
    if (!app->canvas.Initialize())
    {
        PerformanceLog::Get().Event("startup_failed canvas_initialization");
        PerformanceLog::Get().Shutdown();
        app->canvas.Shutdown();
        app = nullptr;
        glutDestroyWindow(window);
        return 1;
    }
    app->canvas.Resize(1280, 800);
    app->canvas.Begin();
    app->canvas.Text(0, 0, L"한글 출력 확인", 16, Ink(255, 255, 255));
    if (app->canvas.TextFailed())
    {
        PerformanceLog::Get().Event("startup_failed korean_text");
        PerformanceLog::Get().Shutdown();
        MessageBoxW(nullptr,
                    L"한국어 글꼴 텍스처를 만들 수 없습니다. Windows 글꼴 환경을 확인하세요.",
                    L"2026GSE01",
                    MB_OK | MB_ICONERROR);
        app->canvas.Shutdown();
        app = nullptr;
        glutDestroyWindow(window);
        return 2;
    }
    app->canvas.Flush();
    app->post.Initialize(); // Failure falls back to the original path, shown in the HUD.
    app->world.InitializeStorage();
    app->world.Load();
    PerformanceLog::Get().Event("world_seed=" + std::to_string(app->world.combat.seed));
    app->world.Stream();
    if (!app->world.CanOccupy(app->world.Player().WorldPosition()))
    {
        app->world.Player().SetWorldPosition(Position{});
        app->world.Stream();
        app->world.notice = L"저장 위치가 장애물과 겹쳐 시작 모닥불로 이동했습니다.";
    }
    app->lastTick = static_cast<unsigned>(glutGet(GLUT_ELAPSED_TIME));
    if (app->monitor.Start())
        app->monitor.Update(app->world);
    glutIgnoreKeyRepeat(1);
    glutDisplayFunc(
        []
        {
            if (app && app->running)
                app->Display();
        });
    glutReshapeFunc(
        [](int w, int h)
        {
            if (app)
                app->canvas.Resize(w, h);
        });
    glutKeyboardFunc(
        [](unsigned char k, int, int)
        {
            if (app)
                app->Key(k, true);
        });
    glutKeyboardUpFunc(
        [](unsigned char k, int, int)
        {
            if (app)
                app->Key(k, false);
        });
    glutSpecialFunc(
        [](int k, int, int)
        {
            if (app)
                app->Special(k);
        });
    glutEntryFunc(
        [](int state)
        {
            if (app && state == GLUT_LEFT)
                app->keys.fill(false);
        });
    glutVisibilityFunc(
        [](int state)
        {
            if (app)
            {
                app->visible = state == GLUT_VISIBLE;
                FrameProfiler::Get().Reset();
                app->keys.fill(false);
            }
        });
    glutCloseFunc(
        []
        {
            if (app)
                app->Close();
        });
    glutTimerFunc(16, Timer, 0);
    glutMainLoop();
    // freeglut invokes Close while the context still exists, including Escape exit.
    app = nullptr;
    return 0;
}
