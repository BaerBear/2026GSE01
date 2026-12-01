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
#include "TownSceneryRenderer.h"
#include "ArtLibrary.h"
#include "GpuModelRenderer.h"
#include <Windows.h>
#include <timeapi.h>
#define GLFW_INCLUDE_NONE
#define GLFW_DLL
#include <GLFW/glfw3.h>
#include <iostream>
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <string>
#include <utility>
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

        constexpr int InitialWidth = 1280;
        constexpr int InitialHeight = 800;
        constexpr double FrameInterval = .016;

        class Application
        {
        public:
            SceneCanvas canvas;
            PostProcessor post;
            PrototypeWorld world;
            WorldMonitor monitor;
            ArtLibrary art;
            GpuModelRenderer models;
            bool artPreview = true;
            std::array<bool, GLFW_KEY_LAST + 1> keys{};
            float zoom = 1.0f;
            bool journal = false;
            bool skillsOpen = false;
            int selectedSkill = 0, selectedBranch = 1;
            std::wstring pagedDialogue;
            std::vector<std::wstring> dialoguePages;
            std::size_t dialoguePage = 0;
            bool showRange = false;
            std::wstring activeNotice;
            double noticeUntil = 0;
            bool focused = false;
            bool iconified = false;
            bool savedOnExit = false;
            int framebufferWidth = 0;
            int framebufferHeight = 0;
            bool resizePending = false;

            struct GroundLight
            {
                Position position;
                float radius, strength;
                Color color;
            };

            std::vector<GroundLight> groundLights;

            struct HealthBar
            {
                Vec2 origin;
                float width, fraction;
                Color color;
            };

            std::vector<HealthBar> healthBars;

            float LightFlicker() const
            {
                const float t = float(std::fmod(world.clock, 100.0));
                return 1.f + .045f * std::sin(t * 6.1f) + .025f * std::sin(t * 9.7f + 1.3f);
            }

            void GatherGroundLights()
            {
                groundLights.clear();
                for (const auto& entry :
                     world.Scene().OfType(std::type_index(typeid(SceneryActor))))
                {
                    const auto& actor = static_cast<const SceneryActor&>(*entry.second);
                    if (actor.kind != SceneryKind::Fire && actor.kind != SceneryKind::House &&
                        actor.kind != SceneryKind::Market && actor.kind != SceneryKind::Shrine)
                        continue;
                    if (!world.Scene().Visible(actor.Id()))
                        continue;
                    const auto position = actor.WorldPosition();
                    if (Distance(position, world.Player().WorldPosition()) > 16)
                        continue;
                    const bool fire = actor.kind == SceneryKind::Fire;
                    if (actor.kind == SceneryKind::Shrine)
                    {
                        const int town = SettlementWorld::TownAt(position);
                        if (town >= 0 && world.society.towns[town].restored)
                            groundLights.push_back({position, 2.5f, .1f, Ink(235, 203, 130)});
                    }
                    else
                        groundLights.push_back({position,
                                                fire ? 3.4f : 1.5f,
                                                (fire ? .2f : .065f) * LightFlicker(),
                                                Ink(255, 177, 87)});
                }
                groundLights.push_back({world.Player().WorldPosition(),
                                        1.7f,
                                        .09f * LightFlicker(),
                                        Ink(255, 191, 103)});
            }

            Color IlluminateGround(Color ground, const Position& position) const
            {
                for (const auto& light : groundLights)
                {
                    const double dx = double(position.cx - light.position.cx) * ChunkSize +
                                      position.x - light.position.x;
                    const double dy = double(position.cy - light.position.cy) * ChunkSize +
                                      position.y - light.position.y;
                    const double radiusSquared = light.radius * light.radius;
                    const double distanceSquared = dx * dx + dy * dy;
                    if (distanceSquared >= radiusSquared)
                        continue;
                    const float falloff = 1.f - float(distanceSquared / radiusSquared);
                    const float amount = falloff * falloff * light.strength;
                    ground.r += light.color.r * amount;
                    ground.g += light.color.g * amount;
                    ground.b += light.color.b * amount;
                }
                return ground;
            }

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
                return {640.0f + float(dx - dy) * TileHalfWidth * zoom,
                        398.0f + float(dx + dy) * TileHalfHeight * zoom};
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
                // The emission's tight and wide halos are generated by the HDR bloom pass.
                const float energy = LightFlicker();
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
                                Light(Ink(222, 109, 44, .95f), 2.5f * energy));
                canvas.Triangle({p.x - 6 * s, p.y},
                                {p.x + 7 * s, p.y},
                                {p.x - flicker * s, p.y - 25 * s},
                                Light(Ink(255, 194, 86), 4.5f * energy));
                canvas.Triangle({p.x - 3 * s, p.y},
                                {p.x + 4 * s, p.y},
                                {p.x + 2 * s, p.y - 16 * s},
                                Light(Ink(255, 230, 149), 6 * energy));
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
                    canvas.Rect(p.x + 10 * s, p.y - 26 * s, 8 * s, 10 * s, Ink(70, 64, 46));
                    canvas.Rect(p.x + 11 * s,
                                p.y - 25 * s,
                                6 * s,
                                8 * s,
                                Light(Ink(230, 179, 92), 3.8f * LightFlicker()));
                    canvas.Line({p.x + 13 * s, p.y - 23 * s},
                                {p.x + 13 * s, p.y - 19 * s},
                                s,
                                Light(Ink(255, 233, 175), 5 * LightFlicker()));
                }
                if (player)
                    canvas.Oval({p.x, p.y + 2 * s}, 3 * s, 1.5f * s, Ink(215, 193, 133));
            }

            void DrawGround(const SceneryActor& actor, Position position)
            {
                const auto p = Project(position);
                const bool road = actor.road;
                const auto& theme = GetTownTheme(actor.town);
                auto palette = actor.surface == SurfaceStyle::Water ? TownRgb{36, 68, 78}
                               : road                               ? theme.road
                                                                    : theme.ground;
                if (!road && actor.town < 0)
                {
                    if (actor.surface == SurfaceStyle::Ash)
                        palette = {65, 54, 51};
                    else if (actor.surface == SurfaceStyle::Moss)
                        palette = {46, 60, 44};
                    else
                        palette = {58, 66, 47};
                }
                const float fade = std::max(
                    .45f, 1.0f - Distance(position, world.Player().WorldPosition()) * .016f);
                const Color ground = IlluminateGround(
                    Dim(Ink(palette.r, palette.g, palette.b), actor.tone * fade), position);
                canvas.Quad({p.x, p.y - TileHalfHeight * zoom},
                            {p.x + TileHalfWidth * zoom, p.y},
                            {p.x, p.y + TileHalfHeight * zoom},
                            {p.x - TileHalfWidth * zoom, p.y},
                            ground);
                const auto hash = actor.variation;
                auto point = [&](float x, float y)
                {
                    return Vec2{p.x + (x - y) * TileHalfWidth * zoom,
                                p.y + (x + y) * TileHalfHeight * zoom};
                };
                if (actor.surface == SurfaceStyle::Water)
                {
                    const float phase =
                        float(std::fmod(world.clock, 100.0)) * .7f + float(hash % 11);
                    for (int i = 0; i < 2; ++i)
                    {
                        const float y = (i * 6 - 3 + std::sin(phase + i) * 1.5f) * zoom;
                        canvas.Line({p.x - 12 * zoom, p.y + y},
                                    {p.x + 9 * zoom, p.y + y - 3 * zoom},
                                    zoom,
                                    Ink(110, 167, 180, .42f));
                    }
                    return;
                }
                if (actor.town >= 0)
                {
                    const auto seam = Dim(ground, .68f);
                    if (road && (actor.surface == SurfaceStyle::Flagstone ||
                                 actor.surface == SurfaceStyle::Ash))
                    {
                        canvas.Line(point(-.5f, 0), point(.5f, 0), zoom, seam);
                        canvas.Line(point(0, -.5f), point(0, .5f), zoom, seam);
                    }
                    else if (road && actor.surface == SurfaceStyle::Boardwalk)
                    {
                        for (float offset : {-.28f, .05f, .38f})
                            canvas.Line(point(-.48f, offset), point(.48f, offset), zoom, seam);
                    }
                    if (actor.surface == SurfaceStyle::Straw && hash % 2 == 0)
                    {
                        canvas.Line(
                            point(-.22f, .18f), point(.2f, .1f), zoom, Ink(132, 121, 78, .6f));
                        canvas.Line(
                            point(-.1f, -.2f), point(.13f, .12f), zoom, Ink(121, 110, 72, .6f));
                    }
                    if (actor.surface == SurfaceStyle::Moss && hash % 3 == 0)
                        canvas.Oval({p.x - 5 * zoom, p.y + 2 * zoom},
                                    9 * zoom,
                                    3 * zoom,
                                    Ink(79, 108, 76, .38f));
                    if (actor.surface == SurfaceStyle::RedGravel && hash % 2 == 0)
                        canvas.Triangle(point(-.17f, .1f),
                                        point(.05f, -.08f),
                                        point(.15f, .2f),
                                        Ink(135, 92, 73, .55f));
                    if (actor.surface == SurfaceStyle::Ash && hash % 4 == 0)
                    {
                        canvas.Line(point(-.35f, .15f), point(0, 0), zoom, seam);
                        canvas.Line(point(0, 0), point(.2f, -.3f), zoom, seam);
                    }
                    if (actor.boundary && !road)
                    {
                        const auto trim = Ink(theme.boundary.r, theme.boundary.g, theme.boundary.b);
                        if (position.x < 1 || position.x >= ChunkSize - 1)
                            canvas.Line(point(position.x < 1 ? .5f : -.5f, -.5f),
                                        point(position.x < 1 ? .5f : -.5f, .5f),
                                        2 * zoom,
                                        trim);
                        if (position.y < 1 || position.y >= ChunkSize - 1)
                            canvas.Line(point(-.5f, position.y < 1 ? .5f : -.5f),
                                        point(.5f, position.y < 1 ? .5f : -.5f),
                                        2 * zoom,
                                        trim);
                    }
                }
                if (hash % 3 == 0)
                    canvas.Line({p.x - 6 * zoom, p.y + 2 * zoom},
                                {p.x + 7 * zoom, p.y - 2 * zoom},
                                zoom,
                                Dim(ground, .75f));
                if (actor.cover != GroundCover::None)
                    DrawGroundCover(actor.cover, p, hash);
                else if (actor.town >= 0 && !road && hash % 4 == 0)
                {
                    canvas.Line(
                        {p.x, p.y}, {p.x - 3 * zoom, p.y - 5 * zoom}, zoom, Ink(59, 70, 59, .7f));
                    canvas.Line(
                        {p.x, p.y}, {p.x + 2 * zoom, p.y - 7 * zoom}, zoom, Ink(63, 75, 63, .7f));
                }
            }

            void DrawGroundCover(GroundCover cover, Vec2 p, std::uint64_t hash)
            {
                const float side = hash % 2 == 0 ? -1.f : 1.f;
                if (cover == GroundCover::Fern)
                {
                    for (int blade = -2; blade <= 2; ++blade)
                    {
                        const Vec2 tip{p.x + side * blade * 4 * zoom,
                                       p.y - (10 - std::abs(blade) * 2) * zoom};
                        canvas.Triangle(p,
                                        tip,
                                        {tip.x + 2 * zoom, tip.y + 4 * zoom},
                                        Ink(91, 121, 71, .86f));
                    }
                    return;
                }
                const bool flowers = cover == GroundCover::Flowers;
                for (int stem = -1; stem <= 1; ++stem)
                {
                    const Vec2 foot{p.x + side * stem * 5 * zoom, p.y + std::abs(stem) * 2 * zoom};
                    const Vec2 tip{foot.x + side * zoom,
                                   foot.y - (7 - std::abs(stem) * 2) * zoom};
                    canvas.Line(foot, tip, zoom, flowers ? Ink(94, 113, 70) : Ink(145, 117, 92));
                    if (flowers)
                        canvas.Oval(tip, 1.8f * zoom, 1.5f * zoom, Ink(198, 169, 118, .9f));
                    else
                        canvas.Oval(tip, 3 * zoom, 1.5f * zoom, Ink(154, 102, 89, .95f));
                }
            }

            void DrawShot(const ProjectileActor& shot, Position position)
            {
                const auto p = Project(position);
                Position tail = position;
                tail.x -= shot.dx * .32f;
                tail.y -= shot.dy * .32f;
                const auto t = Project(tail);
                const auto color =
                    Light(shot.enemySource ? Ink(247, 108, 79) : Ink(120, 217, 245), 4);
                canvas.Line({t.x, t.y - 17 * zoom}, {p.x, p.y - 17 * zoom}, 3 * zoom, color);
                canvas.Oval({p.x, p.y - 17 * zoom}, 3 * zoom, 3 * zoom, color);
            }

            void DrawScenery(const SceneryActor& actor, Position position)
            {
                const auto p = Project(position);
                if (artPreview && models.Ready())
                {
                    const ArtAppearance* appearance = nullptr;
                    float scale = 1;
                    const char* mesh = nullptr;
                    switch (actor.kind)
                    {
                    case SceneryKind::House:
                        appearance = art.Building(actor.town);
                        scale = .5f; // Keep the existing one-tile collision footprint.
                        break;
                    case SceneryKind::Tree:
                        mesh = actor.town == 2 || actor.variation % 3 == 0
                                   ? "SM_ER_Tree_Pine_Tall_01"
                                   : "SM_ER_Tree_Broadleaf_01";
                        break;
                    case SceneryKind::Rock:
                        mesh = actor.town == 5 ? "SM_ER_Rock_Red_01" : "SM_ER_Rock_Medium_01";
                        break;
                    case SceneryKind::Ruin:
                        mesh = "SM_ER_Ruin_Tower_01";
                        break;
                    case SceneryKind::WaysideRuin:
                        mesh = "SM_ER_Ruin_Wall_2m_01";
                        scale = .5f;
                        break;
                    case SceneryKind::WaysideSupplies:
                        mesh = "SM_ER_LogPile_01";
                        scale = .65f;
                        break;
                    case SceneryKind::Grave:
                        mesh = "SM_ER_Grave_01";
                        break;
                    case SceneryKind::Market:
                        mesh = "SM_ER_Market_Stall_01";
                        break;
                    case SceneryKind::TownLandmark:
                    {
                        const char* landmarks[] = {"SM_ER_Ruin_Tower_01",
                                                   "SM_ER_Mill_Tower_01",
                                                   "SM_ER_Tree_Pine_Tall_01",
                                                   "SM_ER_Well_01",
                                                   "SM_ER_BellTower_01",
                                                   "SM_ER_Mine_Entrance_01",
                                                   "SM_ER_Ferry_Boat_01"};
                        if (actor.town >= 0 && actor.town < 7)
                            mesh = landmarks[actor.town];
                        break;
                    }
                    case SceneryKind::TownDetail:
                    {
                        const char* details[] = {"SM_ER_LogPile_01",
                                                 "SM_ER_GrainSack_01",
                                                 "SM_ER_Fern_01",
                                                 "SM_ER_Ruin_Wall_2m_01",
                                                 "SM_ER_Flowers_Shelter_01",
                                                 "SM_ER_Rock_Red_01",
                                                 "SM_ER_Crate_01"};
                        if (actor.town >= 0 && actor.town < 7)
                            mesh = details[actor.town];
                        break;
                    }
                    default:
                        break;
                    }
                    if (mesh)
                        appearance = art.Object(mesh);
                    if (appearance &&
                        models.Draw(
                            canvas, *appearance, actor.Id(), position, p, zoom, world.clock, scale))
                        return;
                }
                switch (actor.kind)
                {
                case SceneryKind::Tree:
                    Tree(p, actor.town == 2 || actor.variation % 3 == 0);
                    break;
                case SceneryKind::Rock:
                    Rock(p);
                    break;
                case SceneryKind::Ruin:
                    Ruin(p);
                    break;
                case SceneryKind::WaysideRuin:
                    canvas.Oval(p, 14 * zoom, 5 * zoom, Ink(35, 36, 34, .65f));
                    canvas.Quad({p.x - 12 * zoom, p.y - 8 * zoom},
                                {p.x - 6 * zoom, p.y - 17 * zoom},
                                {p.x + 10 * zoom, p.y - 7 * zoom},
                                {p.x + 10 * zoom, p.y + 2 * zoom},
                                Ink(105, 103, 93));
                    break;
                case SceneryKind::WaysideSupplies:
                    for (int log = 0; log < 3; ++log)
                    {
                        const Vec2 end{p.x + (log - 1) * 4 * zoom, p.y - log * 2 * zoom};
                        canvas.Line({end.x - 10 * zoom, end.y - 4 * zoom}, end, 3 * zoom,
                                    Ink(104, 79, 56));
                        canvas.Oval(end, 1.7f * zoom, 1.5f * zoom, Ink(155, 119, 77));
                    }
                    break;
                case SceneryKind::Fire:
                    Fire(p);
                    break;
                case SceneryKind::House:
                    Building(p, false, actor.town);
                    break;
                case SceneryKind::Market:
                    Building(p, true, actor.town);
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
                case SceneryKind::Soul:
                    DrawSoul(p, actor.record);
                    break;
                case SceneryKind::Fence:
                case SceneryKind::Gate:
                case SceneryKind::TownLandmark:
                case SceneryKind::TownDetail:
                    TownSceneryRenderer(canvas, zoom, float(std::fmod(world.clock, 10000.0)))
                        .Draw(actor, p);
                    break;
                default:
                    break;
                }
            }

            Vec2 BuildingPoint(Vec2 p, float x, float y, float height) const
            {
                // One isometric frame for the footprint, walls, eaves and all attachments.
                const float scale = zoom * TileHalfWidth / 24.f;
                return {p.x + (x - y) * scale, p.y + ((x + y) * .5f - height) * scale};
            }

            void BuildingShadow(Vec2 p, bool market)
            {
                // Ground-only pass: no shadow may be painted over an already drawn actor.
                const Vec2 cast = BuildingPoint(p, 4, 0, 0);
                canvas.Quad(BuildingPoint(cast, -10, -10, 0),
                            BuildingPoint(cast, 10, -10, 0),
                            BuildingPoint(cast, 10, 10, 0),
                            BuildingPoint(cast, -10, 10, 0),
                            Ink(7, 12, 12, .16f));
                canvas.Quad(BuildingPoint(p, -9.6f, -9.6f, 0),
                            BuildingPoint(p, 9.6f, -9.6f, 0),
                            BuildingPoint(p, 9.6f, 9.6f, 0),
                            BuildingPoint(p, -9.6f, 9.6f, 0),
                            Ink(7, 12, 12, .28f));
                if (market)
                    canvas.Quad(BuildingPoint(p, -8, 10, 0),
                                BuildingPoint(p, 8, 10, 0),
                                BuildingPoint(p, 8, 14, 0),
                                BuildingPoint(p, -8, 14, 0),
                                Ink(7, 12, 12, .2f));
            }

            void Building(Vec2 p, bool market, int town)
            {
                const auto& theme = GetTownTheme(town);
                const auto wall = Ink(theme.wall.r, theme.wall.g, theme.wall.b);
                constexpr float halfWidth = 9;
                constexpr float wallHeight = 34;
                constexpr float eaveWidth = halfWidth + 1.5f;
                const auto point = [&](float x, float y, float height)
                {
                    return BuildingPoint(p, x, y, height);
                };
                const auto left = point(-halfWidth, halfWidth, 0);
                const auto front = point(halfWidth, halfWidth, 0);
                const auto right = point(halfWidth, -halfWidth, 0);
                const auto leftTop = point(-halfWidth, halfWidth, wallHeight);
                const auto frontTop = point(halfWidth, halfWidth, wallHeight);
                const auto rightTop = point(halfWidth, -halfWidth, wallHeight);
                canvas.Quad(left, front, frontTop, leftTop, wall);
                canvas.Quad(front, right, rightTop, frontTop, Dim(wall, .7f));
                // Foundation touches the exact same ground plane as the contact shadow.
                canvas.Quad(left, front, point(9, 9, 3), point(-9, 9, 3), Ink(70, 69, 57));
                canvas.Quad(front, right, point(9, -9, 3), point(9, 9, 3), Ink(48, 53, 47));
                canvas.Quad(point(-5, 9, 0),
                            point(1, 9, 0),
                            point(1, 9, 20),
                            point(-5, 9, 20),
                            Ink(39, 39, 31));
                canvas.Line(front, frontTop, 1.5f * zoom, Ink(48, 43, 34));
                // The window follows the right wall plane, not the screen axes.
                canvas.Quad(point(9, -5, 16),
                            point(9, 2, 16),
                            point(9, 2, 25),
                            point(9, -5, 25),
                            Light(Ink(225, 169, 73), 2.6f * LightFlicker()));
                canvas.Line(point(9, -1.5f, 16), point(9, -1.5f, 25), zoom, Ink(69, 57, 37));
                // Two visible hip-roof faces share a ridge and the wall's eave plane.
                const auto apex = point(0, 0, 58);
                const auto leftEave = point(-eaveWidth, eaveWidth, wallHeight);
                const auto frontEave = point(eaveWidth, eaveWidth, wallHeight);
                const auto rightEave = point(eaveWidth, -eaveWidth, wallHeight);
                const auto roofPalette = market ? theme.accent : theme.roof;
                const Color roof = Ink(roofPalette.r, roofPalette.g, roofPalette.b);
                canvas.Triangle(leftEave, apex, frontEave, roof);
                canvas.Triangle(apex, rightEave, frontEave, Dim(roof, .72f));
                canvas.Line(leftEave, frontEave, 1.5f * zoom, Dim(roof, .55f));
                canvas.Line(frontEave, rightEave, 1.5f * zoom, Dim(roof, .48f));
                if (town == 2 || town == 6)
                    canvas.Line(point(-6, 9, 27),
                                point(5, 9, 27),
                                zoom,
                                Ink(theme.accent.r, theme.accent.g, theme.accent.b));
                if (market)
                {
                    for (float x : {-7.f, 7.f})
                        canvas.Line(point(x, 13, 0), point(x, 13, 13), 2 * zoom, Ink(88, 66, 43));
                    canvas.Quad(point(-8, 14, 10),
                                point(8, 14, 10),
                                point(8, 14, 13),
                                point(-8, 14, 13),
                                Ink(105, 78, 47));
                    canvas.Quad(point(-8, 10, 13),
                                point(8, 10, 13),
                                point(8, 14, 13),
                                point(-8, 14, 13),
                                Ink(140, 106, 64));
                    canvas.Oval(point(-4, 12, 16), 3 * zoom, 3 * zoom, Ink(167, 135, 75));
                    canvas.Oval(point(4, 12, 16), 3 * zoom, 3 * zoom, Ink(119, 151, 83));
                }
            }

            void DrawSoul(Vec2 p, std::size_t record)
            {
                if (record >= world.echoes.size())
                    return;
                const float phase =
                    float(std::fmod(world.clock * 1.4 + double(record % 100), 6.2831853));
                const float pulse = .85f + .15f * std::sin(phase);
                const Vec2 center{p.x, p.y - (23 + std::sin(phase) * 4) * zoom};
                canvas.Oval(
                    center, 10 * zoom, 12 * zoom, Light(Ink(108, 184, 217, .12f), 1.3f * pulse));
                const auto tint = MoodColor(world.echoes[record].inherited.Mood());
                for (int i = 3; i >= 1; --i)
                {
                    const Vec2 tail{center.x + std::sin(phase - i * .5f) * i * 1.5f * zoom,
                                    center.y + i * 4 * zoom};
                    canvas.Oval(tail,
                                (4 - i * .6f) * zoom,
                                3 * zoom,
                                Light(Ink(122, 195, 220, .35f - i * .07f), pulse));
                }
                canvas.Oval(center, 4 * zoom, 5 * zoom, Light(Ink(177, 231, 241, .8f), 2 * pulse));
                canvas.Oval({center.x - zoom, center.y - zoom},
                            1.5f * zoom,
                            2 * zoom,
                            Light(tint, 2.8f * pulse));
            }

            void QueueHealthBar(Vec2 feet,
                                float health,
                                float maximumHealth,
                                float size,
                                float height,
                                Color color)
            {
                if (health <= 0 || maximumHealth <= 0)
                    return;
                healthBars.push_back({{feet.x - 14 * size, feet.y - height * size},
                                      28 * size,
                                      std::clamp(health / maximumHealth, 0.f, 1.f),
                                      color});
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
                const auto appearance = artPreview ? art.Resident(c.rosterId, c.heir) : nullptr;
                if (appearance)
                    canvas.Oval(p, 10 * zoom, 4 * zoom, Ink(7, 12, 14, .4f));
                const bool drawn = appearance && models.Draw(canvas,
                                                *appearance,
                                                actor.Id(),
                                                position,
                                                p,
                                                zoom,
                                                world.clock,
                                                1,
                                                false,
                                                &c.attackMotion);
                if (!drawn)
                    Person(p, colors[int(c.profession)], false, c.profession == Profession::Keeper);
                QueueHealthBar(p, c.health, c.maximumHealth, zoom, drawn ? 76.f : 47.f,
                               Ink(105, 174, 116));
                if (c.activity == Activity::Raid && c.target == -2)
                    WorldRing(position, .5f, Ink(228, 85, 64, .8f), 2);
            }

            void DrawWorld()
            {
                GatherGroundLights();
                healthBars.clear();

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
                            dynamic_cast<const BlastActor*>(&actor) ||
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
                for (const auto& item : objects)
                {
                    const auto scenery = dynamic_cast<const SceneryActor*>(item.actor);
                    if (scenery && (scenery->kind == SceneryKind::House ||
                                    scenery->kind == SceneryKind::Market))
                        BuildingShadow(Project(item.position),
                                       scenery->kind == SceneryKind::Market);
                }
                for (const auto& item : groundEffects)
                {
                    if (auto drop = dynamic_cast<const LootActor*>(item.actor))
                        DrawDrop(*drop, item.position);
                    else if (auto blast = dynamic_cast<const BlastActor*>(item.actor))
                    {
                        const float progress =
                            std::clamp(blast->age / BlastActor::Lifetime, 0.f, 1.f);
                        const auto color = blast->soul ? Ink(110, 185, 255, 1 - progress)
                                                       : Ink(248, 145, 65, 1 - progress);
                        WorldRing(item.position,
                                  blast->radius * (.35f + progress * .65f),
                                  Light(color, 1.8f),
                                  3);
                    }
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
                const auto playerFeet = Project(world.Player().WorldPosition());
                bool playerDrawn = false;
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
                        const auto& attack = world.Player().attackMotion;
                        const bool melee =
                            attack.Active(world.clock) && attack.kind == AttackKind::Melee;
                        const auto appearance = artPreview ? art.Player(melee) : nullptr;
                        canvas.Oval(
                            Project(item.position), 12 * zoom, 5 * zoom, Ink(7, 12, 14, .5f));
                        if (!appearance || !models.Draw(canvas,
                                                        *appearance,
                                                        item.actor->Id(),
                                                        item.position,
                                                        Project(item.position),
                                                        zoom,
                                                        world.clock,
                                                        1,
                                                        flash,
                                                        &attack))
                            Person(Project(item.position),
                                   flash ? Ink(215, 217, 188) : Ink(98, 128, 128),
                                   true);
                        playerDrawn = true;
                    }
                    else
                    {
                        const auto& scenery = static_cast<const SceneryActor&>(*item.actor);
                        const bool tree = scenery.kind == SceneryKind::Tree ||
                            (scenery.kind == SceneryKind::TownLandmark && scenery.town == 2);
                        // Only trees drawn over the player open up. The fragment mask
                        // handles actual overlap, including large and overlapping crowns.
                        if (tree && playerDrawn)
                            canvas.SetPlayerReveal(playerFeet, zoom);
                        DrawScenery(scenery, item.position);
                        if (tree && playerDrawn)
                            canvas.SetPlayerReveal({}, 0);
                    }
                }
                for (const auto& item : shots)
                    DrawShot(static_cast<const ProjectileActor&>(*item.actor), item.position);
                DrawScreenLayer(ScreenLayer::Atmosphere);
                // Draw bars after scenery and effects so trees cannot cover them.
                for (const auto& bar : healthBars)
                {
                    canvas.Rect(bar.origin.x - zoom, bar.origin.y - zoom,
                                bar.width + 2 * zoom, 5 * zoom, Ink(7, 12, 14));
                    canvas.Rect(bar.origin.x, bar.origin.y, bar.width, 3 * zoom, Ink(27, 28, 34));
                    canvas.Rect(bar.origin.x, bar.origin.y, bar.width * bar.fraction,
                                3 * zoom, bar.color);
                }
            }

            void DrawAtmosphere()
            {
                // World-anchored harbor mist fades naturally as the camera leaves the town.
                for (int band = 0; band < 3; ++band)
                {
                    auto location = SettlementWorld::Center(6);
                    const float t = float(std::fmod(world.clock, 10000.0));
                    location.x += (band - 1) * 3 + std::sin(t * .13f + band) * 1.2f;
                    location.y += (band - 1) * 2;
                    const auto p = Project(location);
                    if (!OnScreen(p))
                        continue;
                    for (int layer = 3; layer >= 0; --layer)
                        canvas.Oval({p.x, p.y - 12 * zoom},
                                    (88 + layer * 30) * zoom,
                                    (7 + layer * 4) * zoom,
                                    Ink(125, 159, 170, .013f));
                }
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
                            radius * TileHalfWidth * 1.41421356f * zoom,
                            radius * TileHalfHeight * 1.41421356f * zoom,
                            color,
                            width);
            }

            void DrawLandmark(const SceneryActor& actor, Position position)
            {
                if (actor.kind == SceneryKind::Camp || world.combat.emberStage < EmberStage::Lair ||
                    Distance(position, world.Player().WorldPosition()) > 14)
                    return;
                const auto den = Project(position);
                canvas.Oval(den, 34 * zoom, 12 * zoom, Ink(22, 19, 21, .8f));
                canvas.Oval({den.x - 10 * zoom, den.y - 3 * zoom},
                            22 * zoom,
                            8 * zoom,
                            Ink(71, 62, 58, .65f));
                for (int i = 1; i <= 6; ++i)
                {
                    auto trace = position;
                    trace.x -= i * .85f;
                    trace.y += i % 2 ? .22f : -.22f;
                    const auto p = Project(trace);
                    canvas.Oval(p, 5 * zoom, 2.5f * zoom, Ink(87, 75, 68, .8f));
                }
                const bool lit = world.combat.emberTorches &&
                                 (world.combat.bossActive || world.combat.bossDefeated);
                for (float side : {-1.35f, 1.35f})
                {
                    auto torch = position;
                    torch.y += side;
                    const auto p = Project(torch);
                    canvas.Line(p, {p.x + 4 * zoom, p.y - 14 * zoom}, 3 * zoom, Ink(62, 46, 34));
                    if (lit)
                        canvas.Oval({p.x + 4 * zoom, p.y - 16 * zoom},
                                    3 * zoom,
                                    6 * zoom,
                                    Light(Ink(243, 159, 80), 2));
                }
            }

            Color RelicColor(int power) const
            {
                const Color colors[] = {
                    Ink(216, 219, 210), Ink(111, 170, 255), Ink(241, 207, 95), Ink(255, 149, 65)};
                return colors[std::clamp((power - 1) / 3, 0, 3)];
            }

            void DrawDrop(const LootActor& drop, Position position)
            {
                const auto p = Project(position);
                if (!OnScreen(p))
                    return;
                Color color = Ink(131, 185, 249);
                if (drop.kind == DropKind::Soul && drop.value >= 20)
                    color = Ink(223, 193, 112);
                if (drop.kind == DropKind::Relic)
                    color = RelicColor(drop.value);
                if (drop.kind == DropKind::Weapon)
                    color = Ink(249, 193, 86);
                if (drop.kind == DropKind::Healing)
                    color = Ink(232, 95, 102);
                if (drop.kind == DropKind::Magnet)
                    color = Ink(158, 244, 172);
                color = Light(color, 1.5f);
                const float bob = float(std::sin(world.clock * 3)) * 2;
                const float y = p.y - (7 + bob) * zoom;
                if (drop.kind == DropKind::Relic)
                {
                    WorldRing(position, .35f, color, 2);
                    if (drop.value >= 7)
                    {
                        canvas.Line({p.x, y}, {p.x, y - 65 * zoom}, 2 * zoom, color);
                        canvas.TextCentered({p.x, y - 77 * zoom},
                                            std::wstring(LevelOne::RelicGrade(drop.value)) + L" " +
                                                LevelOne::RelicName(drop.relic),
                                            12,
                                            color,
                                            150);
                    }
                }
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
                const auto& stats = enemy.Profile();
                const float radius = stats.impactRadius;
                const auto p = Project(enemy.strike);
                if (stats.projectileSpeed > 0)
                {
                    const auto origin = Project(enemy.WorldPosition());
                    canvas.Line({origin.x, origin.y - 17 * zoom},
                                {p.x, p.y - 17 * zoom},
                                2 * zoom,
                                Light(Ink(237, 80, 70, .65f), 1.3f));
                }
                if (stats.chargeSpeed > 0)
                {
                    const auto origin = Project(enemy.WorldPosition());
                    canvas.Line(origin, p, 7 * zoom, Ink(215, 54, 61, .25f));
                    canvas.Line(origin, p, 2 * zoom, Light(Ink(237, 95, 70, .8f), 1.3f));
                }
                canvas.Oval(p,
                            radius * TileHalfWidth * 1.41421356f * zoom,
                            radius * TileHalfHeight * 1.41421356f * zoom,
                            Ink(215, 54, 61, .16f));
                WorldRing(enemy.strike, radius, Light(Ink(237, 80, 70), 1.4f), 2);
                const float progress = std::clamp(1.f - enemy.warning / stats.windup, 0.f, 1.f);
                WorldRing(
                    enemy.strike, radius * (std::max)(.05f, progress), Ink(255, 180, 100, .8f), 2);
            }

            void DrawEnemy(const EnemyActor& enemy, Position position)
            {
                const auto p = Project(position);
                const auto& stats = enemy.Profile();
                const float rankScale = enemy.rank == EnemyRank::Rare       ? 1.3f
                                        : enemy.rank == EnemyRank::Champion ? 1.15f
                                                                            : 1.f;
                const float scale = enemy.boss ? 2.1f
                                    : (enemy.species == EnemySpecies::Bear ||
                                       enemy.species == EnemySpecies::ForestBear)
                                        ? 1.35f * rankScale
                                    : enemy.species == EnemySpecies::GraveHound ? .85f * rankScale
                                                                                : rankScale;
                const float size = scale * zoom;
                const Color speciesColors[] = {Ink(108, 112, 108),
                                               Ink(126, 81, 58),
                                               Ink(100, 64, 55),
                                               Ink(151, 98, 99),
                                               Ink(117, 102, 92),
                                               Ink(134, 99, 75),
                                               Ink(99, 89, 74),
                                               Ink(175, 116, 81)};
                const Color cloak = enemy.flash > 0 ? Ink(248, 225, 174)
                                    : enemy.boss ? Ink(118, 63, 77)
                                                 : speciesColors[static_cast<int>(enemy.species)];
                canvas.Oval(p, 13 * size, 5 * size, Ink(7, 12, 14, .65f));
                const Color rankColor =
                    enemy.rank == EnemyRank::Rare ? Ink(241, 207, 95) : Ink(111, 170, 255);
                if (enemy.rank != EnemyRank::Normal)
                    WorldRing(position, .6f * scale, Light(rankColor, 1.4f), 2);
                if (enemy.recovery > 0)
                    WorldRing(position, .45f * scale, Light(Ink(242, 195, 88, .9f), 1.5f), 2);
                if (enemy.markTime > 0)
                    WorldRing(position, .8f * scale, Light(Ink(106, 183, 255, .85f), 1.4f), 2);
                const auto veil = artPreview && !enemy.boss && !stats.creature
                                      ? art.VeilEnemy(stats.projectileSpeed > 0)
                                      : nullptr;
                const auto appearance = veil ? veil : artPreview ? art.Creature(stats.art) : nullptr;
                const bool drawn = appearance && models.Draw(canvas,
                                                             *appearance,
                                                             enemy.Id(),
                                                             position,
                                                             p,
                                                             zoom,
                                                             world.clock,
                                                             scale,
                                                             enemy.flash > 0,
                                                             &enemy.attackMotion);
                if (!drawn)
                {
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
                }
                QueueHealthBar(p,
                               enemy.health,
                               enemy.maximumHealth,
                               size,
                               drawn && veil ? 76.f : 47.f,
                               enemy.recovery > 0                ? Ink(242, 195, 88)
                               : enemy.rank != EnemyRank::Normal ? rankColor
                                                                 : Ink(208, 92, 88));
                if (enemy.rank != EnemyRank::Normal)
                    canvas.TextCentered({p.x, p.y - (drawn && veil ? 94 : 65) * size},
                                        std::wstring(EnemyActor::AffixName(enemy.affix)) + L" " +
                                            EnemyActor::RankName(enemy.rank) + L" " + stats.name,
                                        12,
                                        rankColor,
                                        230);
            }

            void DrawPlayerStatus()
            {
                const auto& fight = world.combat;
                const auto& society = world.society;
                constexpr float width = 226;
                Panel(24, 24, 254, 75);
                canvas.Text(38,
                            33,
                            L"Lv. " + std::to_wstring(fight.level) + L" · 무기 +" +
                                std::to_wstring(fight.weapon) +
                                (fight.activeRelic >= 0
                                     ? L" · " + std::wstring(LevelOne::RelicName(
                                                    static_cast<RelicKind>(fight.activeRelic)))
                                     : L""),
                            13,
                            Ink(227, 207, 160),
                            width,
                            true);
                canvas.Text(38,
                            53,
                            L"체력 " + std::to_wstring(int(world.Player().health)) + L" / " +
                                std::to_wstring(int(fight.MaximumHealth())),
                            13,
                            Ink(220, 214, 191),
                            width);
                const float hp =
                    std::clamp(world.Player().health / fight.MaximumHealth(), 0.f, 1.f);
                const float xp =
                    std::clamp(float(fight.experience) / fight.ExperienceNeeded(), 0.f, 1.f);
                canvas.Rect(38, 74, width, 6, Ink(51, 42, 43));
                canvas.Rect(38, 74, width * hp, 6, Ink(196, 103, 85));
                canvas.Rect(38, 86, width, 3, Ink(35, 53, 59));
                canvas.Rect(38, 86, width * xp, 3, Ink(132, 178, 194));
                float statusY = 104;
                if (society.playerCrime > 0)
                {
                    const bool inTown =
                        SettlementWorld::TownAt(world.Player().WorldPosition()) >= 0;
                    const int fine = society.WantedFine();
                    const int shortfall = fine - society.playerCoins;
                    const std::wstring escape =
                        inTown ? L"마을 밖에서 추격을 끊고 30초"
                        : society.WantedPursued()
                            ? L"추격을 끊으면 30초 시작"
                            : L"은신 " +
                                  std::to_wstring(
                                      int(std::ceil(society.WantedSecondsRemaining()))) +
                                  L"초 남음";
                    const std::wstring payment =
                        L"벌금 " + std::to_wstring(fine) + L"전 · " +
                        (shortfall > 0 ? std::to_wstring(shortfall) + L"전 부족"
                         : inTown      ? L"H로 즉시 납부"
                                       : L"마을 안에서 H");
                    Panel(24, statusY, 254, 72);
                    canvas.Text(38, statusY + 8, L"수배 중", 15, Ink(244, 165, 125), width, true);
                    canvas.Text(38, statusY + 30, escape, 13, Ink(232, 214, 182), width);
                    canvas.Text(38, statusY + 50, payment, 13, Ink(202, 188, 161), width);
                    statusY += 77;
                }
                if (society.pk || !fight.autoAttack || fight.magnetTime > 0)
                {
                    std::wstring status;
                    if (society.pk)
                        status += L"PK 켜짐  ";
                    if (!fight.autoAttack)
                        status += L"자동 사격 꺼짐  ";
                    if (fight.magnetTime > 0)
                        status +=
                            L"자석 " + std::to_wstring(int(std::ceil(fight.magnetTime))) + L"초";
                    Panel(24, statusY, 254, 30);
                    canvas.Text(38, statusY + 6, status, 12, Ink(224, 169, 123), width);
                }
            }

            void DrawObjective()
            {
                const auto& fight = world.combat;
                const auto position = world.Player().WorldPosition();
                if (fight.bossActive)
                {
                    for (const auto& enemy : fight.enemies)
                    {
                        if (!enemy.boss || enemy.health <= 0 ||
                            Distance(position, enemy.WorldPosition()) > 14)
                            continue;
                        Panel(444, 24, 392, 53);
                        canvas.TextCentered(
                            {640, 43}, L"재 먹는 사냥개 그라브", 16, Ink(239, 184, 163), 362, true);
                        canvas.Rect(459, 62, 362, 5, Ink(61, 38, 44));
                        canvas.Rect(
                            459, 62, 362 * enemy.health / enemy.maximumHealth, 5, Ink(194, 74, 95));
                        return;
                    }
                }
                const auto* objective = world.EmberObjective();
                if (!objective)
                    return;
                Panel(978, 24, 278, 80);
                canvas.Text(992,
                            33,
                            fight.emberStage == EmberStage::Complete ? L"메마른 방앗간"
                                                                     : L"꺼지지 않는 모닥불",
                            15,
                            Ink(228, 204, 161),
                            248,
                            true);
                canvas.Text(992, 55, objective, 13, Ink(197, 191, 166), 248);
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
                        DrawUI();
                    }
                }
            }

            void DrawInteractionPrompt()
            {
                const auto player = world.Player().WorldPosition();
                const auto draw = [&](Position position, float height, const std::wstring& label)
                {
                    const auto p = Project(position);
                    const float y = p.y - height * zoom;
                    Keycap(p.x, y, L"F");
                    canvas.TextCentered({p.x, y - 29}, label, 14, Ink(248, 225, 170), 246, true);
                };

                if (world.combat.AtEmberLair(player))
                {
                    draw(LevelOne::Altar(), 53, L"그라브의 굴");
                    return;
                }
                if (world.AtEmberRuin())
                {
                    draw(SettlementWorld::RuinSite(), 70, L"폐탑의 흔적");
                    return;
                }

                const int target = world.society.ConversationTarget(world);
                if (target >= 0)
                {
                    const auto& citizen = world.society.citizens[target];
                    const bool hasModel =
                        artPreview && art.Resident(citizen.rosterId, citizen.heir);
                    draw(citizen.position, hasModel ? 94.f : 70.f, world.society.Name(target));
                    return;
                }

                const int town = SettlementWorld::TownAt(player);
                if (town >= 0 && Distance(player, SettlementWorld::Market(town)) <= 2.5f)
                {
                    const bool ledger = town == 1 &&
                                        world.combat.emberStage == EmberStage::Complete &&
                                        world.society.ledger < 2;
                    draw(SettlementWorld::Market(town), 85, ledger ? L"등록 장부" : L"마을 게시판");
                    return;
                }
                if (world.mysteryStage > 0 && Distance(player, SettlementWorld::RuinSite()) < 2.5f)
                    draw(SettlementWorld::RuinSite(), 70, L"폐탑 조사");
            }

            void Keycap(float centerX, float centerY, const std::wstring& key)
            {
                auto bevel = [&](float x, float y, float size, float cut, Color color)
                {
                    const Vec2 corners[] = {{x + cut, y},
                                            {x + size - cut, y},
                                            {x + size, y + cut},
                                            {x + size, y + size - cut},
                                            {x + size - cut, y + size},
                                            {x + cut, y + size},
                                            {x, y + size - cut},
                                            {x, y + cut}};
                    for (int i = 1; i < 7; ++i)
                        canvas.Triangle(corners[0], corners[i], corners[i + 1], color);
                };
                bevel(centerX - 17, centerY - 14, 34, 6, Ink(4, 9, 8, .55f));
                bevel(centerX - 16, centerY - 16, 32, 5, Ink(188, 157, 94));
                bevel(centerX - 14.5f, centerY - 14.5f, 29, 4, Ink(28, 40, 34));
                canvas.Line({centerX - 9, centerY - 13},
                            {centerX + 9, centerY - 13},
                            1,
                            Ink(242, 218, 157, .65f));
                canvas.Line({centerX - 9, centerY + 13},
                            {centerX + 9, centerY + 13},
                            1,
                            Ink(8, 15, 12, .8f));
                canvas.Triangle({centerX - 3, centerY + 18},
                                {centerX + 3, centerY + 18},
                                {centerX, centerY + 22},
                                Ink(208, 180, 113));
                canvas.TextCentered({centerX, centerY}, key, 18, Ink(249, 231, 184), 32, true);
            }

            void Panel(float x, float y, float w, float h)
            {
                canvas.Rect(x, y, w, h, Ink(11, 21, 26, .94f));
                canvas.Rect(x, y, 3, h, Ink(153, 129, 85, .8f));
                canvas.Rect(x + 3, y, w - 3, 1, Ink(100, 112, 105, .4f));
            }

            void DrawSkills()
            {
                const auto& skills = world.combat.skills;
                canvas.Rect(0, 0, 1280, 800, Ink(4, 10, 14, .78f));
                Panel(170, 80, 940, 640);
                canvas.Text(206,
                            106,
                            L"기술 · 남은 포인트 " + std::to_wstring(skills.points),
                            24,
                            Ink(231, 209, 164),
                            850,
                            true);
                for (int i = 0; i < PlayerSkills::Count; ++i)
                {
                    const auto skill = static_cast<SkillId>(i);
                    const float y = 174.f + i * 108;
                    const auto color = selectedSkill == i ? Ink(234, 202, 137) : Ink(161, 177, 170);
                    canvas.Rect(
                        206, y, 274, 86, selectedSkill == i ? Ink(37, 56, 55) : Ink(22, 35, 36));
                    canvas.Text(220,
                                y + 12,
                                std::to_wstring(i + 1) + L"  " + PlayerSkills::Name(skill),
                                18,
                                color,
                                244,
                                true);
                    canvas.Text(220,
                                y + 47,
                                skills.Known(skill)
                                    ? std::to_wstring(skills.learned[i].rank) + L" / " +
                                          std::to_wstring(PlayerSkills::MaxRank) + L"단계"
                                    : L"마을 퀘스트에서 발견",
                                14,
                                Ink(161, 177, 170),
                                244);
                }
                const auto skill = static_cast<SkillId>(selectedSkill);
                const auto& progress = skills.learned[selectedSkill];
                canvas.Text(514, 174, PlayerSkills::Name(skill), 23, Ink(231, 209, 164), 548, true);
                canvas.Text(
                    514, 216, PlayerSkills::Description(skill), 16, Ink(196, 208, 201), 548);
                canvas.Text(514,
                            278,
                            PlayerSkills::DiscoveryHint(skill),
                            14,
                            skills.Known(skill) ? Ink(144, 196, 164) : Ink(214, 160, 119),
                            548);
                for (int branch = 1; branch <= 2; ++branch)
                {
                    const float y = 324.f + (branch - 1) * 99;
                    const bool selected =
                        progress.branch > 0 ? progress.branch == branch : selectedBranch == branch;
                    canvas.Rect(514, y, 556, 86, selected ? Ink(46, 53, 43) : Ink(22, 35, 36));
                    canvas.Text(528,
                                y + 10,
                                PlayerSkills::BranchName(skill, branch),
                                17,
                                selected ? Ink(234, 202, 137) : Ink(161, 177, 170),
                                526,
                                true);
                    canvas.Text(528,
                                y + 38,
                                PlayerSkills::BranchDescription(skill, branch),
                                14,
                                Ink(183, 199, 188),
                                526);
                }
                canvas.Text(514,
                            538,
                            progress.rank == 0   ? L"Enter · 포인트 1로 습득"
                            : progress.rank == 1 ? L"← / → 분기 선택 · Enter로 강화"
                                                 : L"Enter · 선택한 분기 강화 (포인트 1)",
                            16,
                            Ink(234, 202, 137),
                            548);
                if (!activeNotice.empty() && world.clock < noticeUntil)
                    canvas.Text(514, 574, activeNotice, 13, Ink(214, 170, 126), 548);
                canvas.Text(206,
                            610,
                            L"1~3 기술 선택 · 2단계에서 분기 확정 · U / Esc 닫기",
                            15,
                            Ink(163, 184, 177),
                            860);
                canvas.Text(
                    206,
                    649,
                    L"레벨마다 포인트 1 · 사망 시 투자 초기화 · 발견한 기술은 세계에 남습니다.",
                    14,
                    Ink(147, 168, 164),
                    860);
            }

            void DrawSkillBar()
            {
                const auto& skills = world.combat.skills;
                const wchar_t* keys[] = {L"Space", L"2", L"3"};
                int row = 0;
                for (int i = 0; i < PlayerSkills::Count; ++i)
                {
                    if (skills.learned[i].rank == 0)
                        continue;
                    const float y = 637.f + row++ * 30;
                    Panel(978, y, 278, 27);
                    const int seconds = int(std::ceil(skills.cooldowns[i]));
                    const std::wstring state =
                        i == int(SkillId::DashShot) && skills.dashShotTime > 0 ? L"강화 대기"
                        : seconds > 0 ? std::to_wstring(seconds) + L"초"
                                      : L"준비";
                    canvas.Text(991,
                                y + 5,
                                std::wstring(keys[i]) + L"  " +
                                    PlayerSkills::Name(static_cast<SkillId>(i)) + L" · " + state,
                                12,
                                Ink(174, 202, 214),
                                252);
                }
            }

            void DrawUI()
            {
                if (!world.dialogueOpen)
                {
                    pagedDialogue.clear();
                    dialoguePages.clear();
                    dialoguePage = 0;
                }
                if (world.deathEffect <= 0 && !world.dialogueOpen && !journal && !skillsOpen)
                {
                    DrawPlayerStatus();
                    DrawObjective();
                    DrawSkillBar();
                    canvas.Text(
                        24,
                        752,
                        L"J 기록 · U 기술" +
                            (world.combat.skills.points > 0
                                 ? L" (" + std::to_wstring(world.combat.skills.points) + L")"
                                 : L""),
                        13,
                        Ink(184, 195, 184),
                        280);
                    DrawInteractionPrompt();
                    if (world.Player().health < world.combat.MaximumHealth() &&
                        world.NearestFire() < 2.5f)
                    {
                        Panel(563, 692, 154, 31);
                        canvas.TextCentered(
                            {640, 707}, L"E 길게 · 휴식", 14, Ink(229, 187, 120), 134);
                    }
                    if (!activeNotice.empty() && world.clock < noticeUntil)
                    {
                        Panel(296, 739, 688, 46);
                        canvas.TextCentered({640, 761}, activeNotice, 14, Ink(232, 222, 193), 656);
                    }
                }
                if (skillsOpen && !world.dialogueOpen && world.deathEffect <= 0)
                    DrawSkills();
                if (journal && !world.dialogueOpen && world.deathEffect <= 0)
                {
                    canvas.Rect(0, 0, 1280, 800, Ink(4, 10, 14, .72f));
                    Panel(1010, 130, 246, 285);
                    canvas.Text(
                        1026, 148, L"사냥 유물 · Q 전환", 15, Ink(219, 204, 171), 214, true);
                    for (int slot = 0; slot < int(RelicKind::Count); ++slot)
                    {
                        const int power = world.combat.relics[slot];
                        const float y = 186.f + slot * 72;
                        const auto kind = static_cast<RelicKind>(slot);
                        const wchar_t* descriptions[] = {
                            L"여러 발의 산탄", L"적을 뚫는 관통탄", L"주변에 피해를 주는 폭발탄"};
                        const std::wstring name =
                            std::wstring(world.combat.activeRelic == slot ? L"장착 · " : L"") +
                            LevelOne::RelicName(kind) + L" +" + std::to_wstring(power);
                        canvas.Text(1026, y, name, 14, RelicColor(power), 214, true);
                        canvas.Text(1026,
                                    y + 23,
                                    power > 0 ? std::wstring(LevelOne::RelicGrade(power)) + L" · " +
                                                    descriptions[slot]
                                              : L"정예 사냥으로 획득",
                                    12,
                                    Ink(176, 192, 184),
                                    214);
                    }
                    Panel(290, 130, 700, 540);
                    canvas.Text(326,
                                158,
                                L"삶의 기록 · " + std::to_wstring(world.echoes.size() + 1) +
                                    L"번째 삶",
                                23,
                                Ink(219, 204, 171),
                                620,
                                true);
                    canvas.Text(326,
                                213,
                                L"걷기 " + std::to_wstring(int(world.life.walking)) +
                                    L"초 / 달리기 " + std::to_wstring(int(world.life.running)) +
                                    L"초",
                                16,
                                Ink(176, 192, 184),
                                620);
                    canvas.Text(326,
                                250,
                                L"휴식 " + std::to_wstring(int(world.life.resting)) + L"초 · " +
                                    PatternNames[world.life.Pattern()],
                                16,
                                Ink(176, 192, 184),
                                620);
                    canvas.Text(326,
                                287,
                                std::wstring(L"이번 삶의 짙은 감정: ") +
                                    MoodNames[world.life.Mood()],
                                16,
                                MoodColor(world.life.Mood()),
                                620);
                    canvas.Text(326,
                                324,
                                L"소지금 " + std::to_wstring(world.society.playerCoins) +
                                    L" · 물품 " + std::to_wstring(world.society.playerGoods),
                                14,
                                Ink(139, 158, 154),
                                620);
                    canvas.Rect(326, 364, 628, 1, Ink(117, 131, 121, .4f));
                    const std::wstring mystery =
                        world.mysteryStage == 0
                            ? L"계승자를 만나면 이전 삶의 흔적을 들을 수 있습니다."
                        : world.mysteryStage == 1
                            ? L"묘비와 폐탑의 문양이 닮았습니다. 시작 모닥불 오른쪽의 탑에 다가가 F로 조사하세요."
                            : L"폐탑과 묘비에서 같은 문양을 확인했습니다. 누가 먼저 남긴 것일까요?";
                    canvas.Text(326, 390, mystery, 17, Ink(198, 185, 153), 620);
                    if (!world.echoes.empty())
                    {
                        const auto& last = world.echoes.back();
                        canvas.Text(326,
                                    500,
                                    L"마지막 죽음: 지역 (" + std::to_wstring(last.birth.cx) +
                                        L", " + std::to_wstring(last.birth.cy) + L") · 거리 " +
                                        std::to_wstring(int(
                                            Distance(last.birth, world.Player().WorldPosition()))),
                                    14,
                                    Ink(141, 169, 174),
                                    620);
                    }
                    canvas.Text(326, 622, L"J / Esc  기록 닫기", 14, Ink(161, 180, 173), 620);
                }
                if (world.dialogueOpen)
                {
                    if (pagedDialogue != world.dialogueText)
                    {
                        pagedDialogue = world.dialogueText;
                        dialoguePages = canvas.TextPages(pagedDialogue, 18, 840, 144);
                        dialoguePage = 0;
                    }
                    canvas.Rect(0, 0, 1280, 800, Ink(4, 10, 14, .45f));
                    Panel(180, 312, 920, 464);
                    canvas.Text(212, 334, world.dialogueName, 23, Ink(231, 196, 133), 840, true);
                    if (!dialoguePages.empty())
                        canvas.Text(
                            212, 382, dialoguePages[dialoguePage], 18, Ink(220, 226, 214), 840);
                    canvas.Rect(212, 544, 856, 1, Ink(117, 131, 121, .4f));
                    const auto* choices = world.EmberDialogueChoices();
                    if (!choices)
                        choices =
                            world.society.speaker >= 0
                                ? L"1 물품 기부 (1개)\n2 마을 소식과 단서 묻기\n3 삶의 목표 묻기"
                                : L"1 희망을 믿어요.\n2 잃어버린 것이 슬퍼요.\n3 이 운명에 분노해요.";
                    const std::wstring options = choices;
                    std::size_t start = 0;
                    for (int row = 0; start < options.size() && row < 3; ++row)
                    {
                        const auto end = options.find(L'\n', start);
                        const auto option =
                            options.substr(start, end == std::wstring::npos ? end : end - start);
                        const float y = 558.f + row * 52;
                        canvas.Rect(212, y, 856, 44, Ink(29, 44, 47));
                        canvas.Text(228, y + 10, option, 16, Ink(235, 212, 172), 820);
                        if (end == std::wstring::npos)
                            break;
                        start = end + 1;
                    }
                    canvas.Text(212, 744, L"F / Esc  대화 닫기", 13, Ink(161, 180, 173), 280);
                    if (dialoguePages.size() > 1)
                        canvas.Text(724,
                                    744,
                                    L"← / →  본문 " + std::to_wstring(dialoguePage + 1) + L" / " +
                                        std::to_wstring(dialoguePages.size()),
                                    13,
                                    Ink(207, 192, 151),
                                    340);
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

            void Display(GLFWwindow* window)
            {
                if (iconified || framebufferWidth <= 0 || framebufferHeight <= 0)
                    return;
                if (resizePending)
                {
                    canvas.Resize(framebufferWidth, framebufferHeight);
                    resizePending = false;
                }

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
                glfwSwapBuffers(window);
                FrameProfiler::Get().EndFrame();
            }

            void ClearInput()
            {
                keys.fill(false);
                world.Player().CancelDash();
            }

            void Tick(float dt)
            {
                const bool inputActive = focused && !iconified && !journal && !skillsOpen;
                {
                    ScopedCpuTime time(CpuStage::Update);
                    world.Update(
                        dt,
                        inputActive ? float(keys[GLFW_KEY_D]) - float(keys[GLFW_KEY_A]) : 0,
                        inputActive ? float(keys[GLFW_KEY_S]) - float(keys[GLFW_KEY_W]) : 0,
                        inputActive && (keys[GLFW_KEY_LEFT_SHIFT] || keys[GLFW_KEY_RIGHT_SHIFT]),
                        inputActive && keys[GLFW_KEY_E]);
                }
                monitor.Update(world);
                if (world.deathEffect > 0)
                    skillsOpen = false;
                if (!world.notice.empty())
                {
                    activeNotice = std::move(world.notice);
                    world.notice.clear();
                    noticeUntil = world.clock + 4.0 + world.deathEffect;
                }
            }

            void Key(GLFWwindow* window, int key, int action)
            {
                if (key < 0 || key > GLFW_KEY_LAST || action == GLFW_REPEAT || !focused ||
                    iconified || glfwWindowShouldClose(window))
                    return;
                keys[key] = action == GLFW_PRESS;
                if (action != GLFW_PRESS)
                    return;
                if (key == GLFW_KEY_ESCAPE)
                {
                    if (world.dialogueOpen)
                        world.CloseDialogue();
                    else if (skillsOpen)
                        skillsOpen = false;
                    else if (journal)
                        journal = false;
                    else if (!world.SaveEnabled() || world.Save())
                    {
                        savedOnExit = true;
                        glfwSetWindowShouldClose(window, GLFW_TRUE);
                    }
                    return;
                }
                if (key >= GLFW_KEY_F5 && key <= GLFW_KEY_F12)
                {
                    Special(key);
                    return;
                }
                if (world.deathEffect > 0)
                    return;
                if (world.dialogueOpen)
                {
                    if (key == GLFW_KEY_F)
                        world.CloseDialogue();
                    else if (key == GLFW_KEY_LEFT && dialoguePage > 0)
                        --dialoguePage;
                    else if (key == GLFW_KEY_RIGHT && dialoguePage + 1 < dialoguePages.size())
                        ++dialoguePage;
                    else if (key >= GLFW_KEY_1 && key <= GLFW_KEY_3)
                        world.Choose(key - GLFW_KEY_1);
                    else if (key >= GLFW_KEY_KP_1 && key <= GLFW_KEY_KP_3)
                        world.Choose(key - GLFW_KEY_KP_1);
                    return;
                }
                if (skillsOpen)
                {
                    if (key == GLFW_KEY_U)
                        skillsOpen = false;
                    if (key >= GLFW_KEY_1 && key <= GLFW_KEY_3)
                    {
                        selectedSkill = key - GLFW_KEY_1;
                        selectedBranch =
                            (std::max)(1, world.combat.skills.learned[selectedSkill].branch);
                    }
                    if ((key == GLFW_KEY_LEFT || key == GLFW_KEY_RIGHT) &&
                        world.combat.skills.learned[selectedSkill].rank <= 1)
                        selectedBranch = key == GLFW_KEY_LEFT ? 1 : 2;
                    if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER)
                        world.combat.skills.Train(
                            world, static_cast<SkillId>(selectedSkill), selectedBranch);
                    return;
                }
                if (journal)
                {
                    if (key == GLFW_KEY_U)
                    {
                        journal = false;
                        skillsOpen = true;
                    }
                    if (key == GLFW_KEY_Q)
                        world.combat.CycleRelic(world);
                    if (key == GLFW_KEY_J)
                        journal = false;
                    return;
                }
                if (key == GLFW_KEY_SPACE)
                    world.Player().Dash(world,
                                        float(keys[GLFW_KEY_D]) - float(keys[GLFW_KEY_A]),
                                        float(keys[GLFW_KEY_S]) - float(keys[GLFW_KEY_W]));
                if (key == GLFW_KEY_P)
                {
                    world.society.pk = !world.society.pk;
                    world.notice =
                        world.society.pk
                            ? L"PK 모드 ON · X로 NPC 공격. 사망과 관계 변화는 되돌아오지 않습니다."
                            : L"PK 모드 OFF · 자동 사격은 야생 적만 공격합니다.";
                }
                if (key == GLFW_KEY_X)
                    world.society.PlayerAttack(world);
                if (key == GLFW_KEY_B)
                    world.society.PlayerTrade(world, true);
                if (key == GLFW_KEY_V)
                    world.society.PlayerTrade(world, false);
                if (key == GLFW_KEY_H)
                    world.society.PlayerRest(world);
                if (key == GLFW_KEY_F)
                    world.Interact();
                if (key == GLFW_KEY_2 || key == GLFW_KEY_KP_2)
                    world.combat.skills.Use(world, SkillId::HunterMark);
                if (key == GLFW_KEY_3 || key == GLFW_KEY_KP_3)
                    world.combat.skills.Use(world, SkillId::SoulWave);
                if (key == GLFW_KEY_K)
                    world.Die();
                if (key == GLFW_KEY_J)
                    journal = !journal;
                if (key == GLFW_KEY_U)
                    skillsOpen = true;
                if (key == GLFW_KEY_T)
                    world.combat.autoAttack = !world.combat.autoAttack;
                if (key == GLFW_KEY_Q)
                    world.combat.CycleRelic(world);
                if (key == GLFW_KEY_R)
                    showRange = !showRange;
                const bool zoomIn = key == GLFW_KEY_EQUAL || key == GLFW_KEY_KP_ADD;
                const bool zoomOut = key == GLFW_KEY_MINUS || key == GLFW_KEY_KP_SUBTRACT;
                if (zoomIn)
                    zoom = std::min(1.5f, zoom + .1f);
                if (zoomOut)
                    zoom = std::max(.8f, zoom - .1f);
                if (key == GLFW_KEY_LEFT_BRACKET)
                    post.settings.exposure = std::max(.2f, post.settings.exposure - .1f);
                if (key == GLFW_KEY_RIGHT_BRACKET)
                    post.settings.exposure = std::min(3.f, post.settings.exposure + .1f);
                if (zoomIn || zoomOut || key == GLFW_KEY_LEFT_BRACKET ||
                    key == GLFW_KEY_RIGHT_BRACKET)
                    PerformanceLog::Get().Event("view zoom=" + std::to_string(zoom) + " exposure=" +
                                                std::to_string(post.settings.exposure));
            }

            void Special(int key)
            {
                if (key == GLFW_KEY_F11)
                {
                    if (!artPreview &&
                        (art.CatalogSize() == 0 || (!models.Ready() && !models.Initialize())))
                    {
                        world.notice =
                            L"에셋 또는 GPU 초기화 실패 · 로그와 F12 다시 읽기를 확인하세요.";
                        return;
                    }
                    artPreview = !artPreview;
                    world.notice =
                        artPreview
                            ? L"Art 에셋 ON · GPU 스키닝 / F11 기존 모습과 비교, F12 다시 읽기"
                            : L"Art 에셋 미리보기 OFF · 기존 렌더링";
                    PerformanceLog::Get().Event("art_preview enabled=" +
                                                std::to_string(artPreview));
                }
                if (key == GLFW_KEY_F12)
                {
                    canvas.Flush();
                    std::string error;
                    const auto root = art.Root().empty() ? ArtLibrary::FindRoot() : art.Root();
                    const bool loaded = art.Open(root, error);
                    if (loaded)
                        models.ClearCache();
                    world.notice = loaded
                                       ? L"Art 목록과 모델 캐시를 새로 읽었습니다."
                                       : L"Art 다시 읽기에 실패했습니다. 기존 데이터는 유지합니다.";
                    if (!error.empty())
                        PerformanceLog::Get().Event("art_reload_failed reason=" + error);
                }
                if (key == GLFW_KEY_F5 && world.Save())
                    world.notice = L"삶의 기록을 저장했습니다.";
                if (key == GLFW_KEY_F6)
                    post.settings.enabled = !post.settings.enabled;
                if (key == GLFW_KEY_F7)
                    post.settings.bloom = !post.settings.bloom;
                if (key == GLFW_KEY_F8)
                    post.settings.vignette = !post.settings.vignette;
                if (key == GLFW_KEY_F9)
                    post.settings.edgeBlur = !post.settings.edgeBlur;
                if (key == GLFW_KEY_F10)
                    canvas.SetUnifiedBatching(!canvas.UnifiedBatching());
                if (key >= GLFW_KEY_F6 && key <= GLFW_KEY_F9)
                    PerformanceLog::Get().Event(
                        "post_settings enabled=" + std::to_string(post.settings.enabled) +
                        " bloom=" + std::to_string(post.settings.bloom) +
                        " vignette=" + std::to_string(post.settings.vignette) +
                        " edge_blur=" + std::to_string(post.settings.edgeBlur));
            }

            void Close()
            {
                monitor.Stop();
                if (!savedOnExit && world.SaveEnabled() && !world.Save())
                    MessageBoxW(nullptr,
                                world.storageError.c_str(),
                                L"2026GSE01 · 저장 실패",
                                MB_OK | MB_ICONWARNING);
                canvas.Shutdown();
                models.Shutdown();
                post.Shutdown();
                PerformanceLog::Get().Event("normal_shutdown");
                PerformanceLog::Get().Shutdown();
            }
        };

        Application& GetApplication(GLFWwindow* window)
        {
            return *static_cast<Application*>(glfwGetWindowUserPointer(window));
        }
    }
}

static int RunWindow(GLFWwindow* window)
{
    using namespace prototype;
    glfwMakeContextCurrent(window);
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK || !GLEW_VERSION_3_3)
    {
        fprintf(stderr, "OpenGL 3.3 initialization failed. Check your graphics driver.\n");
        return 1;
    }
    while (glGetError() != GL_NO_ERROR)
    {
    }
    // The frame loop controls pacing. Avoid adding a second throttle at swap.
    glfwSwapInterval(0);

    Application app;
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
    PerformanceLog::Get().Event(
        "build=Debug window_backend=GLFW glfw=" + std::string(glfwGetVersionString()) +
        " timer_ms=16 swap_interval=0 internal_resolution=1280x800");
#else
    PerformanceLog::Get().Event(
        "build=Release window_backend=GLFW glfw=" + std::string(glfwGetVersionString()) +
        " timer_ms=16 swap_interval=0 internal_resolution=1280x800");
#endif
    {
        std::string error;
        if (!app.art.Open(ArtLibrary::FindRoot(), error))
        {
            app.artPreview = false;
            PerformanceLog::Get().Event("art_optional_unavailable reason=" + error);
        }
    }
    if (!app.canvas.Initialize())
    {
        PerformanceLog::Get().Event("startup_failed canvas_initialization");
        PerformanceLog::Get().Shutdown();
        app.canvas.Shutdown();
        return 1;
    }
    app.canvas.Resize(InitialWidth, InitialHeight);
    app.canvas.Begin();
    app.canvas.Text(0, 0, L"한글 출력 확인", 16, Ink(255, 255, 255));
    if (app.canvas.TextFailed())
    {
        PerformanceLog::Get().Event("startup_failed korean_text");
        PerformanceLog::Get().Shutdown();
        MessageBoxW(nullptr,
                    L"한국어 글꼴 텍스처를 만들 수 없습니다. Windows 글꼴 환경을 확인하세요.",
                    L"2026GSE01",
                    MB_OK | MB_ICONERROR);
        app.canvas.Shutdown();
        return 2;
    }
    app.canvas.Flush();
    app.post.Initialize(); // Failure falls back to the original path, shown in the HUD.
    if (!app.models.Initialize())
    {
        app.artPreview = false;
        PerformanceLog::Get().Event("gpu_skinning_unavailable using_procedural_fallback");
        std::cerr << "GPU skinning initialization failed; using procedural graphics.\n";
    }
    app.world.InitializeStorage();
    app.world.Load();
    PerformanceLog::Get().Event("world_seed=" + std::to_string(app.world.combat.seed));
    app.world.Stream();
    if (!app.world.CanOccupy(app.world.Player().WorldPosition()))
    {
        app.world.Player().SetWorldPosition(Position{});
        app.world.Stream();
        app.world.notice = L"저장 위치가 장애물과 겹쳐 시작 모닥불로 이동했습니다.";
    }
    if (app.monitor.Start())
        app.monitor.Update(app.world);

    glfwGetFramebufferSize(window, &app.framebufferWidth, &app.framebufferHeight);
    app.resizePending = true;
    app.focused = glfwGetWindowAttrib(window, GLFW_FOCUSED) == GLFW_TRUE;
    app.iconified = glfwGetWindowAttrib(window, GLFW_ICONIFIED) == GLFW_TRUE;
    glfwSetWindowUserPointer(window, &app);
    glfwSetFramebufferSizeCallback(window,
                                   [](GLFWwindow* source, int width, int height)
                                   {
                                       auto& application = GetApplication(source);
                                       application.framebufferWidth = width;
                                       application.framebufferHeight = height;
                                       application.resizePending = true;
                                   });
    glfwSetKeyCallback(window,
                       [](GLFWwindow* source, int key, int, int action, int)
                       {
                           GetApplication(source).Key(source, key, action);
                       });
    glfwSetWindowFocusCallback(window,
                               [](GLFWwindow* source, int focused)
                               {
                                   auto& application = GetApplication(source);
                                   application.focused = focused == GLFW_TRUE;
                                   if (!application.focused)
                                       application.ClearInput();
                               });
    glfwSetWindowIconifyCallback(window,
                                 [](GLFWwindow* source, int iconified)
                                 {
                                     auto& application = GetApplication(source);
                                     application.iconified = iconified == GLFW_TRUE;
                                     if (application.iconified)
                                         application.ClearInput();
                                     FrameProfiler::Get().Reset();
                                 });

    // Preserve the existing 1 ms Win32 timer resolution for GLFW's timed waits.
    const bool preciseWait = timeBeginPeriod(1) == TIMERR_NOERROR;
    if (!preciseWait)
        PerformanceLog::Get().Event("glfw_timer_resolution_request_failed");

    double lastTick = glfwGetTime();
    double nextFrame = lastTick + FrameInterval;
    while (!glfwWindowShouldClose(window))
    {
        const double remaining = nextFrame - glfwGetTime();
        if (remaining > 0)
        {
            // Win32 truncates this timeout to milliseconds. Round up to avoid an early wake.
            glfwWaitEventsTimeout(std::ceil(remaining * 1000.) / 1000.);
            if (glfwGetTime() < nextFrame)
                continue;
        }
        else
        {
            glfwPollEvents();
        }
        if (glfwWindowShouldClose(window))
            break;

        const double now = glfwGetTime();
        nextFrame += FrameInterval;
        if (nextFrame <= now)
            nextFrame = now + FrameInterval;

        app.Tick(static_cast<float>((std::min)(.05, now - lastTick)));
        lastTick = now;
        app.Display(window);
    }

    if (preciseWait)
        timeEndPeriod(1);
    app.Close();
    return 0;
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
    if (argc > 1 && std::string(argv[1]) == "--check-art")
        return RunArtChecks();
    if (argc > 1 && std::string(argv[1]) == "--check-agent-ai")
        return RunAgentAiChecks();

    glfwSetErrorCallback(
        [](int code, const char* description)
        {
            std::cerr << "GLFW error " << code << " " << description << '\n';
        });
    if (!glfwInit())
        return 1;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_DEPTH_BITS, 24);
    glfwWindowHint(GLFW_POSITION_X, 70);
    glfwWindowHint(GLFW_POSITION_Y, 40);
    GLFWwindow* window = glfwCreateWindow(
        InitialWidth, InitialHeight, "2026GSE01 - Ashes and Embers", nullptr, nullptr);
    if (!window)
    {
        glfwTerminate();
        return 1;
    }

    const int result = RunWindow(window);
    glfwDestroyWindow(window);
    glfwTerminate();
    return result;
}
