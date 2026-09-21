#include "Prototype.h"
#include "SceneGraph.h"
#include "GameplayActors.h"
#include <iostream>

namespace
{
    class Probe : public prototype::Actor
    {
    public:
        int ticks = 0;
        std::function<void()> action;

        void Update(float) override
        {
            ++ticks;
            if (action)
                action();
        }
    };
}

int RunSceneGraphChecks()
{
    using namespace prototype;
    int failures = 0;
    auto check = [&](bool value, const char* label)
    {
        std::cout << (value ? "PASS: " : "FAIL: ") << label << '\n';
        if (!value)
            ++failures;
    };
    auto scene = std::make_shared<SceneGraph>();
    auto& parent = scene->Create<Actor>(0);
    parent.position = Place(WorldLimit - 1, -WorldLimit + 1, 7.5f, .5f);
    auto& child = scene->Create<Probe>(parent.Id());
    child.position = Place(0, 0, 1.f, -1.f);
    const auto original = child.WorldPosition();
    check(original.cx == WorldLimit && original.cy == -WorldLimit && original.x == .5f &&
              original.y == 7.5f,
          "large-world parent translation keeps local precision");
    check(!scene->Reparent(parent.Id(), child.Id()) && !scene->Reparent(child.Id(), child.Id()),
          "cycles and self-parenting are rejected");
    check(scene->Reparent(child.Id(), 0) && Distance(child.WorldPosition(), original) < .0001f,
          "reparent preserves world position by default");
    scene->Reparent(child.Id(), parent.Id());
    parent.visible = false;
    int visited = 0;
    scene->VisitVisible(
        [&](const Actor&, const Position&)
        {
            ++visited;
        });
    scene->Update(.01f);
    check(visited == 0 && child.ticks == 1, "hidden parent hides subtree without stopping updates");
    parent.enabled = false;
    scene->Update(.01f);
    check(child.ticks == 1 && !scene->Enabled(child.Id()), "disabled parent stops child updates");
    parent.enabled = true;
    parent.visible = true;
    const auto parentId = parent.Id(), childId = child.Id();
    child.action = [&]
    {
        scene->Destroy(parentId);
        scene->FlushDestroyed();
    };
    scene->Update(.01f);
    check(!scene->Find(parentId) && !scene->Find(childId),
          "callback deletion is deferred and recursive");
    check(scene->OfType(std::type_index(typeid(Probe))).empty(),
          "recursive deletion cleans type index");

    ActorCollection<Enemy> enemies(scene);
    Enemy enemy;
    enemy.position = Place(0, 0, 2, 3);
    const auto id = enemies.push_back(enemy).Id();
    check(enemies.size() == 1 && scene->Find(id) == &enemies[0],
          "typed view and graph share one actor");
    enemies[0].health = 0;
    enemies.RemoveIf(
        [](const Enemy& value)
        {
            return value.health <= 0;
        });
    check(enemies.empty() && !scene->Find(id), "typed removal destroys graph-owned actor");

    auto& creator = scene->Create<Probe>(0);
    Probe* spawned = nullptr;
    creator.action = [&]
    {
        if (!spawned)
            spawned = &scene->Create<Probe>(0);
    };
    scene->Update(.01f);
    check(spawned && spawned->ticks == 0, "actors created during update start next frame");
    scene->Update(.01f);
    check(spawned->ticks == 1, "new actor participates in subsequent graph traversal");
    std::cout << "Failures: " << failures << '\n';
    return failures == 0 ? 0 : 1;
}
