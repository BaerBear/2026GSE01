#include "SettlementWorld.h"
#include "PrototypeWorld.h"
#include "PerformanceLog.h"
#include <algorithm>
#include <cmath>

namespace prototype
{
    void SettlementWorld::PublishNews(PrototypeWorld& world, int town, int source)
    {
        if (news.size() >= 999000 || town < 0 || town >= TownCount || source < 0 ||
            source >= int(citizens.size()) || citizens[source].health <= 0 ||
            TownAt(citizens[source].position) != town)
            return;
        TownNews report;
        report.town = town;
        report.source = source;
        report.time = world.clock;
        float crime = 0, insight = 0;
        int present = 0;
        for (const auto& c : citizens)
            if (c.health > 0 && TownAt(c.position) == town)
            {
                ++present;
                crime += c.crime;
                insight += c.insight;
            }
        report.wealth = (std::min)(100.f, towns[town].stock * .6f + towns[town].treasury * .04f);
        report.safety = (std::max)(0.f, 80.f + (towns[town].restored ? 20 : 0) - crime * 2);
        report.insight =
            (town == 3 || town == 4 ? 35.f : 10.f) + (present ? insight / present * .65f : 0);
        news.push_back(report);
        towns[town].knownNews[town] = int(news.size() - 1);
        if (source >= 0)
            citizens[source].knownNews[town] = int(news.size() - 1);
    }

    bool SettlementWorld::LearnNews(PrototypeWorld& world, int receiver, int report, int sender)
    {
        if (report < 0 || report >= int(news.size()) || receiver < 0 ||
            receiver >= int(citizens.size()) || citizens[receiver].health <= 0)
            return false;
        auto& recipient = citizens[receiver];
        const auto& item = news[report];
        if (recipient.knownNews[item.town] >= report)
            return false;
        recipient.knownNews[item.town] = report;
        if (item.town != recipient.home)
            Record(world,
                   SocietyEvent::Rumor,
                   sender,
                   receiver,
                   1000 + report,
                   (std::max)(0, TownAt(recipient.position)));
        return true;
    }

    void SettlementWorld::TickCommunication(PrototypeWorld& world, float dt)
    {
        publicationTimer -= dt;
        if (news.empty() || publicationTimer <= 0)
        {
            publicationTimer = 30;
            for (int town = 0; town < TownCount; ++town)
            {
                int witness = -1;
                for (std::size_t i = 0; i < citizens.size(); ++i)
                    if (citizens[i].health > 0 && TownAt(citizens[i].position) == town)
                    {
                        witness = int(i);
                        break;
                    }
                // A deserted village cannot invent a sender or dispatch new mail.
                if (witness < 0)
                    continue;
                PublishNews(world, town, witness);
                int destination = -1;
                float nearest = 1e9f;
                for (int other = 0; other < TownCount; ++other)
                {
                    if (other == town)
                        continue;
                    bool pending = false;
                    for (const auto& letter : letters)
                        pending |= letter.from == town && letter.to == other &&
                                   (letter.state == MailState::Waiting ||
                                    letter.state == MailState::Carried);
                    const float distance = Distance(Center(town), Center(other));
                    if (!pending && distance < nearest)
                    {
                        destination = other;
                        nearest = distance;
                    }
                }
                if (destination >= 0 && letters.size() < 1000000)
                {
                    const int report = towns[town].knownNews[town];
                    letters.push_back(
                        {report, town, destination, -1, MailState::Waiting, world.clock, 0});
                    Record(
                        world, SocietyEvent::MailSent, witness, -1, int(letters.size() - 1), town);
                }
            }
        }
        communicationTimer -= dt;
        if (communicationTimer > 0)
            return;
        communicationTimer = 1;
        for (std::size_t i = 0; i < citizens.size(); ++i)
        {
            auto& c = citizens[i];
            if (c.health <= 0)
                continue;
            c.informationTimer -= 1;
            if (c.informationTimer > 0)
                continue;
            c.informationTimer = 6;
            const int town = TownAt(c.position);
            // Boards are physical: the NPC must actually reach the market.
            if (town >= 0 && Distance(c.position, Market(town)) < 5)
            {
                for (int origin = 0; origin < TownCount; ++origin)
                {
                    if (c.knownNews[origin] > towns[town].knownNews[origin])
                        towns[town].knownNews[origin] = c.knownNews[origin];
                    LearnNews(world, int(i), towns[town].knownNews[origin], -1);
                }
            }
            // One nearby listener per visit; no instantaneous NPC-to-NPC world broadcast.
            for (std::size_t j = 0; j < citizens.size(); ++j)
            {
                if (i == j || citizens[j].health <= 0 ||
                    Distance(c.position, citizens[j].position) > 2.5f)
                    continue;
                bool changed = false;
                for (int origin = 0; origin < TownCount; ++origin)
                    if (c.knownNews[origin] > citizens[j].knownNews[origin])
                    {
                        changed = LearnNews(world, int(j), c.knownNews[origin], int(i));
                        if (changed)
                            break;
                    }
                if (changed)
                    break;
            }
        }
    }

    float SettlementWorld::NewsScore(const Citizen& c, const TownNews& report) const
    {
        if (c.weights[1] >= .7f)
            return report.wealth * .65f + (100 - report.safety) * .55f;
        if (c.ambition == Ambition::Insight)
            return report.insight * .8f + report.safety * .2f;
        if (c.ambition == Ambition::Vitality)
            return report.safety * .75f + report.wealth * .25f;
        return report.wealth * .8f + report.safety * .2f;
    }

    bool SettlementWorld::PlanMigration(PrototypeWorld& world, std::size_t index)
    {
        auto& c = citizens[index];
        if (c.health <= 0 || c.migrationCooldown > 0 || c.letter >= 0 || c.moveTown >= 0)
            return false;
        c.migrationCooldown = 90;
        const int own = c.knownNews[c.home];
        if (own < 0)
            return false;
        const float baseline = NewsScore(c, news[own]);
        float best = baseline + 12; // Home attachment / moving cost prevents constant churn.
        int report = -1;
        for (int town = 0; town < TownCount; ++town)
        {
            const int id = c.knownNews[town];
            if (town == c.home || id < 0 || world.clock - news[id].time > 300)
                continue;
            const float score = NewsScore(c, news[id]);
            if (score > best)
            {
                report = id;
                best = score;
            }
        }
        if (report < 0)
            return false;
        c.moveTown = news[report].town;
        c.moveNews = report;
        SetActivity(c, Activity::Migrate, Market(c.moveTown));
        Record(world, SocietyEvent::MigrationPlanned, int(index), -1, c.home, c.moveTown);
        return true;
    }

    bool SettlementWorld::TakeLetter(PrototypeWorld& world, std::size_t index)
    {
        auto& c = citizens[index];
        if (c.health <= 0 || c.letter >= 0 || c.moveTown >= 0 ||
            c.profession == Profession::Raider || c.profession == Profession::Guard ||
            c.profession == Profession::Keeper)
            return false;
        const int town = TownAt(c.position);
        // Move to the local post board first, rather than picking up mail remotely.
        for (std::size_t i = 0; i < letters.size(); ++i)
        {
            auto& letter = letters[i];
            if (letter.state != MailState::Waiting || letter.from != town)
                continue;
            if (Distance(c.position, Market(town)) > 2)
            {
                if (c.profession == Profession::Merchant)
                {
                    SetActivity(c, Activity::Trade, Market(town));
                    return true;
                }
                return false;
            }
            c.letter = int(i);
            letter.carrier = int(index);
            letter.state = MailState::Carried;
            LearnNews(world, int(index), letter.news, -1);
            SetActivity(c, Activity::DeliverMail, Market(letter.to));
            return true;
        }
        return false;
    }

    void SettlementWorld::FinishMigration(PrototypeWorld& world, std::size_t index)
    {
        auto& c = citizens[index];
        if (c.health <= 0 || c.moveTown < 0 || TownAt(c.position) != c.moveTown ||
            Distance(c.position, Market(c.moveTown)) > .25f)
            return;
        const int nextHouse = AllocateHome(int(index), c.moveTown);
        if (nextHouse >= 0)
        {
            const int previous = c.home;
            if (c.house >= 0)
                homes[c.house].owner = -1;
            c.house = nextHouse;
            c.home = c.moveTown;
            Record(world, SocietyEvent::Migration, int(index), -1, previous, c.home);
        }
        else
            PerformanceLog::Get().Event("migration_refused no_home citizen=" +
                                        std::to_string(index));
        c.moveTown = -1;
        c.migrationCooldown = 180;
        SetActivity(c, Activity::Rest, HomeDoor(c));
    }

    void SettlementWorld::CancelJourney(PrototypeWorld& world, std::size_t index)
    {
        auto& c = citizens[index];
        if (c.letter >= 0 && c.letter < int(letters.size()))
        {
            auto& letter = letters[c.letter];
            if (letter.state == MailState::Carried)
            {
                letter.state = MailState::Lost;
                letter.completed = world.clock;
                Record(world, SocietyEvent::MailLost, int(index), -1, c.letter, letter.from);
            }
        }
        c.letter = -1;
        c.moveTown = -1;
        c.migrationCooldown = 90;
    }
}
