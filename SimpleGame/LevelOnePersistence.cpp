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
        void WritePoint(std::ostream& out, const Position& p)
        {
            out << p.cx << ' ' << p.cy << ' ' << p.x << ' ' << p.y << ' ';
        }

        bool ReadPoint(std::istream& in, Position& p, int storedChunkSize, bool large)
        {
            const int low = large ? SocietyGridOrigin / ChunkSize : -2;
            const int high = large ? (SocietyGridOrigin + SocietyGridSize) / ChunkSize - 1 : 2;
            if (!(in >> p.cx >> p.cy >> p.x >> p.y) || p.cx < low || p.cx > high || p.cy < low ||
                p.cy > high || !std::isfinite(p.x) || !std::isfinite(p.y) || p.x < 0 ||
                p.x >= storedChunkSize || p.y < 0 || p.y >= storedChunkSize)
                return false;
            p.x *= float(ChunkSize) / storedChunkSize;
            p.y *= float(ChunkSize) / storedChunkSize;
            return true;
        }

        bool Bounded(float value, float maximum)
        {
            return std::isfinite(value) && value >= 0 && value <= maximum;
        }
    }

    void LevelOne::Write(std::ostream& out) const
    {
        out << "LEVEL_ONE_6\n"
            << seed << ' ' << sequence << ' ' << level << ' ' << experience << ' ' << weapon << ' '
            << kills << ' ' << collected << ' ' << bossDefeated << ' ' << bossActive << ' '
            << autoAttack << ' ' << shotCooldown << ' ' << invulnerable << ' ' << magnetTime << ' '
            << int(emberStage) << ' ' << emberTorches << '\n';
        out << enemies.size() << '\n';
        for (const auto& enemy : enemies)
        {
            WritePoint(out, enemy.WorldPosition());
            WritePoint(out, enemy.strike);
            out << enemy.boss << ' ' << enemy.health << ' ' << enemy.maximumHealth << ' '
                << enemy.cooldown << ' ' << enemy.warning << ' ';
            WritePoint(out, enemy.brainReady ? enemy.home : enemy.WorldPosition());
            WritePoint(out, enemy.brainReady ? enemy.patrol : enemy.WorldPosition());
            WritePoint(out, enemy.brainReady ? enemy.lastSeen : enemy.WorldPosition());
            out << int(enemy.targetKind) << ' ' << enemy.targetCitizen << ' '
                << enemy.patrolSequence << ' ' << enemy.memory << ' ' << int(enemy.species) << '\n';
        }
        out << drops.size() << '\n';
        for (const auto& drop : drops)
        {
            WritePoint(out, drop.WorldPosition());
            out << int(drop.kind) << ' ' << drop.value << '\n';
        }
    }

    bool LevelOne::Read(std::istream& in)
    {
        std::string tag;
        if (!(in >> tag) ||
            (tag != "LEVEL_ONE_1" && tag != "LEVEL_ONE_2" && tag != "LEVEL_ONE_3" &&
             tag != "LEVEL_ONE_4" && tag != "LEVEL_ONE_5" && tag != "LEVEL_ONE_6") ||
            !(in >> seed >> sequence >> level >> experience >> weapon >> kills >> collected >>
              bossDefeated >> bossActive >> autoAttack >> shotCooldown >> invulnerable >>
              magnetTime))
            return false;
        const int storedChunkSize = tag == "LEVEL_ONE_1" ? 8 : ChunkSize;
        const bool story = tag == "LEVEL_ONE_6";
        const bool regional = story || tag == "LEVEL_ONE_5";
        const bool advanced = regional || tag == "LEVEL_ONE_4";
        const bool large = advanced || tag == "LEVEL_ONE_3";
        if (story)
        {
            int stage = 0;
            if (!(in >> stage >> emberTorches) || stage < int(EmberStage::Rumor) ||
                stage > int(EmberStage::Complete))
                return false;
            emberStage = static_cast<EmberStage>(stage);
            if ((bossActive && emberStage != EmberStage::Lair) ||
                ((bossDefeated && !bossActive) != (emberStage >= EmberStage::Return)) ||
                (emberTorches && emberStage < EmberStage::Lair))
                return false;
        }
        else
        {
            emberStage = bossActive     ? EmberStage::Lair
                         : bossDefeated ? EmberStage::Return
                                        : EmberStage::Rumor;
            emberTorches = false;
        }
        if (level < 1 || level > 30 || weapon < 0 || weapon > 20 || experience < 0 ||
            experience >= ExperienceNeeded() || kills < 0 || kills > 1000000 || collected < 0 ||
            collected > 1000000 || !Bounded(shotCooldown, 2) || !Bounded(invulnerable, 2) ||
            !Bounded(magnetTime, 60))
            return false;
        std::size_t count = 0;
        int bosses = 0;
        if (!(in >> count) || count > (regional ? RegularEnemyLimit + 1 : 11))
            return false;
        enemies.clear();
        for (std::size_t i = 0; i < count; ++i)
        {
            EnemyActor enemy;
            if (!ReadPoint(in, enemy.position, storedChunkSize, large) ||
                !ReadPoint(in, enemy.strike, storedChunkSize, large) ||
                !(in >> enemy.boss >> enemy.health >> enemy.maximumHealth >> enemy.cooldown >>
                  enemy.warning) ||
                !Bounded(enemy.health, enemy.maximumHealth) || enemy.health <= 0 ||
                !Bounded(enemy.cooldown, 3) || !Bounded(enemy.warning, 1.1f))
                return false;
            if (advanced)
            {
                int target = 0;
                if (!ReadPoint(in, enemy.home, ChunkSize, true) ||
                    !ReadPoint(in, enemy.patrol, ChunkSize, true) ||
                    !ReadPoint(in, enemy.lastSeen, ChunkSize, true) ||
                    !(in >> target >> enemy.targetCitizen >> enemy.patrolSequence >>
                      enemy.memory) ||
                    target < 0 || target > int(EnemyTarget::Citizen) || !Bounded(enemy.memory, 2) ||
                    enemy.targetCitizen < -1 || enemy.targetCitizen >= 1000000 ||
                    ((target == int(EnemyTarget::Citizen)) != (enemy.targetCitizen >= 0)))
                    return false;
                enemy.targetKind = static_cast<EnemyTarget>(target);
                if (regional)
                {
                    int species = 0;
                    if (!(in >> species) || species < 0 || species >= int(EnemySpecies::Count))
                        return false;
                    enemy.species = static_cast<EnemySpecies>(species);
                }
                enemy.brainReady = true;
                enemy.behavior = enemy.warning > 0                       ? EnemyBehavior::Windup
                                 : enemy.targetKind != EnemyTarget::None ? EnemyBehavior::Chase
                                                                         : EnemyBehavior::Patrol;
                if (enemy.targetKind == EnemyTarget::None)
                    enemy.warning = 0;
            }
            else
            {
                const float warning = enemy.warning;
                enemy.ResetBrain(enemy.position);
                // Old telegraphs targeted only the player; preserve that meaning until reevaluation.
                if (warning > 0)
                {
                    enemy.targetKind = EnemyTarget::Player;
                    enemy.warning = warning;
                    enemy.memory = 2;
                }
            }
            if (enemy.maximumHealth != enemy.Profile().maximumHealth)
                return false;
            bosses += enemy.boss ? 1 : 0;
            Scene().Create<EnemyActor>(0, enemy);
        }
        if (bosses != (bossActive ? 1 : 0) ||
            count - bosses > (regional ? RegularEnemyLimit : 10) ||
            (!story && (bossActive || bossDefeated) && kills < 12))
            return false;
        if (!(in >> count) || count > 516)
            return false;
        drops.clear();
        for (std::size_t i = 0; i < count; ++i)
        {
            LootActor drop;
            int kind = 0;
            if (!ReadPoint(in, drop.position, storedChunkSize, large) ||
                !(in >> kind >> drop.value) || kind < 0 || kind > 3 || drop.value <= 0 ||
                drop.value > 1000000)
                return false;
            drop.kind = static_cast<DropKind>(kind);
            Scene().Create<LootActor>(0, drop);
        }
        return true;
    }
}
