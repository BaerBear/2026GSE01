#include "LevelOne.h"
#include "PrototypeWorld.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <istream>
#include <ostream>
#include <queue>

namespace prototype
{
    namespace
    {
        constexpr int GridSize = 40;
        constexpr int GridOrigin = -16;

        float X(const Position& p)
        {
            return float(p.cx * ChunkSize) + p.x;
        }

        float Y(const Position& p)
        {
            return float(p.cy * ChunkSize) + p.y;
        }

        Position At(float x, float y)
        {
            Position p = Place(0, 0, x, y);
            p.Normalize();
            return p;
        }

        int Cell(const Position& p)
        {
            if (!LevelOne::InRegion(p))
                return -1;
            return (int(std::floor(Y(p))) - GridOrigin) * GridSize + int(std::floor(X(p))) -
                   GridOrigin;
        }

        Position Center(int index)
        {
            return At(float(index % GridSize + GridOrigin) + .5f,
                      float(index / GridSize + GridOrigin) + .5f);
        }


    }

    void LevelOne::Hurt(PrototypeWorld& world, float amount)
    {
        if (invulnerable > 0 || Distance(world.Player().WorldPosition(), Camp()) < 3.3f)
            return;
        world.Player().health = (std::max)(0.f, world.Player().health - amount);
        invulnerable = .75f;
    }

    void LevelOne::UpdateEnemies(PrototypeWorld& world, float dt)
    {
        // One shared flood field: all enemies route around obstacles, never through them.
        std::array<int, GridSize * GridSize> flow;
        flow.fill(-1);
        std::queue<int> frontier;
        int start = Cell(world.Player().WorldPosition());
        if (start >= 0)
        {
            flow[start] = 0;
            frontier.push(start);
        }
        const int offsets[] = {-1, 1, -GridSize, GridSize};
        while (!frontier.empty())
        {
            int current = frontier.front();
            frontier.pop();
            for (int offset : offsets)
            {
                int next = current + offset;
                if (next < 0 || next >= GridSize * GridSize ||
                    (offset == -1 && current % GridSize == 0) ||
                    (offset == 1 && current % GridSize == GridSize - 1) || flow[next] >= 0)
                    continue;
                if (world.CanOccupy(Center(next)))
                {
                    flow[next] = flow[current] + 1;
                    frontier.push(next);
                }
            }
        }

        for (auto& enemy : enemies)
        {
            if (!Scene().Enabled(enemy.Id()))
                continue;
            enemy.flash = (std::max)(0.f, enemy.flash - dt);
            enemy.cooldown = (std::max)(0.f, enemy.cooldown - dt);
            if (enemy.health <= 0)
                continue;
            if (enemy.warning > 0)
            {
                enemy.warning = (std::max)(0.f, enemy.warning - dt);
                if (enemy.warning <= 0)
                {
                    const float radius = enemy.boss ? 2.2f : .9f;
                    if (Distance(world.Player().WorldPosition(), enemy.strike) < radius)
                        Hurt(world, enemy.boss ? 28.f : 9.f);
                    enemy.cooldown =
                        enemy.boss ? (enemy.health < enemy.maximumHealth * .5f ? 2.f : 3.f) : 1.2f;
                }
                continue;
            }
            if (Distance(world.Player().WorldPosition(), Camp()) < 3.3f)
                continue;
            const float distance = Distance(world.Player().WorldPosition(), enemy.WorldPosition());
            if (enemy.cooldown <= 0 && distance < (enemy.boss ? 4.8f : 1.f) &&
                Visible(world, enemy.WorldPosition(), world.Player().WorldPosition()))
            {
                enemy.strike = world.Player().WorldPosition();
                enemy.warning = enemy.boss ? 1.1f : .5f;
                continue;
            }
            Position target = world.Player().WorldPosition();
            if (!Visible(world, enemy.WorldPosition(), world.Player().WorldPosition()))
            {
                int current = Cell(enemy.WorldPosition());
                if (current < 0 || flow[current] < 0)
                    continue;
                int best = current;
                for (int offset : offsets)
                {
                    int next = current + offset;
                    if (next < 0 || next >= GridSize * GridSize ||
                        (offset == -1 && current % GridSize == 0) ||
                        (offset == 1 && current % GridSize == GridSize - 1))
                        continue;
                    if (flow[next] >= 0 && flow[next] < flow[best])
                        best = next;
                }
                target = Center(best);
            }
            float dx = X(target) - X(enemy.WorldPosition());
            float dy = Y(target) - Y(enemy.WorldPosition());
            float length = std::sqrt(dx * dx + dy * dy);
            float speed = enemy.boss ? 1.f : 1.15f;
            if (enemy.boss && enemy.health < enemy.maximumHealth * .5f)
                speed = 1.45f;
            if (length > .05f)
            {
                float step = (std::min)(length, speed * dt);
                Position next = enemy.WorldPosition();
                Move(world, next, dx / length * step, dy / length * step);
                if (Distance(next, Camp()) >= 3.6f)
                    enemy.SetWorldPosition(next);
            }
        }
    }

    void LevelOne::UpdateShots(PrototypeWorld& world, float dt)
    {
        shotCooldown = (std::max)(0.f, shotCooldown - dt);
        if (autoAttack && shotCooldown <= 0 &&
            Distance(world.Player().WorldPosition(), Camp()) >= 3.3f)
        {
            const Enemy* target = nullptr;
            float nearest = AttackRange();
            for (const auto& enemy : enemies)
            {
                const float distance =
                    Distance(world.Player().WorldPosition(), enemy.WorldPosition());
                if (Scene().Enabled(enemy.Id()) && enemy.health > 0 && distance <= nearest &&
                    Visible(world, world.Player().WorldPosition(), enemy.WorldPosition()))
                {
                    nearest = distance;
                    target = &enemy;
                }
            }
            if (target)
            {
                Projectile shot;
                shot.SetWorldPosition(world.Player().WorldPosition());
                const float distance = (std::max)(.001f, nearest);
                shot.dx =
                    (X(target->WorldPosition()) - X(world.Player().WorldPosition())) / distance;
                shot.dy =
                    (Y(target->WorldPosition()) - Y(world.Player().WorldPosition())) / distance;
                shot.remaining = AttackRange();
                shot.damage = Damage();
                projectiles.push_back(shot);
                shotCooldown = ShotInterval();
            }
        }
        for (auto& shot : projectiles)
        {
            if (!Scene().Enabled(shot.Id()))
                continue;
            const float travel = (std::min)(shot.remaining, dt * 11.f);
            const int steps = (std::max)(1, int(std::ceil(travel / .1f)));
            for (int i = 0; i < steps && shot.remaining > 0; ++i)
            {
                Position next = shot.WorldPosition();
                next.x += shot.dx * travel / steps;
                next.y += shot.dy * travel / steps;
                next.Normalize();
                shot.SetWorldPosition(next);
                shot.remaining -= travel / steps;
                if (world.Blocked(shot.WorldPosition()))
                {
                    shot.remaining = 0;
                    break;
                }
                for (auto& enemy : enemies)
                {
                    if (Scene().Enabled(enemy.Id()) && enemy.health > 0 &&
                        Distance(enemy.WorldPosition(), shot.WorldPosition()) <
                            (enemy.boss ? .65f : .42f))
                    {
                        enemy.health -= shot.damage;
                        enemy.flash = .15f;
                        shot.remaining = 0;
                        if (enemy.health <= 0)
                            Defeat(world, enemy);
                        break;
                    }
                }
            }
        }
        projectiles.RemoveIf(
            [](const Projectile& shot)
            {
                return shot.remaining <= .0001f;
            });
        enemies.RemoveIf(
            [](const Enemy& enemy)
            {
                return enemy.health <= 0;
            });
    }

    void LevelOne::UpdateDrops(PrototypeWorld& world, float dt)
    {
        for (auto& drop : drops)
        {
            if (!Scene().Enabled(drop.Id()))
                continue;
            float distance = Distance(world.Player().WorldPosition(), drop.WorldPosition());
            if (drop.kind == DropKind::Healing && world.Player().health >= MaximumHealth())
                continue;
            if (distance > PickupRange() ||
                !Visible(world, drop.WorldPosition(), world.Player().WorldPosition()))
                continue;
            if (distance > .5f)
            {
                const float step = (std::min)(distance, dt * (magnetTime > 0 ? 14.f : 8.f));
                Position next = drop.WorldPosition();
                Move(world,
                     next,
                     (X(world.Player().WorldPosition()) - X(drop.WorldPosition())) / distance *
                         step,
                     (Y(world.Player().WorldPosition()) - Y(drop.WorldPosition())) / distance *
                         step);
                drop.SetWorldPosition(next);
                distance = Distance(world.Player().WorldPosition(), drop.WorldPosition());
            }
            if (distance > .5f)
                continue;
            switch (drop.kind)
            {
            case DropKind::Soul:
                GainExperience(world, drop.value);
                break;
            case DropKind::Weapon:
                weapon = (std::min)(20, weapon + drop.value);
                world.notice =
                    L"무기 강화 +" + std::to_wstring(weapon) + L" · 공격력 증가 / 발사 간격 감소";
                break;
            case DropKind::Healing:
                world.Player().health =
                    (std::min)(MaximumHealth(), world.Player().health + drop.value);
                break;
            case DropKind::Magnet:
                magnetTime = (std::min)(60.f, magnetTime + drop.value);
                world.notice = L"자석 활성화! 12칸 안의 드랍을 끌어당깁니다.";
                break;
            }
            drop.value = 0;
            collected = (std::min)(1000000, collected + 1);
            dirty = true;
        }
        drops.RemoveIf(
            [](const Loot& drop)
            {
                return drop.value == 0;
            });
    }

    void LevelOne::GainExperience(PrototypeWorld& world, int amount)
    {
        if (level >= 30)
            return;
        experience += amount;
        while (level < 30 && experience >= ExperienceNeeded())
        {
            experience -= ExperienceNeeded();
            ++level;
            world.Player().health = (std::min)(MaximumHealth(), world.Player().health + 20);
            world.notice = L"레벨 상승! 공격력·최대 체력 증가 / 발사 간격 감소";
        }
        if (level == 30)
            experience = 0;
    }
}
