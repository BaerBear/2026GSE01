#pragma once
#include "WorldPosition.h"
#include <array>
#include <cstddef>
#include <iosfwd>
#include <string>
#include <vector>

namespace prototype
{
    class PrototypeWorld;
    enum class Profession
    {
        Keeper,
        Hunter,
        Merchant,
        Raider,
        Scholar,
        Guard
    };
    enum class Activity
    {
        Rest,
        Hunt,
        Trade,
        Raid,
        Study,
        Patrol,
        Dead
    };
    enum class Ambition
    {
        Vitality,
        Wealth,
        Insight
    };
    enum class SocietyEvent
    {
        Birth,
        Hunt,
        Trade,
        Raid,
        Death,
        Insight,
        Relief,
        Ledger,
        Treatment,
        Fine,
        Rumor
    };

    struct Citizen
    {
        Position position, destination;
        Profession profession = Profession::Hunter;
        Activity activity = Activity::Rest;
        Ambition ambition = Ambition::Wealth;
        int home = 0, target = -1, heir = -1;
        int rosterId = -1; // Stable authored identity, independent of save-file actor index.
        int coins = 30, goods = 0, crime = 0;
        float health = 100, maximumHealth = 100, insight = 0, hunger = 0;
        float decision = 0, work = 0, attack = 0;
        std::array<float, 4> weights{{.6f, .05f, .5f, .2f}}; // hunt, raid, trade, study
        std::array<float, 6>
            relationship{}; // trust, fear, respect, resentment, dependency, intimacy
        unsigned clues = 0;
        std::uint64_t decisions = 0;
        // Navigation is transient and rebuilt from the same terrain seed after load.
        std::vector<Position> route;
        std::size_t waypoint = 0;
    };

    struct Settlement
    {
        int treasury = 500, stock = 60, relief = 0;
        bool restored = false;
    };

    struct SocietyRecord
    {
        double time = 0;
        SocietyEvent kind = SocietyEvent::Birth;
        int actor = -1, subject = -1, amount = 0, town = 0;
    };

    class SettlementWorld
    {
      public:
        static constexpr int TownCount = 7;
        static constexpr int InitialCitizenCount = 42;
        std::vector<Citizen> citizens;
        std::array<Settlement, TownCount> towns{};
        std::array<float, 3> wildlife{{12, 12, 12}};
        std::vector<SocietyRecord> history;
        int playerCoins = 35, playerGoods = 0, playerCrime = 0;
        int ledger = 0; // 0 unknown, 1 found, 2 exposed. Independent of any NPC's survival.
        bool pk = false;
        int speaker = -1;

        static int TownAt(const Position& position);
        static Position Center(int town);
        static Position Market(int town);
        static Position StudySite();
        static Position RuinSite();
        static Position Shrine(int town);
        static Position HuntingSite(int site);
        static const wchar_t* TownName(int town);
        static const wchar_t* JobName(Profession job);
        static const wchar_t* ActivityName(Activity activity);
        static const wchar_t* AmbitionName(Ambition ambition);
        std::wstring Name(std::size_t index) const;
        std::wstring Describe(std::size_t index) const;
        std::wstring EventText(const SocietyRecord& event) const;
        int Nearest(const Position& position, float radius, bool alive = true) const;
        int ConversationTarget(const PrototypeWorld& world) const;
        std::size_t Living() const;
        int Price(int town) const;
        void Initialize(PrototypeWorld& world);
        void BeginTick(PrototypeWorld& world, float dt);
        void UpdateCitizen(PrototypeWorld& world, std::size_t index, float dt);
        bool Interact(PrototypeWorld& world);
        void Choose(PrototypeWorld& world, int choice);
        void PlayerTrade(PrototypeWorld& world, bool buy);
        void PlayerAttack(PrototypeWorld& world);
        void PlayerRest(PrototypeWorld& world);
        void Write(std::ostream& out) const;
        bool Read(std::istream& in, std::size_t heirs);
        // Atomic resource transfers shared by NPC and player transactions.
        bool Exchange(int town, int& coins, int& goods, bool buy, int price);

      private:
        std::size_t actorsCreated = 0, heirsCreated = 0;
        bool terrainReady = false;
        std::array<bool, RegionGridSize * RegionGridSize> walkable{};
        float playerAttackTimer = 0, logTimer = 0;
        std::uint64_t pathsBuilt = 0, choicesMade = 0;
        void Decide(PrototypeWorld& world, std::size_t index);
        void Move(Citizen& citizen, float dt);
        void Damage(PrototypeWorld& world, int attacker, int victim, float amount, bool robbery);
        void Record(PrototypeWorld& world, SocietyEvent kind, int actor, int subject, int amount,
                    int town);
        void SetActivity(Citizen& citizen, Activity activity, Position destination,
                         int target = -1);
        void PrepareTerrain(const PrototypeWorld& world);
        void AddResidents(int first, int end);
        int TradingTown(const Citizen& citizen, bool buy, int excluded = -1) const;
    };
}
