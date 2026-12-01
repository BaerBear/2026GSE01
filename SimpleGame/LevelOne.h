#pragma once

#include "WorldPosition.h"
#include "SceneGraph.h"
#include "WorldActors.h"
#include "GameplayActors.h"
#include "PlayerSkills.h"
#include <iosfwd>
#include <array>
#include <string>
#include <vector>

namespace prototype
{
    class PrototypeWorld;

    enum class EmberStage
    {
        Rumor,
        Ruin,
        Testimony,
        Lair,
        Return,
        Complete
    };

    struct HuntingWeapon
    {
        int shots = 1;
        int pierces = 0;
        float damageMultiplier = 1;
        float blastRadius = 0;
    };

    class LevelOne
    {
    private:
        std::shared_ptr<SceneGraph> scene = std::make_shared<SceneGraph>();
        ActorId playerId = 0;

    public:
        static constexpr std::size_t RegularEnemyLimit = 132;
        LevelOne();
        LevelOne(const LevelOne&) = delete;
        LevelOne& operator=(const LevelOne&) = delete;
        LevelOne(LevelOne&&) = default;
        LevelOne& operator=(LevelOne&&) = default;

        SceneGraph& Scene()
        {
            return *scene;
        }

        const SceneGraph& Scene() const
        {
            return *scene;
        }

        PlayerActor& Player()
        {
            return static_cast<PlayerActor&>(*scene->Find(playerId));
        }

        const PlayerActor& Player() const
        {
            return static_cast<const PlayerActor&>(*scene->Find(playerId));
        }

        std::uint64_t seed = 0;
        std::uint64_t sequence = 0;
        int level = 1;
        int experience = 0;
        int weapon = 0;
        int kills = 0;
        int collected = 0;
        std::array<int, int(RelicKind::Count)> relics{};
        int activeRelic = -1;
        PlayerSkills skills;
        bool bossDefeated = false;
        bool bossActive = false;
        EmberStage emberStage = EmberStage::Rumor;
        bool emberTorches = false;
        bool autoAttack = true;
        float shotCooldown = 0;
        float invulnerable = 0;
        float magnetTime = 0;
        ActorCollection<EnemyActor> enemies{scene};
        ActorCollection<ProjectileActor> projectiles{scene};
        ActorCollection<LootActor> drops{scene};

        static Position Camp();
        static Position Altar();
        bool AtEmberLair(const Position& position) const;
        static bool InRegion(const Position& position);
        static bool Reserved(const Position& position);
        float MaximumHealth() const;
        float Damage() const;
        float ShotInterval() const;
        float AttackRange() const;
        float PickupRange() const;
        int ExperienceNeeded() const;
        EnemyActor* NearestEnemy(const PrototypeWorld& world, float range);
        void RefreshSkillDiscoveries(PrototypeWorld& world);
        HuntingWeapon WeaponStats() const;
        static const wchar_t* RelicName(RelicKind kind);
        static const wchar_t* RelicGrade(int power);
        void CycleRelic(PrototypeWorld& world);
        void CollectRelic(PrototypeWorld& world, RelicKind kind, int power);
        void Update(PrototypeWorld& world, float dt);
        bool Interact(PrototypeWorld& world);
        void OnDeath();
        void RestoreActors(const PrototypeWorld& world);
        void Write(std::ostream& out) const;
        bool Read(std::istream& in, float* savedMaximumHealth = nullptr);

        // Services/events used by polymorphic actors, not actor update entry points.
        void SaveChanges(PrototypeWorld& world);

        void MarkDirty()
        {
            dirty = true;
        }

        bool Visible(const PrototypeWorld& world, Position from, Position to) const;
        void Move(const PrototypeWorld& world, Position& position, float dx, float dy) const;
        void Defeat(PrototypeWorld& world, const EnemyActor& enemy, bool playerCredit = true);
        void GainExperience(PrototypeWorld& world, int amount);
        void Hurt(PrototypeWorld& world, float amount);

    private:
        float spawnTimer = 0;
        bool dirty = false;
        std::uint64_t Random();
        void Spawn(const PrototypeWorld& world);
        void AddDrop(Position position, DropKind kind, int value);
        void AddRelic(Position position, RelicKind kind, int power);
        void RewardHunt(PrototypeWorld& world, const EnemyActor& enemy);
    };
}
