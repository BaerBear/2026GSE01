#pragma once

#include "WorldPosition.h"
#include <iosfwd>
#include <string>
#include <vector>

namespace prototype
{
    class PrototypeWorld;

    enum class DropKind
    {
        Soul,
        Weapon,
        Healing,
        Magnet
    };

    struct Enemy
    {
        Position position;
        Position strike;
        bool boss = false;
        float health = 32;
        float maximumHealth = 32;
        float cooldown = 1;
        float warning = 0;
        float flash = 0;
    };

    struct Projectile
    {
        Position position;
        float dx = 0;
        float dy = 0;
        float remaining = 0;
        float damage = 0;
    };

    struct Loot
    {
        Position position;
        DropKind kind = DropKind::Soul;
        int value = 1;
    };

    class LevelOne
    {
    public:
        LevelOne();
        std::uint64_t seed = 0;
        std::uint64_t sequence = 0;
        int level = 1;
        int experience = 0;
        int weapon = 0;
        int kills = 0;
        int collected = 0;
        bool bossDefeated = false;
        bool bossActive = false;
        bool autoAttack = true;
        float shotCooldown = 0;
        float invulnerable = 0;
        float magnetTime = 0;
        std::vector<Enemy> enemies;
        std::vector<Projectile> projectiles;
        std::vector<Loot> drops;

        static Position Camp();
        static Position Altar();
        static bool InRegion(const Position& position);
        static bool Reserved(const Position& position);
        float MaximumHealth() const;
        float Damage() const;
        float ShotInterval() const;
        float AttackRange() const;
        float PickupRange() const;
        int ExperienceNeeded() const;
        std::wstring Objective() const;
        void Update(PrototypeWorld& world, float dt);
        bool Interact(PrototypeWorld& world);
        void OnDeath();
        void RestoreActors(const PrototypeWorld& world);
        void Write(std::ostream& out) const;
        bool Read(std::istream& in);

    private:
        float spawnTimer = 0;
        bool dirty = false;
        std::uint64_t Random();
        bool Visible(const PrototypeWorld& world, Position from, Position to) const;
        void Move(const PrototypeWorld& world, Position& position, float dx, float dy) const;
        void Spawn(const PrototypeWorld& world);
        void UpdateEnemies(PrototypeWorld& world, float dt);
        void UpdateShots(PrototypeWorld& world, float dt);
        void UpdateDrops(PrototypeWorld& world, float dt);
        void Defeat(PrototypeWorld& world, const Enemy& enemy);
        void GainExperience(PrototypeWorld& world, int amount);
        void Hurt(PrototypeWorld& world, float amount);
        void AddDrop(Position position, DropKind kind, int value);
    };
}
