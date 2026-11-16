#pragma once
#include "WorldPosition.h"
#include "AttackMotion.h"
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
        Dead,
        DeliverMail,
        Migrate,
        Flee,
        FightMonster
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
        WantedCleared, // Existing fine record ID. Zero means escape, -1 means rebirth.
        Rumor,
        MailSent,
        MailDelivered,
        MigrationPlanned,
        Migration,
        MailLost,
        MonsterAttack,
        MonsterDeath,
        MonsterSlain
    };

    using NewsKnowledge = std::array<int, 7>;

    inline NewsKnowledge UnknownNews()
    {
        NewsKnowledge result;
        result.fill(-1);
        return result;
    }

    struct Home
    {
        int town = 0, lot = 0, owner = -1;
    };

    struct TownNews
    {
        int town = 0, source = -1;
        double time = 0;
        float wealth = 0, safety = 0, insight = 0;
    };

    enum class MailState
    {
        Waiting,
        Carried,
        Delivered,
        Lost
    };

    struct Letter
    {
        int news = -1, from = 0, to = 0, carrier = -1;
        MailState state = MailState::Waiting;
        double created = 0, completed = 0;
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
        AttackMotion attackMotion;
        std::array<float, 4> weights{{.6f, .05f, .5f, .2f}}; // hunt, raid, trade, study
        std::array<float, 6>
            relationship{}; // trust, fear, respect, resentment, dependency, intimacy
        unsigned clues = 0;
        std::uint64_t decisions = 0;
        int house = -1, letter = -1, moveTown = -1, moveNews = -1;
        float migrationCooldown = 45, informationTimer = 0;
        NewsKnowledge knownNews = UnknownNews();
        // Navigation is transient and rebuilt from the same terrain seed after load.
        std::vector<Position> route;
        std::size_t waypoint = 0;
        float repath = 0;
        bool recovering = false;
        std::uint64_t monsterThreat = 0; // Transient scene ID; reacquired after loading.
        std::uint64_t defenseEnemy = 0;
        int aggressor = -1; // Citizen index, or -2 for the player. Transient retaliation context.
        float threatTimer = 0, restUtility = 0, fightUtility = 0, fleeUtility = 0;
    };

    struct Settlement
    {
        int treasury = 500, stock = 60, relief = 0;
        bool restored = false;
        NewsKnowledge knownNews = UnknownNews(); // Local board, no instant world broadcast.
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
        static constexpr int LegacyCitizenCount = 42;
        static constexpr int ResidentsPerTown = 30;
        static constexpr int InitialCitizenCount = TownCount * ResidentsPerTown;
        static constexpr int HouseLotCount = 400;
        std::vector<Citizen> citizens;
        std::vector<Home> homes;
        std::vector<TownNews> news;
        std::vector<Letter> letters;
        std::array<Settlement, TownCount> towns{};
        std::array<float, 3> wildlife{{12, 12, 12}};
        std::vector<SocietyRecord> history;
        int playerCoins = 35, playerGoods = 0, playerCrime = 0;
        int ledger = 0; // 0 unknown, 1 found, 2 exposed. Independent of any NPC's survival.
        bool pk = false;
        int speaker = -1;

        static int TownAt(const Position& position);
        static Position Center(int town);
        static Position Origin(int town);
        static Position LotPosition(int town, int lot);
        static Position Landmark(int town);
        static bool IsRoad(const Position& position);
        static bool InSociety(const Position& position);
        static int NavigationCell(Position position);
        static Position NavigationPosition(int cell);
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
        std::wstring ClueDialogue(std::size_t index) const;
        std::wstring GoalDialogue(std::size_t index) const;
        std::wstring EventText(const SocietyRecord& event) const;
        int Nearest(const Position& position, float radius, bool alive = true) const;
        int ConversationTarget(const PrototypeWorld& world) const;
        std::size_t Living() const;
        int Price(int town) const;
        Position HomeDoor(const Citizen& citizen) const;
        int AllocateHome(int owner, int town);
        bool CompactHomes(); // Layout migration only; preserve home IDs and ownership.
        void EnsureHomes();
        void TickCommunication(PrototypeWorld& world, float dt);
        void PublishNews(PrototypeWorld& world, int town, int source);
        bool PlanMigration(PrototypeWorld& world, std::size_t index);
        bool TakeLetter(PrototypeWorld& world, std::size_t index);
        void FinishMigration(PrototypeWorld& world, std::size_t index);
        void CancelJourney(PrototypeWorld& world, std::size_t index);
        float NewsScore(const Citizen& citizen, const TownNews& report) const;
        void Initialize(PrototypeWorld& world);
        void BeginTick(PrototypeWorld& world, float dt);
        void UpdateCitizen(PrototypeWorld& world, std::size_t index, float dt);
        bool CanStand(Position position, float radius = .22f) const;
        bool CanSee(Position from, Position to) const;
        bool PlanPath(Position from, Position to, std::vector<Position>& route, bool monster);
        void MonsterDamage(PrototypeWorld& world,
                           std::size_t victim,
                           float amount,
                           std::uint64_t monster);
        void RewardMonsterKill(PrototypeWorld& world, std::size_t citizen, bool boss);
        bool Interact(PrototypeWorld& world);
        void Choose(PrototypeWorld& world, int choice);
        void PlayerTrade(PrototypeWorld& world, bool buy);
        void PlayerAttack(PrototypeWorld& world);
        void PlayerRest(PrototypeWorld& world);
        bool ClearWantedOnRebirth(PrototypeWorld& world);
        int WantedFine() const;
        float WantedSecondsRemaining() const;

        bool WantedPursued() const
        {
            return wantedPursued;
        }

        std::uint64_t TownAlertEnemy(int town) const
        {
            return townAlerts[town].enemy;
        }

        void Write(std::ostream& out) const;
        bool Read(std::istream& in, std::size_t heirs);
        // Atomic resource transfers shared by NPC and player transactions.
        bool Exchange(int town, int& coins, int& goods, bool buy, int price);

    private:
        struct TownMonsterAlert
        {
            std::uint64_t enemy = 0;
            double expires = 0;
            bool central = false;
        };

        std::array<TownMonsterAlert, TownCount> townAlerts{};
        float townDefenseTimer = 0;

        struct GuardPursuit
        {
            int citizen = -1;
            Position lastSeen;
            double lastSeenAt = 0;
        };

        std::array<GuardPursuit, 3> wantedGuards{};
        float wantedHiddenTime = 0, wantedScan = 0;
        bool wantedPursued = false;
        std::size_t actorsCreated = 0, heirsCreated = 0;
        bool terrainReady = false;
        std::vector<unsigned char> walkable;
        float playerAttackTimer = 0, logTimer = 0;
        float communicationTimer = 0, publicationTimer = 0;
        int pathBudget = 4;
        int monsterPathBudget = 4;
        std::uint64_t pathsBuilt = 0, choicesMade = 0;
        void Decide(PrototypeWorld& world, std::size_t index);
        void Move(Citizen& citizen, float dt);
        void Damage(PrototypeWorld& world, int attacker, int victim, float amount, bool robbery);
        void Record(
            PrototypeWorld& world, SocietyEvent kind, int actor, int subject, int amount, int town);
        void SetActivity(Citizen& citizen,
                         Activity activity,
                         Position destination,
                         int target = -1);
        void PrepareTerrain(const PrototypeWorld& world);
        void AddResidents(int first, int end);
        int TradingTown(const Citizen& citizen, bool buy, int excluded = -1) const;
        bool LearnNews(PrototypeWorld& world, int receiver, int report, int sender);
        bool UpdateThreat(PrototypeWorld& world, std::size_t index, float dt);
        void UpdateTownDefense(PrototypeWorld& world, float dt);
        void ReportTownMonster(
            PrototypeWorld& world, int town, std::uint64_t enemy, int witness, bool central);
        void UpdateWanted(PrototypeWorld& world, float dt);
        void ClearWanted(PrototypeWorld& world, int town, int amount);
        int GuardPursuitSlot(std::size_t index) const;
        Position PlayerChaseGoal(const PrototypeWorld& world, std::size_t index, int slot) const;
    };
}
