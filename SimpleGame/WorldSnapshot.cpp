#include "WorldSnapshot.h"
#include "PrototypeWorld.h"
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <deque>
#include <set>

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

    std::string BuildWorldSnapshot(const PrototypeWorld& world,
                                   std::uint64_t sequence,
                                   std::int64_t capturedAtUnixMs)
    {
        const auto& society = world.society;
        std::size_t mailWaiting = 0, mailCarried = 0, mailDelivered = 0, migrating = 0;
        for (const auto& letter : society.letters)
        {
            mailWaiting += letter.state == MailState::Waiting;
            mailCarried += letter.state == MailState::Carried;
            mailDelivered += letter.state == MailState::Delivered;
        }
        for (const auto& citizen : society.citizens)
            migrating += citizen.health > 0 && citizen.moveTown >= 0;
        std::size_t killings = 0, rumors = 0;
        std::deque<std::size_t> incidents;
        for (std::size_t i = 0; i < society.history.size(); ++i)
        {
            const auto kind = society.history[i].kind;
            killings += kind == SocietyEvent::Death || kind == SocietyEvent::MonsterDeath;
            rumors += kind == SocietyEvent::Rumor;
            if (kind == SocietyEvent::Death || kind == SocietyEvent::MonsterDeath ||
                kind == SocietyEvent::Rumor)
            {
                incidents.push_back(i);
                if (incidents.size() > 100)
                    incidents.pop_front();
            }
        }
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
            << ",\"layout\":{\"chunkSize\":" << ChunkSize << ",\"streamRadius\":" << ChunkRadius
            << ",\"regionTiles\":" << SocietyGridSize << ",\"townSizeTiles\":" << TownSize
            << ",\"homeLotSpacingTiles\":" << HomeLotSpacing
            << ",\"townGapTiles\":" << TownTravelGap << ",\"walkSpeed\":" << PlayerWalkSpeed
            << ",\"tileWidthPixels\":" << TileHalfWidth * 2
            << ",\"tileHeightPixels\":" << TileHalfHeight * 2 << '}'
            << ",\"summary\":{\"npcTotal\":" << society.citizens.size() << ",\"npcAlive\":" << alive
            << ",\"npcDead\":" << society.citizens.size() - alive
            << ",\"monstersAlive\":" << monsters << ",\"bossesAlive\":" << bosses
            << ",\"loadedChunks\":" << world.chunks.size()
            << ",\"eventTotal\":" << society.history.size() << ",\"killingsTotal\":" << killings
            << ",\"rumorReportsTotal\":" << rumors << ",\"homesTotal\":" << society.homes.size()
            << ",\"lettersTotal\":" << society.letters.size() << ",\"mailWaiting\":" << mailWaiting
            << ",\"mailCarried\":" << mailCarried << ",\"mailDelivered\":" << mailDelivered
            << ",\"migrating\":" << migrating << "},\"towns\":[";

        for (std::size_t townId = 0; townId < society.towns.size(); ++townId)
        {
            if (townId)
                out << ',';
            const auto& town = society.towns[townId];
            std::size_t residents = 0, living = 0, present = 0, fighting = 0;
            std::int64_t coins = 0, goods = 0, crime = 0;
            double health = 0, maximumHealth = 0, insight = 0;
            std::array<int, 6> professions{};
            std::array<int, 11> activities{};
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
            out << ",\"themeDescription\":";
            Text(out, GetTownTheme(int(townId)).description);
            out << ",\"position\":";
            Location(out, SettlementWorld::Center(int(townId)));
            const auto accent = GetTownTheme(int(townId)).accent;
            out << ",\"bounds\":{\"origin\":";
            Location(out, SettlementWorld::Origin(int(townId)));
            out << ",\"width\":" << TownSize << ",\"height\":" << TownSize << '}'
                << ",\"mapColor\":[" << accent.r << ',' << accent.g << ',' << accent.b << ']';
            out << ",\"treasury\":" << town.treasury << ",\"stock\":" << town.stock
                << ",\"alertEnemyId\":" << society.TownAlertEnemy(int(townId))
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
            out << "{\"id\":" << i << ",\"rosterId\":" << citizen.rosterId << ",\"name\":";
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
                << ((citizen.activity == Activity::FightMonster ||
                     citizen.activity == Activity::Flee) &&
                            citizen.monsterThreat
                        ? "monster"
                    : citizen.activity == Activity::Hunt                         ? "huntingSite"
                    : citizen.activity == Activity::Raid && citizen.target == -2 ? "player"
                    : citizen.activity == Activity::Raid && citizen.target >= 0  ? "npc"
                                                                                 : "none")
                << "\",\"targetId\":"
                << ((citizen.activity == Activity::FightMonster ||
                     citizen.activity == Activity::Flee) &&
                            citizen.monsterThreat
                        ? std::int64_t(citizen.monsterThreat)
                        : citizen.target)
                << ",\"recovering\":" << (citizen.recovering ? "true" : "false")
                << ",\"restUtility\":" << Number(citizen.restUtility)
                << ",\"fightUtility\":" << Number(citizen.fightUtility)
                << ",\"fleeUtility\":" << Number(citizen.fleeUtility)
                << ",\"heirIndex\":" << citizen.heir << ",\"clues\":" << citizen.clues
                << ",\"decisions\":" << citizen.decisions << ",\"houseId\":" << citizen.house
                << ",\"movingToTownId\":" << citizen.moveTown
                << ",\"migrationNewsId\":" << citizen.moveNews << ",\"letterId\":" << citizen.letter
                << ",\"knownNews\":[";
            for (std::size_t k = 0; k < citizen.knownNews.size(); ++k)
            {
                if (k)
                    out << ',';
                out << citizen.knownNews[k];
            }
            out << ']' << ",\"weights\":";
            Numbers(out, citizen.weights);
            out << ",\"relationship\":";
            Numbers(out, citizen.relationship);
            out << ",\"position\":";
            Location(out, citizen.position);
            out << ",\"destination\":";
            Location(out, citizen.destination);
            out << '}';
        }
        // Export actor positions even outside the player's streamed view.
        out << "],\"enemies\":[";
        bool enemyComma = false;
        for (const auto& enemy : world.combat.enemies)
        {
            if (enemy.health <= 0)
                continue;
            if (enemyComma)
                out << ',';
            enemyComma = true;
            out << "{\"id\":" << enemy.Id() << ",\"boss\":" << (enemy.boss ? "true" : "false")
                << ",\"health\":" << Number(enemy.health) << ",\"position\":";
            Location(out, enemy.WorldPosition());
            out << ",\"name\":";
            Text(out, enemy.Profile().name);
            out << ",\"rank\":" << int(enemy.rank) << ",\"rankName\":";
            Text(out, EnemyActor::RankName(enemy.rank));
            out << ",\"affix\":";
            Text(out, EnemyActor::AffixName(enemy.affix));
            out << ",\"ranged\":" << (enemy.Profile().projectileSpeed > 0 ? "true" : "false");
            out << ",\"behavior\":\"" << EnemyActor::BehaviorName(enemy.behavior)
                << "\",\"targetKind\":\""
                << (enemy.targetKind == EnemyTarget::Player    ? "player"
                    : enemy.targetKind == EnemyTarget::Citizen ? "npc"
                                                               : "none")
                << "\",\"targetNpcId\":" << enemy.targetCitizen
                << ",\"detectionRange\":" << enemy.DetectionRange()
                << ",\"recoverySeconds\":" << Number(enemy.recovery)
                << ",\"markSeconds\":" << Number(enemy.markTime)
                << ",\"markMultiplier\":" << Number(enemy.markMultiplier)
                << ",\"damageMultiplier\":" << Number(enemy.DamageMultiplier());
            out << '}';
        }
        out << "],\"player\":{\"position\":";
        Location(out, world.Player().WorldPosition());
        out << ",\"health\":" << Number(world.Player().health)
            << ",\"activeRelic\":" << world.combat.activeRelic << ",\"relics\":[";
        for (int slot = 0; slot < int(RelicKind::Count); ++slot)
        {
            if (slot)
                out << ',';
            out << "{\"name\":";
            Text(out, LevelOne::RelicName(static_cast<RelicKind>(slot)));
            out << ",\"power\":" << world.combat.relics[slot] << ",\"grade\":";
            Text(out, LevelOne::RelicGrade(world.combat.relics[slot]));
            out << '}';
        }
        out << "],\"skillPoints\":" << world.combat.skills.points << ",\"skills\":[";
        for (int i = 0; i < PlayerSkills::Count; ++i)
        {
            if (i)
                out << ',';
            const auto skill = static_cast<SkillId>(i);
            const auto& progress = world.combat.skills.learned[i];
            out << "{\"name\":";
            Text(out, PlayerSkills::Name(skill));
            out << ",\"known\":" << (world.combat.skills.Known(skill) ? "true" : "false")
                << ",\"rank\":" << progress.rank << ",\"branch\":" << progress.branch
                << ",\"cooldown\":" << Number(world.combat.skills.cooldowns[i]) << '}';
        }
        out << "]}";
        out << ",\"homes\":[";
        for (std::size_t i = 0; i < society.homes.size(); ++i)
        {
            if (i)
                out << ',';
            const auto& home = society.homes[i];
            out << "{\"id\":" << i << ",\"townId\":" << home.town << ",\"ownerId\":" << home.owner
                << ",\"position\":";
            Location(out, SettlementWorld::LotPosition(home.town, home.lot));
            out << '}';
        }
        // Current local knowledge is small; lifetime news/mail history stays in the save.
        std::set<int> visibleNews;
        for (const auto& citizen : society.citizens)
            for (int report : citizen.knownNews)
                if (report >= 0)
                    visibleNews.insert(report);
        for (const auto& town : society.towns)
            for (int report : town.knownNews)
                if (report >= 0)
                    visibleNews.insert(report);
        out << "],\"townNews\":[";
        bool reportComma = false;
        for (int id : visibleNews)
        {
            if (reportComma)
                out << ',';
            reportComma = true;
            const auto& report = society.news[id];
            out << "{\"id\":" << id << ",\"townId\":" << report.town
                << ",\"sourceNpcId\":" << report.source << ",\"time\":" << Number(report.time)
                << ",\"wealth\":" << Number(report.wealth)
                << ",\"safety\":" << Number(report.safety)
                << ",\"insight\":" << Number(report.insight) << '}';
        }
        out << "],\"letters\":[";
        bool letterComma = false;
        const std::size_t recentMail =
            society.letters.size() > 100 ? society.letters.size() - 100 : 0;
        for (std::size_t i = 0; i < society.letters.size(); ++i)
        {
            const auto& letter = society.letters[i];
            if (i < recentMail && letter.state != MailState::Waiting &&
                letter.state != MailState::Carried)
                continue;
            if (letterComma)
                out << ',';
            letterComma = true;
            out << "{\"id\":" << i << ",\"newsId\":" << letter.news
                << ",\"fromTownId\":" << letter.from << ",\"toTownId\":" << letter.to
                << ",\"carrierNpcId\":" << letter.carrier << ",\"state\":" << int(letter.state)
                << ",\"created\":" << Number(letter.created)
                << ",\"completed\":" << Number(letter.completed) << '}';
        }
        out << ']';

        // A finite overview of the full simulation region plus active streaming.
        // Do not generate unseen terrain or expand the game world for monitoring.
        std::set<PrototypeWorld::ChunkKey> overview;
        for (int cy = SocietyGridOrigin / ChunkSize;
             cy < (SocietyGridOrigin + SocietyGridSize) / ChunkSize;
             ++cy)
            for (int cx = SocietyGridOrigin / ChunkSize;
                 cx < (SocietyGridOrigin + SocietyGridSize) / ChunkSize;
                 ++cx)
                overview.emplace(cx, cy);
        for (const auto& chunk : world.chunks)
            overview.insert(chunk.first);
        for (std::size_t i = 0; i < society.towns.size(); ++i)
        {
            const auto center = SettlementWorld::Center(int(i));
            overview.emplace(center.cx, center.cy);
        }
        out << ",\"worldMap\":{\"coverage\":\"simulation-and-loaded\",\"unbounded\":true,\"chunks\":[";
        bool chunkComma = false;
        for (const auto& key : overview)
        {
            if (chunkComma)
                out << ',';
            chunkComma = true;
            out << "{\"chunkX\":" << key.first << ",\"chunkY\":" << key.second
                << ",\"loaded\":" << (world.chunks.count(key) ? "true" : "false") << '}';
        }
        out << "]},\"wildlifeResources\":";
        Numbers(out, society.wildlife);
        auto writeEvent = [&](std::size_t i)
        {
            const auto& event = society.history[i];
            out << "{\"id\":" << i + 1 << ",\"time\":" << Number(event.time)
                << ",\"kind\":" << int(event.kind) << ",\"category\":\""
                << (event.kind == SocietyEvent::Death || event.kind == SocietyEvent::MonsterDeath
                        ? "killing"
                    : event.kind == SocietyEvent::Rumor ? "rumor"
                    : (event.kind == SocietyEvent::Migration ||
                       event.kind == SocietyEvent::MigrationPlanned)
                        ? "migration"
                    : (event.kind == SocietyEvent::MailSent ||
                       event.kind == SocietyEvent::MailDelivered ||
                       event.kind == SocietyEvent::MailLost)
                        ? "mail"
                        : "other")
                << "\",\"verification\":\""
                << (event.kind == SocietyEvent::Rumor ? "unverified" : "confirmed") << '"'
                << ",\"actor\":" << event.actor << ",\"subject\":" << event.subject
                << ",\"townId\":" << event.town << ",\"amount\":" << event.amount
                << ",\"actorName\":";
            Text(out,
                 event.actor < 0
                     ? (event.kind == SocietyEvent::MonsterAttack ||
                                event.kind == SocietyEvent::MonsterDeath
                            ? L"몬스터"
                        : event.kind == SocietyEvent::Rumor && event.amount >= 1000 ? L"마을 게시판"
                                                                                    : L"플레이어")
                     : society.Name(std::size_t(event.actor)));
            out << ",\"subjectName\":";
            Text(out,
                 event.subject < 0
                     ? (event.kind == SocietyEvent::MonsterSlain ? L"몬스터" : L"플레이어")
                     : society.Name(std::size_t(event.subject)));
            out << ",\"text\":";
            Text(out, society.EventText(event));
            out << '}';
        };
        out << ",\"recentEvents\":[";
        const auto first = society.history.size() > 100 ? society.history.size() - 100 : 0;
        for (std::size_t i = first; i < society.history.size(); ++i)
        {
            if (i != first)
                out << ',';
            writeEvent(i);
        }
        out << "],\"incidentEvents\":[";
        bool comma = false;
        for (auto i : incidents)
        {
            if (comma)
                out << ',';
            comma = true;
            writeEvent(i);
        }
        out << "]}";
        return out.str();
    }
} // namespace prototype
