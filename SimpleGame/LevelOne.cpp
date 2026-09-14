#include "stdafx.h"
#include "LevelOne.h"
#include "PrototypeWorld.h"
#include <algorithm>
#include <array>
#include <chrono>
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

        void WritePoint(std::ostream& out, const Position& p)
        {
            out << p.cx << ' ' << p.cy << ' ' << p.x << ' ' << p.y << ' ';
        }

        bool ReadPoint(std::istream& in, Position& p)
        {
            return bool(in >> p.cx >> p.cy >> p.x >> p.y) && p.cx >= -2 && p.cx <= 2 &&
                   p.cy >= -2 && p.cy <= 2 && std::isfinite(p.x) && std::isfinite(p.y) &&
                   p.x >= 0 && p.x < ChunkSize && p.y >= 0 && p.y < ChunkSize;
        }

        bool Bounded(float value, float maximum)
        {
            return std::isfinite(value) && value >= 0 && value <= maximum;
        }
    }

    LevelOne::LevelOne()
    {
        seed = static_cast<std::uint64_t>(
            std::chrono::high_resolution_clock::now().time_since_epoch().count());
    }

    Position LevelOne::Camp()
    {
        return Place(0, 0, 4.5f, 4.5f);
    }

    Position LevelOne::Altar()
    {
        return Place(1, 0, 4.5f, 4.5f);
    }

    bool LevelOne::InRegion(const Position& p)
    {
        return p.cx >= -2 && p.cx <= 2 && p.cy >= -2 && p.cy <= 2;
    }

    bool LevelOne::Reserved(const Position& p)
    {
        return Distance(p, Camp()) < 3.1f || Distance(p, Altar()) < 3.5f;
    }

    float LevelOne::MaximumHealth() const
    {
        return 100.f + (level - 1) * 12;
    }

    float LevelOne::Damage() const
    {
        return 12.f + (level - 1) * 4 + weapon * 5;
    }

    float LevelOne::ShotInterval() const
    {
        return (std::max)(.18f,
                          .95f * std::pow(.93f, float(level - 1)) * std::pow(.96f, float(weapon)));
    }

    float LevelOne::AttackRange() const
    {
        return 5.5f + (std::min)(level - 1, 10) * .08f;
    }

    float LevelOne::PickupRange() const
    {
        return magnetTime > 0 ? 12.f : 2.4f + (std::min)(level - 1, 10) * .08f;
    }

    int LevelOne::ExperienceNeeded() const
    {
        return 20 + (level - 1) * 15;
    }

    std::wstring LevelOne::Objective() const
    {
        if (bossActive)
            return L"보스: 잿빛 수확자 · 붉은 예고 원 밖으로 이동하세요";
        if (bossDefeated)
            return L"레벨 1 완료 · F로 제단 재도전 / 파밍은 계속할 수 있습니다";
        if (kills >= 12)
            return L"보스 해금! 모닥불 오른쪽 제단에 접근해 F로 소환하세요";
        if (collected == 0)
            return L"첫 파밍 · 캠프 밖 적에게 접근 → 자동 사격 → 드랍 가까이 이동";
        return L"파밍 훈련 · 적 처치 " + std::to_wstring(kills) + L" / 12 → 보스 제단 해금";
    }

    std::uint64_t LevelOne::Random()
    {
        ++sequence;
        return WorldHash(static_cast<std::int64_t>((seed ^ sequence) & 0x7fffffffffffffffULL),
                         static_cast<std::int64_t>(sequence & 0x7fffffffffffffffULL));
    }

    bool LevelOne::Visible(const PrototypeWorld& world, Position from, Position to) const
    {
        float distance = Distance(from, to);
        int steps = (std::max)(1, int(std::ceil(distance / .12f)));
        for (int i = 1; i <= steps; ++i)
        {
            const float t = float(i) / steps;
            if (world.Blocked(At(X(from) + (X(to) - X(from)) * t, Y(from) + (Y(to) - Y(from)) * t)))
                return false;
        }
        return true;
    }

    void LevelOne::Move(const PrototypeWorld& world, Position& p, float dx, float dy) const
    {
        Position candidate = p;
        candidate.x += dx;
        candidate.Normalize();
        if (InRegion(candidate) && world.CanOccupy(candidate))
            p = candidate;
        candidate = p;
        candidate.y += dy;
        candidate.Normalize();
        if (InRegion(candidate) && world.CanOccupy(candidate))
            p = candidate;
    }

    void LevelOne::Spawn(const PrototypeWorld& world)
    {
        if (enemies.size() >= 10 || !InRegion(world.player))
            return;
        for (int attempt = 0; attempt < 64; ++attempt)
        {
            const float angle = float(Random() % 6283) * .001f;
            const float distance = 6.5f + float(Random() % 300) * .01f;
            Position p = At(X(world.player) + std::cos(angle) * distance,
                            Y(world.player) + std::sin(angle) * distance);
            p = At(std::floor(X(p)) + .5f, std::floor(Y(p)) + .5f);
            if (!InRegion(p) || !world.CanOccupy(p) || Distance(p, Camp()) < 5.2f)
                continue;
            bool occupied = false;
            for (const auto& enemy : enemies)
                occupied = occupied || Distance(p, enemy.position) < 1;
            if (occupied)
                continue;
            Enemy enemy;
            enemy.position = p;
            enemy.strike = p;
            enemies.push_back(enemy);
            return;
        }
    }

    void LevelOne::Hurt(PrototypeWorld& world, float amount)
    {
        if (invulnerable > 0 || Distance(world.player, Camp()) < 3.3f)
            return;
        world.health = (std::max)(0.f, world.health - amount);
        invulnerable = .75f;
    }

    void LevelOne::UpdateEnemies(PrototypeWorld& world, float dt)
    {
        // One shared flood field: all enemies route around obstacles, never through them.
        std::array<int, GridSize * GridSize> flow;
        flow.fill(-1);
        std::queue<int> frontier;
        int start = Cell(world.player);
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
                    if (Distance(world.player, enemy.strike) < radius)
                        Hurt(world, enemy.boss ? 28.f : 9.f);
                    enemy.cooldown =
                        enemy.boss ? (enemy.health < enemy.maximumHealth * .5f ? 2.f : 3.f) : 1.2f;
                }
                continue;
            }
            if (Distance(world.player, Camp()) < 3.3f)
                continue;
            const float distance = Distance(world.player, enemy.position);
            if (enemy.cooldown <= 0 && distance < (enemy.boss ? 4.8f : 1.f) &&
                Visible(world, enemy.position, world.player))
            {
                enemy.strike = world.player;
                enemy.warning = enemy.boss ? 1.1f : .5f;
                continue;
            }
            Position target = world.player;
            if (!Visible(world, enemy.position, world.player))
            {
                int current = Cell(enemy.position);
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
            float dx = X(target) - X(enemy.position);
            float dy = Y(target) - Y(enemy.position);
            float length = std::sqrt(dx * dx + dy * dy);
            float speed = enemy.boss ? 1.f : 1.15f;
            if (enemy.boss && enemy.health < enemy.maximumHealth * .5f)
                speed = 1.45f;
            if (length > .05f)
            {
                float step = (std::min)(length, speed * dt);
                Position next = enemy.position;
                Move(world, next, dx / length * step, dy / length * step);
                if (Distance(next, Camp()) >= 3.6f)
                    enemy.position = next;
            }
        }
    }

    void LevelOne::AddDrop(Position position, DropKind kind, int value)
    {
        // Coalesce same-kind drops instead of losing rewards in a long farming session.
        for (auto& drop : drops)
        {
            if (drop.kind == kind &&
                (Distance(drop.position, position) < 1.f || drops.size() >= 512))
            {
                drop.value = (std::min)(1000000, drop.value + value);
                return;
            }
        }
        Loot drop;
        drop.position = position;
        drop.kind = kind;
        drop.value = value;
        drops.push_back(drop);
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
            world.health = (std::min)(MaximumHealth(), world.health + 20);
            world.notice = L"레벨 상승! 공격력·최대 체력 증가 / 발사 간격 감소";
        }
        if (level == 30)
            experience = 0;
    }

    void LevelOne::Defeat(PrototypeWorld& world, const Enemy& enemy)
    {
        if (enemy.boss)
        {
            bossActive = false;
            bossDefeated = true;
            AddDrop(enemy.position, DropKind::Soul, 100);
            AddDrop(enemy.position, DropKind::Weapon, 2);
            AddDrop(enemy.position, DropKind::Healing, 100);
            world.notice = L"잿빛 수확자 처치! 레벨 1 완료 · 보상은 가까이 가면 자동 습득됩니다.";
        }
        else
        {
            kills = (std::min)(1000000, kills + 1);
            GainExperience(world, 3);
            AddDrop(enemy.position, DropKind::Soul, 8);
            if (kills % 4 == 0)
                AddDrop(enemy.position, DropKind::Weapon, 1);
            if (kills % 3 == 0)
                AddDrop(enemy.position, DropKind::Healing, 30);
            if (kills % 6 == 0)
                AddDrop(enemy.position, DropKind::Magnet, 10);
            if (kills == 12)
                world.notice = L"파밍 목표 달성! 오른쪽 제단에서 F를 눌러 보스에 도전하세요.";
        }
        dirty = true;
    }

    void LevelOne::UpdateShots(PrototypeWorld& world, float dt)
    {
        shotCooldown = (std::max)(0.f, shotCooldown - dt);
        if (autoAttack && shotCooldown <= 0 && Distance(world.player, Camp()) >= 3.3f)
        {
            const Enemy* target = nullptr;
            float nearest = AttackRange();
            for (const auto& enemy : enemies)
            {
                const float distance = Distance(world.player, enemy.position);
                if (enemy.health > 0 && distance <= nearest &&
                    Visible(world, world.player, enemy.position))
                {
                    nearest = distance;
                    target = &enemy;
                }
            }
            if (target)
            {
                Projectile shot;
                shot.position = world.player;
                const float distance = (std::max)(.001f, nearest);
                shot.dx = (X(target->position) - X(world.player)) / distance;
                shot.dy = (Y(target->position) - Y(world.player)) / distance;
                shot.remaining = AttackRange();
                shot.damage = Damage();
                projectiles.push_back(shot);
                shotCooldown = ShotInterval();
            }
        }
        for (auto& shot : projectiles)
        {
            const float travel = (std::min)(shot.remaining, dt * 11.f);
            const int steps = (std::max)(1, int(std::ceil(travel / .1f)));
            for (int i = 0; i < steps && shot.remaining > 0; ++i)
            {
                shot.position.x += shot.dx * travel / steps;
                shot.position.y += shot.dy * travel / steps;
                shot.position.Normalize();
                shot.remaining -= travel / steps;
                if (world.Blocked(shot.position))
                {
                    shot.remaining = 0;
                    break;
                }
                for (auto& enemy : enemies)
                {
                    if (enemy.health > 0 &&
                        Distance(enemy.position, shot.position) < (enemy.boss ? .65f : .42f))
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
        projectiles.erase(std::remove_if(projectiles.begin(),
                                         projectiles.end(),
                                         [](const Projectile& shot)
                                         {
                                             return shot.remaining <= .0001f;
                                         }),
                          projectiles.end());
        enemies.erase(std::remove_if(enemies.begin(),
                                     enemies.end(),
                                     [](const Enemy& enemy)
                                     {
                                         return enemy.health <= 0;
                                     }),
                      enemies.end());
    }

    void LevelOne::UpdateDrops(PrototypeWorld& world, float dt)
    {
        for (auto& drop : drops)
        {
            float distance = Distance(world.player, drop.position);
            if (drop.kind == DropKind::Healing && world.health >= MaximumHealth())
                continue;
            if (distance > PickupRange() || !Visible(world, drop.position, world.player))
                continue;
            if (distance > .5f)
            {
                const float step = (std::min)(distance, dt * (magnetTime > 0 ? 14.f : 8.f));
                Move(world,
                     drop.position,
                     (X(world.player) - X(drop.position)) / distance * step,
                     (Y(world.player) - Y(drop.position)) / distance * step);
                distance = Distance(world.player, drop.position);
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
                world.health = (std::min)(MaximumHealth(), world.health + drop.value);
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
        drops.erase(std::remove_if(drops.begin(),
                                   drops.end(),
                                   [](const Loot& drop)
                                   {
                                       return drop.value == 0;
                                   }),
                    drops.end());
    }

    void LevelOne::Update(PrototypeWorld& world, float dt)
    {
        invulnerable = (std::max)(0.f, invulnerable - dt);
        magnetTime = (std::max)(0.f, magnetTime - dt);
        if (!InRegion(world.player))
        {
            projectiles.clear();
            return;
        }
        spawnTimer -= dt;
        if (spawnTimer <= 0)
        {
            Spawn(world);
            spawnTimer = bossActive ? 5.f : 2.5f;
        }
        UpdateEnemies(world, dt);
        if (world.health <= 0)
        {
            world.Die();
            return;
        }
        UpdateShots(world, dt);
        UpdateDrops(world, dt);
        if (dirty)
        {
            dirty = false;
            world.Save();
        }
    }

    bool LevelOne::Interact(PrototypeWorld& world)
    {
        if (Distance(world.player, Altar()) >= 2.f)
            return false;
        if (bossActive)
            world.notice = L"보스 전투 중입니다. 붉은 공격 예고를 피하세요.";
        else if (kills < 12)
            world.notice =
                L"적 12마리를 처치해 제단을 깨우세요. 현재 " + std::to_wstring(kills) + L"마리";
        else
        {
            Enemy boss;
            boss.position = Altar();
            boss.strike = boss.position;
            boss.boss = true;
            boss.health = boss.maximumHealth = 620;
            boss.cooldown = 2;
            enemies.push_back(boss);
            bossActive = true;
            world.notice = L"잿빛 수확자 등장! 공격 예고 원을 벗어나며 자동 사격하세요.";
            world.Save();
        }
        return true;
    }

    void LevelOne::OnDeath()
    {
        projectiles.clear();
        invulnerable = 2;
        shotCooldown = 0;
        magnetTime = 0;
        // Permanent growth and uncollected rewards survive; encounters restart fairly.
        for (auto& enemy : enemies)
        {
            enemy.health = enemy.maximumHealth;
            enemy.warning = 0;
            enemy.cooldown = 2;
            if (enemy.boss)
                enemy.position = Altar();
        }
        dirty = false;
    }

    void LevelOne::RestoreActors(const PrototypeWorld& world)
    {
        auto repair = [&world](Position& p)
        {
            if (world.CanOccupy(p))
                return;
            // Dormant actors outside loaded chunks will be repaired when the region is revisited.
            if (!world.chunks.count({p.cx, p.cy}))
                return;
            for (int i = 0; i < GridSize * GridSize; ++i)
            {
                Position candidate = Center(i);
                if (Distance(candidate, p) < 3 && world.CanOccupy(candidate))
                {
                    p = candidate;
                    return;
                }
            }
        };
        for (auto& enemy : enemies)
            repair(enemy.position);
        for (auto& drop : drops)
            repair(drop.position);
    }

    void LevelOne::Write(std::ostream& out) const
    {
        out << "LEVEL_ONE_1\n"
            << seed << ' ' << sequence << ' ' << level << ' ' << experience << ' ' << weapon << ' '
            << kills << ' ' << collected << ' ' << bossDefeated << ' ' << bossActive << ' '
            << autoAttack << ' ' << shotCooldown << ' ' << invulnerable << ' ' << magnetTime
            << '\n';
        out << enemies.size() << '\n';
        for (const auto& enemy : enemies)
        {
            WritePoint(out, enemy.position);
            WritePoint(out, enemy.strike);
            out << enemy.boss << ' ' << enemy.health << ' ' << enemy.maximumHealth << ' '
                << enemy.cooldown << ' ' << enemy.warning << '\n';
        }
        out << drops.size() << '\n';
        for (const auto& drop : drops)
        {
            WritePoint(out, drop.position);
            out << int(drop.kind) << ' ' << drop.value << '\n';
        }
    }

    bool LevelOne::Read(std::istream& in)
    {
        std::string tag;
        if (!(in >> tag) || tag != "LEVEL_ONE_1" ||
            !(in >> seed >> sequence >> level >> experience >> weapon >> kills >> collected >>
              bossDefeated >> bossActive >> autoAttack >> shotCooldown >> invulnerable >>
              magnetTime))
            return false;
        if (level < 1 || level > 30 || weapon < 0 || weapon > 20 || experience < 0 ||
            experience >= ExperienceNeeded() || kills < 0 || kills > 1000000 || collected < 0 ||
            collected > 1000000 || !Bounded(shotCooldown, 2) || !Bounded(invulnerable, 2) ||
            !Bounded(magnetTime, 60))
            return false;
        std::size_t count = 0;
        int bosses = 0;
        if (!(in >> count) || count > 11)
            return false;
        enemies.clear();
        for (std::size_t i = 0; i < count; ++i)
        {
            Enemy enemy;
            if (!ReadPoint(in, enemy.position) || !ReadPoint(in, enemy.strike) ||
                !(in >> enemy.boss >> enemy.health >> enemy.maximumHealth >> enemy.cooldown >>
                  enemy.warning) ||
                !Bounded(enemy.health, enemy.boss ? 620.f : 32.f) || enemy.health <= 0 ||
                enemy.maximumHealth != (enemy.boss ? 620.f : 32.f) || !Bounded(enemy.cooldown, 3) ||
                !Bounded(enemy.warning, 1.1f))
                return false;
            bosses += enemy.boss ? 1 : 0;
            enemies.push_back(enemy);
        }
        if (bosses != (bossActive ? 1 : 0) || ((bossActive || bossDefeated) && kills < 12))
            return false;
        if (!(in >> count) || count > 516)
            return false;
        drops.clear();
        for (std::size_t i = 0; i < count; ++i)
        {
            Loot drop;
            int kind = 0;
            if (!ReadPoint(in, drop.position) || !(in >> kind >> drop.value) || kind < 0 ||
                kind > 3 || drop.value <= 0 || drop.value > 1000000)
                return false;
            drop.kind = static_cast<DropKind>(kind);
            drops.push_back(drop);
        }
        return true;
    }
}
