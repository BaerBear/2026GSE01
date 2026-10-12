#include "WorldSnapshot.h"
#include "PrototypeWorld.h"
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>

namespace prototype
{
    namespace
    {
        void Text(std::ostream& out, const std::wstring& text)
        {
            // Windows wchar_t is UTF-16; JSON supports escaped surrogate pairs.
            constexpr char hex[] = "0123456789abcdef";
            out << '"';
            for (wchar_t value : text)
            {
                const auto code = static_cast<unsigned short>(value);
                out << "\\u" << hex[(code >> 12) & 15] << hex[(code >> 8) & 15]
                    << hex[(code >> 4) & 15] << hex[code & 15];
            }
            out << '"';
        }

        double Number(double value)
        {
            return std::isfinite(value) ? value : 0;
        }

        void Location(std::ostream& out, const Position& position)
        {
            out << "{\"chunkX\":" << position.cx << ",\"chunkY\":" << position.cy
                << ",\"x\":" << Number(position.x) << ",\"y\":" << Number(position.y) << '}';
        }

        template <std::size_t N> void Numbers(std::ostream& out, const std::array<float, N>& values)
        {
            out << '[';
            for (std::size_t i = 0; i < N; ++i)
            {
                if (i)
                    out << ',';
                out << Number(values[i]);
            }
            out << ']';
        }
    } // namespace

    std::string BuildWorldSnapshot(const PrototypeWorld& world, std::uint64_t sequence,
                                   std::int64_t capturedAtUnixMs)
    {
        const auto& society = world.society;
        std::size_t monsters = 0, bosses = 0;
        for (const auto& enemy : world.combat.enemies)
        {
            if (enemy.health > 0)
            {
                ++monsters;
                if (enemy.boss)
                    ++bosses;
            }
        }
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << std::setprecision(10);
        const auto alive = society.Living();
        out << "{\"schemaVersion\":1,\"type\":\"world.snapshot\",\"sequence\":" << sequence
            << ",\"capturedAtUnixMs\":" << capturedAtUnixMs
            << ",\"worldTimeSeconds\":" << Number(world.clock)
            << ",\"summary\":{\"npcTotal\":" << society.citizens.size() << ",\"npcAlive\":" << alive
            << ",\"npcDead\":" << society.citizens.size() - alive
            << ",\"monstersAlive\":" << monsters << ",\"bossesAlive\":" << bosses
            << ",\"loadedChunks\":" << world.chunks.size()
            << ",\"eventTotal\":" << society.history.size() << "},\"towns\":[";

        for (std::size_t townId = 0; townId < society.towns.size(); ++townId)
        {
            if (townId)
                out << ',';
            const auto& town = society.towns[townId];
            std::size_t residents = 0, living = 0, present = 0, fighting = 0;
            std::int64_t coins = 0, goods = 0, crime = 0;
            double health = 0, maximumHealth = 0, insight = 0;
            std::array<int, 6> professions{};
            std::array<int, 7> activities{};
            for (const auto& citizen : society.citizens)
            {
                if (citizen.health > 0 && SettlementWorld::TownAt(citizen.position) == int(townId))
                    ++present;
                if (citizen.home != int(townId))
                    continue;
                ++residents;
                if (citizen.health <= 0)
                    continue;
                ++living;
                coins += citizen.coins;
                goods += citizen.goods;
                crime += citizen.crime;
                health += Number(citizen.health);
                maximumHealth += Number(citizen.maximumHealth);
                insight += Number(citizen.insight);
                ++professions[static_cast<std::size_t>(citizen.profession)];
                ++activities[static_cast<std::size_t>(citizen.activity)];
                if (citizen.activity == Activity::Raid)
                    ++fighting;
            }
            out << "{\"id\":" << townId << ",\"name\":";
            Text(out, SettlementWorld::TownName(int(townId)));
            out << ",\"treasury\":" << town.treasury << ",\"stock\":" << town.stock
                << ",\"relief\":" << town.relief
                << ",\"restored\":" << (town.restored ? "true" : "false")
                << ",\"buyFromNpcPrice\":" << society.Price(int(townId))
                << ",\"sellToPlayerPrice\":" << society.Price(int(townId)) + 2
                << ",\"residents\":" << residents << ",\"aliveResidents\":" << living
                << ",\"deadResidents\":" << residents - living << ",\"presentAlive\":" << present
                << ",\"residentCoins\":" << coins << ",\"residentGoods\":" << goods
                << ",\"residentCrime\":" << crime << ",\"raidingResidents\":" << fighting
                << ",\"healthPercent\":" << (maximumHealth > 0 ? health * 100 / maximumHealth : 0)
                << ",\"averageInsight\":" << (living ? insight / living : 0)
                << ",\"professions\":[";
            for (std::size_t i = 0; i < professions.size(); ++i)
            {
                if (i)
                    out << ',';
                out << "{\"name\":";
                Text(out, SettlementWorld::JobName(static_cast<Profession>(i)));
                out << ",\"count\":" << professions[i] << '}';
            }
            out << "],\"activities\":[";
            for (std::size_t i = 0; i < activities.size(); ++i)
            {
                if (i)
                    out << ',';
                out << "{\"name\":";
                Text(out, SettlementWorld::ActivityName(static_cast<Activity>(i)));
                out << ",\"count\":" << activities[i] << '}';
            }
            out << "]}";
        }

        out << "],\"npcs\":[";
        for (std::size_t i = 0; i < society.citizens.size(); ++i)
        {
            if (i)
                out << ',';
            const auto& citizen = society.citizens[i];
            out << "{\"id\":" << i << ",\"name\":";
            Text(out, society.Name(i));
            out << ",\"profession\":";
            Text(out, SettlementWorld::JobName(citizen.profession));
            out << ",\"activity\":";
            Text(out, SettlementWorld::ActivityName(citizen.activity));
            out << ",\"ambition\":";
            Text(out, SettlementWorld::AmbitionName(citizen.ambition));
            out << ",\"alive\":" << (citizen.health > 0 ? "true" : "false")
                << ",\"homeTownId\":" << citizen.home
                << ",\"currentTownId\":" << SettlementWorld::TownAt(citizen.position)
                << ",\"health\":" << Number(citizen.health)
                << ",\"maximumHealth\":" << Number(citizen.maximumHealth)
                << ",\"coins\":" << citizen.coins << ",\"goods\":" << citizen.goods
                << ",\"crime\":" << citizen.crime << ",\"insight\":" << Number(citizen.insight)
                << ",\"hunger\":" << Number(citizen.hunger) << ",\"targetKind\":\""
                << (citizen.activity == Activity::Hunt                           ? "huntingSite"
                    : citizen.activity == Activity::Raid && citizen.target == -2 ? "player"
                    : citizen.activity == Activity::Raid && citizen.target >= 0  ? "npc"
                                                                                 : "none")
                << "\",\"targetId\":" << citizen.target << ",\"heirIndex\":" << citizen.heir
                << ",\"clues\":" << citizen.clues << ",\"decisions\":" << citizen.decisions
                << ",\"weights\":";
            Numbers(out, citizen.weights);
            out << ",\"relationship\":";
            Numbers(out, citizen.relationship);
            out << ",\"position\":";
            Location(out, citizen.position);
            out << ",\"destination\":";
            Location(out, citizen.destination);
            out << '}';
        }
        out << "],\"wildlifeResources\":";
        Numbers(out, society.wildlife);
        out << ",\"recentEvents\":[";
        const auto first = society.history.size() > 20 ? society.history.size() - 20 : 0;
        for (std::size_t i = first; i < society.history.size(); ++i)
        {
            if (i != first)
                out << ',';
            const auto& event = society.history[i];
            out << "{\"time\":" << Number(event.time) << ",\"kind\":" << int(event.kind)
                << ",\"actor\":" << event.actor << ",\"subject\":" << event.subject
                << ",\"townId\":" << event.town << ",\"amount\":" << event.amount << ",\"text\":";
            Text(out, society.EventText(event));
            out << '}';
        }
        out << "]}";
        return out.str();
    }
} // namespace prototype
