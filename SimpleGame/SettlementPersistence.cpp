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

        bool Bound(float value, float max)
        {
            return std::isfinite(value) && value >= 0 && value <= max;
        }
    }

    void SettlementWorld::Write(std::ostream& out) const
    {
        out << std::setprecision(17) << "SETTLEMENT_WORLD_7\n"
            << playerCoins << ' ' << playerGoods << ' ' << playerCrime << ' ' << ledger << '\n';
        for (const auto& town : towns)
        {
            out << town.treasury << ' ' << town.stock << ' ' << town.relief << ' ' << town.restored
                << '\n';
            for (int report : town.knownNews)
                out << report << ' ';
            out << '\n';
        }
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
            out << ' ' << c.house << ' ' << c.letter << ' ' << c.moveTown << ' ' << c.moveNews
                << ' ' << c.migrationCooldown << ' ' << c.informationTimer;
            for (int report : c.knownNews)
                out << ' ' << report;
            out << ' ' << c.recovering << '\n';
        }
        out << history.size() << '\n';
        for (const auto& e : history)
            out << e.time << ' ' << int(e.kind) << ' ' << e.actor << ' ' << e.subject << ' '
                << e.amount << ' ' << e.town << '\n';
        out << homes.size() << '\n';
        for (const auto& home : homes)
            out << home.town << ' ' << home.lot << ' ' << home.owner << '\n';
        out << news.size() << '\n';
        for (const auto& report : news)
            out << report.town << ' ' << report.source << ' ' << report.time << ' ' << report.wealth
                << ' ' << report.safety << ' ' << report.insight << '\n';
        out << letters.size() << '\n';
        for (const auto& letter : letters)
            out << letter.news << ' ' << letter.from << ' ' << letter.to << ' ' << letter.carrier
                << ' ' << int(letter.state) << ' ' << letter.created << ' ' << letter.completed
                << '\n';
    }

    bool SettlementWorld::Read(std::istream& in, std::size_t heirs)
    {
        // Stage every field before replacing live records. No actors or disk writes here.
        SettlementWorld staged;
        std::string version;
        if (!(in >> version) ||
            (version != "SETTLEMENT_WORLD_1" && version != "SETTLEMENT_WORLD_2" &&
             version != "SETTLEMENT_WORLD_3" && version != "SETTLEMENT_WORLD_4" &&
             version != "SETTLEMENT_WORLD_5" && version != "SETTLEMENT_WORLD_6" &&
             version != "SETTLEMENT_WORLD_7") ||
            !(in >> staged.playerCoins >> staged.playerGoods >> staged.playerCrime >>
              staged.ledger) ||
            staged.playerCoins < 0 || staged.playerCoins > 1000000 || staged.playerGoods < 0 ||
            staged.playerGoods > 999 || staged.playerCrime < 0 || staged.playerCrime > 1000 ||
            staged.ledger < 0 || staged.ledger > 2 || heirs > 1000000)
            return false;
        const bool advanced = version == "SETTLEMENT_WORLD_7";
        const bool compact = advanced || version == "SETTLEMENT_WORLD_6";
        const bool large = compact || version == "SETTLEMENT_WORLD_5";
        const bool expanded =
            large || version == "SETTLEMENT_WORLD_3" || version == "SETTLEMENT_WORLD_4";
        const int storedChunkSize = (large || version == "SETTLEMENT_WORLD_4") ? ChunkSize : 8;
        const int savedTowns = expanded ? TownCount : 2;
        for (int townId = 0; townId < savedTowns; ++townId)
        {
            auto& town = staged.towns[townId];
            if (!(in >> town.treasury >> town.stock >> town.relief >> town.restored) ||
                town.treasury < 0 || town.treasury > 1000000 || town.stock < 0 ||
                town.stock > 10000 || town.relief < 0 || town.relief > 10000 ||
                town.restored != (town.relief >= 3))
                return false;
            if (large)
                for (auto& report : town.knownNews)
                    if (!(in >> report) || report < -1 || report >= 1000000)
                        return false;
        }
        for (auto& stock : staged.wildlife)
            if (!(in >> stock) || !Bound(stock, 12))
                return false;
        std::size_t count = 0;
        const int authored = large ? InitialCitizenCount : expanded ? LegacyCitizenCount : 12;
        if (!(in >> count) || count != authored + heirs)
            return false;
        std::array<bool, InitialCitizenCount> rosterSeen{};
        std::vector<bool> heirSeen(heirs, false);
        for (std::size_t i = 0; i < count; ++i)
        {
            Citizen c;
            int job, activity, ambition;
            if (!ReadPoint(in, c.position, storedChunkSize, large) ||
                !ReadPoint(in, c.destination, storedChunkSize, large) ||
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
            if (job < 0 || job > 5 || activity < 0 ||
                activity > (advanced ? int(Activity::FightMonster)
                            : large  ? int(Activity::Migrate)
                                     : 6) ||
                ambition < 0 || ambition > 2 || c.home < 0 || c.home >= savedTowns ||
                c.target < -2 || c.target >= int(count) || c.heir < -1 ||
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
                if (c.rosterId < 0 || c.rosterId >= authored || rosterSeen[c.rosterId])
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
            if (large)
            {
                if (!(in >> c.house >> c.letter >> c.moveTown >> c.moveNews >>
                      c.migrationCooldown >> c.informationTimer) ||
                    c.house < -1 || c.letter < -1 || c.letter >= 1000000 || c.moveTown < -1 ||
                    c.moveTown >= TownCount || c.moveNews < -1 || c.moveNews >= 1000000 ||
                    !Bound(c.migrationCooldown, 180) || !Bound(c.informationTimer, 6))
                    return false;
                for (auto& report : c.knownNews)
                    if (!(in >> report) || report < -1 || report >= 1000000)
                        return false;
                if (advanced && !(in >> c.recovering))
                    return false;
            }
            else
            {
                // Keep identity, wealth, death and history; relocate residents to their new district.
                c.position = Center(c.home);
                c.destination = c.position;
                if (c.health > 0)
                    activity = int(Activity::Rest);
                c.target = -1;
            }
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
                kind > int(advanced                          ? SocietyEvent::MonsterSlain
                           : large                           ? SocietyEvent::MailLost
                           : version == "SETTLEMENT_WORLD_1" ? SocietyEvent::WantedCleared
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
        if (!large)
            staged.AddResidents(authored, InitialCitizenCount);
        else
        {
            if (!(in >> count) || count > TownCount * HouseLotCount)
                return false;
            std::array<std::array<bool, HouseLotCount>, TownCount> occupied{};
            for (std::size_t i = 0; i < count; ++i)
            {
                Home home;
                if (!(in >> home.town >> home.lot >> home.owner) || home.town < 0 ||
                    home.town >= TownCount || home.lot < 0 || home.lot >= HouseLotCount ||
                    home.owner < -1 || home.owner >= int(staged.citizens.size()) ||
                    occupied[home.town][home.lot])
                    return false;
                occupied[home.town][home.lot] = true;
                staged.homes.push_back(home);
            }
            if (!(in >> count) || count > 1000000)
                return false;
            for (std::size_t i = 0; i < count; ++i)
            {
                TownNews report;
                if (!(in >> report.town >> report.source >> report.time >> report.wealth >>
                      report.safety >> report.insight) ||
                    report.town < 0 || report.town >= TownCount || report.source < 0 ||
                    report.source >= int(staged.citizens.size()) || !std::isfinite(report.time) ||
                    report.time < 0 || report.time > 1e9 || !Bound(report.wealth, 100) ||
                    !Bound(report.safety, 100) || !Bound(report.insight, 100))
                    return false;
                staged.news.push_back(report);
            }
            if (!(in >> count) || count > 1000000)
                return false;
            for (std::size_t i = 0; i < count; ++i)
            {
                Letter letter;
                int state;
                if (!(in >> letter.news >> letter.from >> letter.to >> letter.carrier >> state >>
                      letter.created >> letter.completed) ||
                    letter.news < 0 || letter.news >= int(staged.news.size()) || letter.from < 0 ||
                    letter.from >= TownCount || letter.to < 0 || letter.to >= TownCount ||
                    letter.from == letter.to || letter.carrier < -1 ||
                    letter.carrier >= int(staged.citizens.size()) || state < 0 || state > 3 ||
                    !std::isfinite(letter.created) || !std::isfinite(letter.completed) ||
                    letter.created < 0 || letter.created > 1e9 || letter.completed < 0 ||
                    letter.completed > 1e9)
                    return false;
                letter.state = static_cast<MailState>(state);
                if (staged.news[letter.news].town != letter.from ||
                    ((letter.state == MailState::Waiting) != (letter.carrier == -1)) ||
                    ((letter.state == MailState::Waiting || letter.state == MailState::Carried)
                         ? letter.completed != 0
                         : letter.completed < letter.created))
                    return false;
                staged.letters.push_back(letter);
            }
            auto validKnowledge = [&staged](const NewsKnowledge& knowledge)
            {
                for (int town = 0; town < TownCount; ++town)
                {
                    const int report = knowledge[town];
                    if (report >= int(staged.news.size()) ||
                        (report >= 0 && staged.news[report].town != town))
                        return false;
                }
                return true;
            };
            for (const auto& town : staged.towns)
                if (!validKnowledge(town.knownNews))
                    return false;
            for (std::size_t i = 0; i < staged.citizens.size(); ++i)
            {
                const auto& c = staged.citizens[i];
                if (!validKnowledge(c.knownNews) || c.house < 0 ||
                    c.house >= int(staged.homes.size()) || staged.homes[c.house].owner != int(i) ||
                    staged.homes[c.house].town != c.home ||
                    c.letter >= int(staged.letters.size()) || c.moveNews >= int(staged.news.size()))
                    return false;
                if (c.activity == Activity::DeliverMail &&
                    (c.letter < 0 || staged.letters[c.letter].carrier != int(i) ||
                     staged.letters[c.letter].state != MailState::Carried))
                    return false;
                if ((c.letter >= 0) != (c.activity == Activity::DeliverMail))
                    return false;
                if ((c.activity == Activity::Migrate) != (c.moveTown >= 0) ||
                    (c.moveTown >= 0 && (c.moveTown == c.home || c.moveNews < 0 ||
                                         staged.news[c.moveNews].town != c.moveTown)))
                    return false;
            }
            for (std::size_t i = 0; i < staged.homes.size(); ++i)
                if (staged.homes[i].owner >= 0 &&
                    staged.citizens[staged.homes[i].owner].house != int(i))
                    return false;
            for (std::size_t i = 0; i < staged.letters.size(); ++i)
                if (staged.letters[i].state == MailState::Carried &&
                    (staged.letters[i].carrier < 0 ||
                     staged.citizens[staged.letters[i].carrier].letter != int(i)))
                    return false;
        }
        if (!large)
        {
            staged.EnsureHomes();
            for (auto& c : staged.citizens)
            {
                c.position = staged.HomeDoor(c);
                c.destination = c.position;
            }
        }
        if (large && !compact)
        {
            if (!staged.CompactHomes())
                return false;
            for (auto& c : staged.citizens)
            {
                if (c.activity == Activity::Rest)
                    c.destination = staged.HomeDoor(c);
                if (c.activity == Activity::Trade)
                    c.destination = Market(c.home);
                if (c.activity == Activity::Migrate)
                    c.destination = Market(c.moveTown);
                if (c.activity == Activity::DeliverMail)
                    c.destination = Market(staged.letters[c.letter].to);
                c.route.clear();
                c.waypoint = 0;
                c.repath = 0;
            }
        }
        for (auto& c : staged.citizens)
            if (c.activity == Activity::Flee || c.activity == Activity::FightMonster)
            {
                // Scene IDs are not durable identities; sense the current actors again next tick.
                c.activity = Activity::Rest;
                c.target = -1;
                c.destination = staged.HomeDoor(c);
                c.decision = 0;
            }
        staged.heirsCreated = heirs;
        *this = std::move(staged);
        return true;
    }
}
