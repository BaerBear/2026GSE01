#include "SettlementWorld.h"
#include <cmath>
#include <iomanip>
#include <istream>
#include <ostream>
#include <utility>

namespace prototype
{
    namespace
    {
        void WritePoint(std::ostream& out, const Position& p)
        {
            out << p.cx << ' ' << p.cy << ' ' << p.x << ' ' << p.y << ' ';
        }

        bool ReadPoint(std::istream& in, Position& p, int storedChunkSize)
        {
            if (!(in >> p.cx >> p.cy >> p.x >> p.y) || p.cx < -2 || p.cx > 2 || p.cy < -2 ||
                p.cy > 2 || !std::isfinite(p.x) || !std::isfinite(p.y) || p.x < 0 ||
                p.x >= storedChunkSize || p.y < 0 || p.y >= storedChunkSize)
                return false;
            p.x *= float(ChunkSize) / storedChunkSize;
            p.y *= float(ChunkSize) / storedChunkSize;
            return true;
        }

        bool Bound(float value, float max)
        {
            return std::isfinite(value) && value >= 0 && value <= max;
        }
    }

    void SettlementWorld::Write(std::ostream& out) const
    {
        out << std::setprecision(17) << "SETTLEMENT_WORLD_4\n"
            << playerCoins << ' ' << playerGoods << ' ' << playerCrime << ' ' << ledger << '\n';
        for (const auto& town : towns)
            out << town.treasury << ' ' << town.stock << ' ' << town.relief << ' ' << town.restored
                << '\n';
        for (float stock : wildlife)
            out << stock << ' ';
        out << '\n' << citizens.size() << '\n';
        for (const auto& c : citizens)
        {
            WritePoint(out, c.position);
            WritePoint(out, c.destination);
            out << int(c.profession) << ' ' << int(c.activity) << ' ' << int(c.ambition) << ' '
                << c.home << ' ' << c.target << ' ' << c.heir << ' ' << c.coins << ' ' << c.goods
                << ' ' << c.crime << ' ' << c.health << ' ' << c.maximumHealth << ' ' << c.insight
                << ' ' << c.hunger << ' ' << c.decision << ' ' << c.work << ' ' << c.attack << ' '
                << c.clues << ' ' << c.decisions << ' ' << c.rosterId;
            for (float weight : c.weights)
                out << ' ' << weight;
            for (float relationship : c.relationship)
                out << ' ' << relationship;
            out << '\n';
        }
        out << history.size() << '\n';
        for (const auto& e : history)
            out << e.time << ' ' << int(e.kind) << ' ' << e.actor << ' ' << e.subject << ' '
                << e.amount << ' ' << e.town << '\n';
    }

    bool SettlementWorld::Read(std::istream& in, std::size_t heirs)
    {
        // Stage every field before replacing live records. No actors or disk writes here.
        SettlementWorld staged;
        std::string version;
        if (!(in >> version) ||
            (version != "SETTLEMENT_WORLD_1" && version != "SETTLEMENT_WORLD_2" &&
             version != "SETTLEMENT_WORLD_3" && version != "SETTLEMENT_WORLD_4") ||
            !(in >> staged.playerCoins >> staged.playerGoods >> staged.playerCrime >>
              staged.ledger) ||
            staged.playerCoins < 0 || staged.playerCoins > 1000000 || staged.playerGoods < 0 ||
            staged.playerGoods > 999 || staged.playerCrime < 0 || staged.playerCrime > 1000 ||
            staged.ledger < 0 || staged.ledger > 2 || heirs > 1000000)
            return false;
        const bool expanded = version == "SETTLEMENT_WORLD_3" || version == "SETTLEMENT_WORLD_4";
        const int storedChunkSize = version == "SETTLEMENT_WORLD_4" ? ChunkSize : 8;
        const int savedTowns = expanded ? TownCount : 2;
        for (int townId = 0; townId < savedTowns; ++townId)
        {
            auto& town = staged.towns[townId];
            if (!(in >> town.treasury >> town.stock >> town.relief >> town.restored) ||
                town.treasury < 0 || town.treasury > 1000000 || town.stock < 0 ||
                town.stock > 10000 || town.relief < 0 || town.relief > 10000 ||
                town.restored != (town.relief >= 3))
                return false;
        }
        for (auto& stock : staged.wildlife)
            if (!(in >> stock) || !Bound(stock, 12))
                return false;
        std::size_t count = 0;
        if (!(in >> count) || count != (expanded ? InitialCitizenCount : 12) + heirs)
            return false;
        std::array<bool, InitialCitizenCount> rosterSeen{};
        std::vector<bool> heirSeen(heirs, false);
        for (std::size_t i = 0; i < count; ++i)
        {
            Citizen c;
            int job, activity, ambition;
            if (!ReadPoint(in, c.position, storedChunkSize) ||
                !ReadPoint(in, c.destination, storedChunkSize) ||
                !(in >> job >> activity >> ambition >> c.home >> c.target >> c.heir >> c.coins >>
                  c.goods >> c.crime >> c.health >> c.maximumHealth >> c.insight >> c.hunger >>
                  c.decision >> c.work >> c.attack >> c.clues >> c.decisions))
                return false;
            if (expanded)
            {
                if (!(in >> c.rosterId))
                    return false;
            }
            else
                c.rosterId = i < 12 ? int(i) : -1;
            if (job < 0 || job > 5 || activity < 0 || activity > 6 || ambition < 0 ||
                ambition > 2 || c.home < 0 || c.home >= savedTowns || c.target < -2 ||
                c.target >= int(count) || c.heir < -1 ||
                (!expanded && c.heir != (i < 12 ? -1 : int(i - 12))) || c.coins < 0 ||
                c.coins > 1000000 || c.goods < 0 || c.goods > 999 || c.crime < 0 ||
                c.crime > 1000 || !Bound(c.maximumHealth, 160) || c.maximumHealth < 100 ||
                !Bound(c.health, c.maximumHealth) || !Bound(c.insight, 100) ||
                !Bound(c.hunger, 100) || !std::isfinite(c.decision) || c.decision > 3 ||
                c.decision < -1000000000.f || !Bound(c.work, 1000000000.f) ||
                !Bound(c.attack, 1.4f) || c.clues > 3 ||
                ((c.health == 0) != (activity == int(Activity::Dead))))
                return false;
            if (c.heir >= 0)
            {
                if (std::size_t(c.heir) >= heirs || heirSeen[c.heir] || c.rosterId != -1)
                    return false;
                heirSeen[c.heir] = true;
            }
            else
            {
                if (c.rosterId < 0 || c.rosterId >= (expanded ? InitialCitizenCount : 12) ||
                    rosterSeen[c.rosterId])
                    return false;
                rosterSeen[c.rosterId] = true;
            }
            if (activity == int(Activity::Raid) && (c.target == -1 || c.target == int(i)))
                return false;
            for (auto& weight : c.weights)
                if (!(in >> weight) || !Bound(weight, 1))
                    return false;
            for (auto& relationship : c.relationship)
                if (!(in >> relationship) || !Bound(relationship, 100))
                    return false;
            c.profession = static_cast<Profession>(job);
            c.activity = static_cast<Activity>(activity);
            c.ambition = static_cast<Ambition>(ambition);
            staged.citizens.push_back(std::move(c));
        }
        if (!(in >> count) || count > 1000000)
            return false;
        double lastTime = 0;
        for (std::size_t i = 0; i < count; ++i)
        {
            SocietyRecord e;
            int kind;
            if (!(in >> e.time >> kind >> e.actor >> e.subject >> e.amount >> e.town) ||
                !std::isfinite(e.time) || e.time < lastTime || e.time > 1e9 || kind < 0 ||
                kind > int(version == "SETTLEMENT_WORLD_1" ? SocietyEvent::Fine
                                                           : SocietyEvent::Rumor) ||
                e.actor < -1 || e.actor >= int(staged.citizens.size()) || e.subject < -1 ||
                e.subject >= int(staged.citizens.size()) || e.amount < -1000000 ||
                e.amount > 1000000 || e.town < 0 || e.town >= savedTowns)
                return false;
            lastTime = e.time;
            e.kind = static_cast<SocietyEvent>(kind);
            staged.history.push_back(e);
        }
        // Append new residents AFTER legacy heirs. Existing actor/history target indices
        // must never shift when an old save grows from two settlements to seven.
        if (!expanded)
            staged.AddResidents(12, InitialCitizenCount);
        staged.heirsCreated = heirs;
        *this = std::move(staged);
        return true;
    }
}
