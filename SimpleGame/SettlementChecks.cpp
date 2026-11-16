#include "Prototype.h"
#include "PrototypeWorld.h"
#include "CitizenActor.h"
#include "WorldSnapshot.h"
#include <algorithm>
#include <iostream>
#include <sstream>
#include <set>
#include <cmath>

int RunSettlementChecks()
{
    using namespace prototype;
    int failures = 0;
    auto check = [&](bool condition, const char* label)
    {
        std::cout << (condition ? "PASS: " : "FAIL: ") << label << '\n';
        if (!condition)
            ++failures;
    };
    PrototypeWorld world;
    world.combat.seed = 2026;
    world.Stream();
    auto& sim = world.society;
    check(world.chunks.size() == (ChunkRadius * 2 + 1) * (ChunkRadius * 2 + 1) &&
              sim.citizens.size() == 210 && sim.Living() == 210 && sim.towns.size() == 7,
          "seven large villages start with two hundred and ten villagers");
    check(world.Scene().OfType(std::type_index(typeid(CitizenActor))).size() == 210,
          "citizens participate through polymorphic scene actors");
    check(world.CanOccupy(SettlementWorld::Market(0)) &&
              world.CanOccupy(SettlementWorld::StudySite()),
          "markets and study destination are reachable floor tiles");
    std::set<std::wstring> names;
    std::array<int, SettlementWorld::TownCount> population{};
    for (std::size_t i = 0; i < sim.citizens.size(); ++i)
    {
        names.insert(sim.Name(i));
        ++population[sim.citizens[i].home];
    }
    check(names.size() == 210 && sim.Name(0) == L"라우" && sim.Name(12) == L"엘다",
          "all authored citizens have distinct stable names");
    check(sim.Describe(1).substr(0, sim.Describe(1).find(L'\n')) !=
              sim.Describe(2).substr(0, sim.Describe(2).find(L'\n')),
          "two named hunters have different opening lines before their names appear");
    std::set<std::wstring> personalOpenings;
    for (std::size_t i = 0; i < sim.citizens.size(); ++i)
    {
        const auto speech = sim.Describe(i);
        personalOpenings.insert(speech.substr(0, speech.find(L'\n')));
    }
    check(personalOpenings.size() == sim.citizens.size(),
          "all starting residents have distinct spoken openings without relying on their names");
    {
        PrototypeWorld dialogue;
        dialogue.Stream();
        auto& residents = dialogue.society;
        std::set<std::wstring> openings;
        std::set<std::wstring> goals;
        for (int role = 0; role < 6; ++role)
        {
            auto& witness = residents.citizens[0];
            witness.position = dialogue.Player().WorldPosition();
            witness.profession = Profession(role);
            witness.rosterId = 42;
            residents.speaker = 0;
            dialogue.OpenEmberDialogue(0);
            openings.insert(dialogue.dialogueText);
            goals.insert(residents.GoalDialogue(0));
            check(dialogue.dialogueText.find(L"폐탑") != std::wstring::npos,
                  "each profession still provides the first quest destination");
            dialogue.Choose(2);
            check(dialogue.EmberDialogueChoices() == nullptr &&
                      dialogue.dialogueText == residents.Describe(0),
                  "ordinary talk leaves quest dialogue and restores this resident's voice");
            dialogue.CloseDialogue();
        }
        check(openings.size() == 6 && goals.size() == 6,
              "quest openings and personal goals differ across all six professions");
        auto& witness = residents.citizens[0];
        const auto healthy = residents.Describe(0);
        witness.health = 10;
        check(residents.Describe(0) != healthy &&
                  residents.Describe(0).find(L"상처") != std::wstring::npos,
              "injuries change spoken dialogue without dumping numerical stats");
        const auto distant = residents.GoalDialogue(0);
        witness.relationship[0] = 8;
        check(residents.GoalDialogue(0) != distant,
              "helping a resident changes their personal response");
        witness.clues = 0;
        for (std::size_t i = 1; i < residents.citizens.size(); ++i)
            residents.citizens[i].position = SettlementWorld::Center(1);
        witness.position = dialogue.Player().WorldPosition();
        check(residents.Interact(dialogue) && dialogue.EmberDialogueChoices() == nullptr,
              "greeting a resident does not replace their voice with the shared quest");
        dialogue.Choose(1);
        check(dialogue.EmberDialogueChoices() != nullptr,
              "asking about village clues still provides access to the shared quest");
        dialogue.CloseDialogue();
        const auto rumor = residents.ClueDialogue(0);
        witness.clues = 3;
        const auto verified = residents.ClueDialogue(0);
        check(rumor != verified && verified.find(L"직접 본 사실") != std::wstring::npos &&
                  verified.find(L"확인한 장부") != std::wstring::npos,
              "rumors and verified evidence remain distinct dialogue topics");
        const auto stableVoice = residents.Describe(0);
        std::swap(residents.citizens[0], residents.citizens[1]);
        check(residents.Describe(1) == stableVoice,
              "authored voice follows stable identity when actor indices change");
    }
    for (int town = 0; town < SettlementWorld::TownCount; ++town)
    {
        world.Player().SetWorldPosition(SettlementWorld::Center(town));
        world.Stream();
        check(SettlementWorld::TownAt(SettlementWorld::Center(town)) == town &&
                  world.CanOccupy(SettlementWorld::Market(town)) &&
                  world.CanOccupy(SettlementWorld::Center(town)),
              "each town has accessible market and central refuge");
        check(population[town] == 30, "each district starts with thirty named residents");
        std::vector<Position> compactHouses;
        bool compactDistrict = true;
        for (const auto& home : sim.homes)
            if (home.town == town)
            {
                const auto position = SettlementWorld::LotPosition(town, home.lot);
                compactDistrict = compactDistrict && SettlementWorld::TownAt(position) == town &&
                                  !SettlementWorld::IsRoad(position) &&
                                  Distance(position, SettlementWorld::Center(town)) >= 8 &&
                                  Distance(position, SettlementWorld::Center(town)) <= 15;
                for (const auto& other : compactHouses)
                    compactDistrict =
                        compactDistrict && Distance(position, other) >= HomeLotSpacing;
                compactHouses.push_back(position);
            }
        check(compactDistrict && compactHouses.size() == 30,
              "initial homes form a dense ring around a clear square with three-tile spacing");
        int townCoins = 20, townGoods = 0;
        const int originalMoney = sim.towns[town].treasury;
        const int originalStock = sim.towns[town].stock;
        const int price = sim.Price(town);
        check(sim.Exchange(town, townCoins, townGoods, true, price) &&
                  sim.Exchange(town, townCoins, townGoods, false, price) &&
                  sim.towns[town].treasury == originalMoney &&
                  sim.towns[town].stock == originalStock,
              "all seven town markets support conserved resource exchanges");
    }
    check(SettlementWorld::TownAt(LevelOne::Altar()) == -1,
          "expanded towns do not cover the boss altar");
    check(std::abs((Distance(SettlementWorld::Center(0), SettlementWorld::Center(1)) - TownSize) /
                       PlayerWalkSpeed -
                   20.f) < .01f,
          "neighboring village edges are twenty walking seconds apart");
    std::set<int> houses;
    for (std::size_t i = 0; i < sim.citizens.size(); ++i)
    {
        const auto& c = sim.citizens[i];
        houses.insert(c.house);
        check(c.house >= 0 && sim.homes[c.house].owner == int(i) &&
                  sim.homes[c.house].town == c.home &&
                  SettlementWorld::TownAt(sim.HomeDoor(c)) == c.home,
              "each NPC has a separately owned home and reachable door in its own village");
    }
    check(houses.size() == 210 && sim.homes.size() == 210,
          "initial homes are one to one with NPCs");
    for (int town = 0; town < SettlementWorld::TownCount; ++town)
    {
        const auto center = SettlementWorld::Center(town);
        bool noFences = true;
        const auto origin = SettlementWorld::Origin(town);
        for (int y = 0; y < TownSize; y += ChunkSize)
            for (int x = 0; x < TownSize; x += ChunkSize)
            {
                auto p = origin;
                p.x += x;
                p.y += y;
                p.Normalize();
                for (const auto& tile : world.GenerateChunk(p.cx, p.cy).tiles)
                    noFences &= tile.prop != Prop::Fence;
            }
        check(noFences, "large villages have no old chunk fences");
        const auto sample = [&](float x, float y)
        {
            auto p = center;
            p.x += x;
            p.y += y;
            p.Normalize();
            return p;
        };
        const auto chunk = world.GenerateChunk(center.cx, center.cy);
        check(chunk.tiles[int(center.y) * ChunkSize + int(center.x)].surface ==
                  GetTownTheme(town).surface,
              "authored town surface is retained in generated terrain");
        if (town == 6)
        {
            const auto water = sample(-5, -3), jetty = sample(-4, 1);
            const auto waterChunk = world.GenerateChunk(water.cx, water.cy);
            const auto jettyChunk = world.GenerateChunk(jetty.cx, jetty.cy);
            check(waterChunk.tiles[int(water.y) * ChunkSize + int(water.x)].prop == Prop::Water &&
                      jettyChunk.tiles[int(jetty.y) * ChunkSize + int(jetty.x)].prop == Prop::None,
                  "harbor water and jetty move with the expanded village square");
        }
    }
    world.Player().SetWorldPosition(Position{});
    world.Stream();
    const int treasury = sim.towns[0].treasury;
    const int stock = sim.towns[0].stock;
    int coins = 20, goods = 0;
    check(sim.Exchange(0, coins, goods, true, 4) && coins == 16 && goods == 1 &&
              sim.towns[0].treasury == treasury + 4 && sim.towns[0].stock == stock - 1,
          "purchase conserves market and actor money and inventory");
    check(sim.Exchange(0, coins, goods, false, 4) && coins == 20 && goods == 0 &&
              sim.towns[0].treasury == treasury && sim.towns[0].stock == stock,
          "sale conserves both sides of a transaction");
    check(!sim.Exchange(0, coins, goods, false, 4) && coins == 20 && sim.towns[0].stock == stock,
          "invalid sale has no partial effects");
    auto& raider = sim.citizens[4];
    raider.activity = Activity::Raid;
    raider.target = 2;
    raider.decision = 3;
    raider.position = raider.destination = SettlementWorld::HuntingSite(0);
    sim.citizens[2].position = raider.position;
    const int raiderCoins = raider.coins, victimCoins = sim.citizens[2].coins;
    sim.UpdateCitizen(world, 4, .01f);
    check(raider.coins == raiderCoins + 6 && sim.citizens[2].coins == victimCoins - 6 &&
              sim.citizens[2].health == 92 && raider.crime > 0,
          "NPC raid transfers existing wealth and causes damage and crime");
    check(raider.attackMotion.Active(world.clock) && raider.attackMotion.kind == AttackKind::Melee,
          "NPC raid starts a melee motion on attack");
    auto& hunter = sim.citizens[1];
    hunter.position = hunter.destination = SettlementWorld::HuntingSite(0);
    hunter.activity = Activity::Hunt;
    hunter.target = 0;
    hunter.work = 3.99f;
    world.dialogueOpen = true;
    world.Update(.05f, 0, 0, false, false);
    check(hunter.goods == 2 && hunter.health < 100 && sim.wildlife[0] < 12,
          "hunting updates resources and health even during player dialogue");
    world.CloseDialogue();
    // Move only the render camera/player away; persistent citizens keep simulating.
    world.Player().SetWorldPosition(Place(100, 100, 3.5f, 4.5f));
    world.Stream();
    hunter.position = hunter.destination = SettlementWorld::StudySite();
    hunter.activity = Activity::Study;
    hunter.work = 5.99f;
    hunter.decision = 3;
    world.Update(.05f, 0, 0, false, false);
    check(hunter.insight >= 3 && (hunter.clues & 1u),
          "offscreen citizen studies without loaded village chunks");

    world.Player().SetWorldPosition(Position{});
    world.Stream();
    for (auto& c : sim.citizens)
        c.position = Place(2, 2, 3.5f, 3.5f);
    auto& victim = sim.citizens[3];
    victim.position = world.Player().WorldPosition();
    victim.health = 1;
    sim.PlayerAttack(world);
    check(victim.health == 1, "PK is off by default");
    sim.pk = true;
    sim.PlayerAttack(world);
    check(victim.health == 0 && victim.activity == Activity::Dead && sim.playerCrime > 0,
          "explicit PK records permanent NPC death and player crime");
    check(world.Player().attackMotion.Active(world.clock) &&
              world.Player().attackMotion.kind == AttackKind::Melee,
          "successful PK starts the player's melee motion");
    auto& pursuingGuard = sim.citizens[6];
    pursuingGuard.activity = Activity::Raid;
    pursuingGuard.target = -2;
    pursuingGuard.aggressor = -2;
    const int coinsBeforeRebirth = sim.playerCoins;
    world.Die();
    world.Die();
    check(world.echoes.size() == 1 && sim.citizens.size() == 211 && sim.citizens[210].heir == 0,
          "one player death adds exactly one independent heir");
    check(sim.playerCrime == 0 && sim.playerCoins == coinsBeforeRebirth &&
              sim.citizens[6].target != -2 && sim.citizens[6].aggressor != -2 &&
              sim.citizens[3].activity == Activity::Dead,
          "rebirth clears wanted pursuit while preserving coins and the PK victim's death");
    check(!world.Player().attackMotion.Active(world.clock),
          "rebirth clears the previous life attack motion");
    std::stringstream saved;
    sim.Write(saved);
    SettlementWorld loaded;
    check(loaded.Read(saved, world.echoes.size()) && loaded.citizens.size() == 211 &&
              loaded.citizens[3].health == 0 && loaded.history.size() == sim.history.size() &&
              loaded.playerCoins == sim.playerCoins && loaded.playerCrime == 0 && !loaded.pk,
          "save round trip preserves death, resources, heirs and history; PK resets safely");
    const auto before = loaded.citizens.size();
    std::istringstream truncated(saved.str().substr(0, 100));
    check(!loaded.Read(truncated, 1) && loaded.citizens.size() == before,
          "corrupt save fails without replacing live state");

    world.deathEffect = 0;
    sim.playerCrime = 1;
    const auto square = SettlementWorld::Center(0);
    world.Player().SetWorldPosition(square);
    constexpr std::array<int, 4> guardIds{{0, 1, 2, 5}};
    for (std::size_t i = 0; i < guardIds.size(); ++i)
    {
        auto& guard = sim.citizens[guardIds[i]];
        guard.home = 0;
        guard.profession = Profession::Guard;
        guard.activity = Activity::Patrol;
        guard.health = guard.maximumHealth;
        guard.hunger = 0;
        guard.recovering = false;
        guard.aggressor = -1;
        guard.position = guard.destination =
            Place(square.cx, square.cy, square.x - 4 - float(i), square.y);
    }
    sim.BeginTick(world, .05f);
    std::set<int> pursuitGoals;
    int pursuers = 0;
    for (int id : guardIds)
    {
        auto& guard = sim.citizens[id];
        if (guard.activity == Activity::Raid && guard.target == -2)
        {
            ++pursuers;
            sim.UpdateCitizen(world, std::size_t(id), .05f);
            pursuitGoals.insert(SettlementWorld::NavigationCell(guard.destination));
        }
    }
    check(pursuers == 3 && pursuitGoals.size() == 3 && sim.WantedPursued(),
          "nearby guards take at most three distinct pursuit lanes");

    const auto wilderness = Place(100, 100, 3.5f, 4.5f);
    world.Player().SetWorldPosition(wilderness);
    sim.BeginTick(world, 15.f);
    check(sim.playerCrime > 0 && !sim.WantedPursued() && sim.WantedSecondsRemaining() == 15,
          "escaping pursuit starts the wanted countdown");
    world.Player().SetWorldPosition(square);
    sim.BeginTick(world, 1.f);
    check(sim.WantedSecondsRemaining() == 30 && sim.playerCrime > 0,
          "entering a village resets the escape countdown");
    const int beforeEscape = sim.playerCoins;
    world.Player().SetWorldPosition(wilderness);
    sim.BeginTick(world, 30.f);
    const bool escapeRecorded =
        std::any_of(sim.history.begin(),
                    sim.history.end(),
                    [](const SocietyRecord& event)
                    {
                        return event.kind == SocietyEvent::WantedCleared && event.amount == 0;
                    });
    check(sim.playerCrime == 0 && sim.playerCoins == beforeEscape && escapeRecorded,
          "thirty seconds out of pursuit clears wanted status without a fine");

    sim.playerCrime = 2;
    sim.playerCoins = 9;
    const auto paymentTown = SettlementWorld::Center(1);
    const int treasuryBeforeFine = sim.towns[1].treasury;
    world.Player().SetWorldPosition(paymentTown);
    sim.PlayerRest(world);
    check(sim.playerCrime == 2 && sim.playerCoins == 9, "an unaffordable fine is refused");
    sim.playerCoins = 10;
    world.Player().SetWorldPosition(wilderness);
    sim.PlayerRest(world);
    check(sim.playerCrime == 2 && sim.playerCoins == 10, "fine payment requires entering a town");
    world.Player().SetWorldPosition(paymentTown);
    sim.PlayerRest(world);
    check(sim.playerCrime == 0 && sim.playerCoins == 0 &&
              sim.history.back().kind == SocietyEvent::WantedCleared &&
              sim.history.back().amount == 10 && sim.history.back().town == 1 &&
              sim.towns[1].treasury == treasuryBeforeFine + 10,
          "paying inside town clears wanted status and credits that town's treasury");
    std::stringstream resolvedSave;
    sim.Write(resolvedSave);
    check(loaded.Read(resolvedSave, world.echoes.size()) && loaded.playerCrime == 0 &&
              loaded.history.back().kind == SocietyEvent::WantedCleared &&
              loaded.history.back().amount == 10,
          "escape and payment records round trip with cleared wanted state");

    PrototypeWorld wounded;
    wounded.Stream();
    auto& boss = wounded.Scene().Create<EnemyActor>(0);
    boss.boss = true;
    boss.health = 321;
    boss.maximumHealth = 620;
    boss.position = boss.strike = LevelOne::Altar();
    wounded.combat.bossActive = true;
    wounded.combat.kills = 12;
    wounded.Die();
    check(boss.health == 321 && wounded.echoes.size() == 1,
          "boss wounds persist across a player death");
    PrototypeWorld incidents;
    incidents.combat.emberStage = EmberStage::Lair;
    incidents.Stream();
    auto& records = incidents.society;
    for (auto& citizen : records.citizens)
        citizen.position = Place(2, 2, 3.5f, 3.5f);
    auto& reporter = records.citizens[0];
    reporter.position = incidents.Player().WorldPosition();
    reporter.clues = 0;
    const auto initialEvents = records.history.size();
    check(records.Interact(incidents) && records.history.size() == initialEvents,
          "a personal greeting does not log a rumor that was never spoken");
    incidents.Choose(1);
    check(records.history.size() == initialEvents + 1 &&
              records.history.back().kind == SocietyEvent::Rumor &&
              records.history.back().actor == 0 && records.history.back().subject == -1,
          "actual unverified dialogue logs its speaker and player recipient");
    reporter.clues = 1;
    incidents.Choose(1);
    check(records.history.size() == initialEvents + 1,
          "verified clue dialogue does not fabricate a rumor report");
    incidents.CloseDialogue();
    reporter.activity = Activity::Raid;
    reporter.target = -2;
    reporter.decision = 3;
    reporter.attack = 0;
    incidents.Player().health = 1;
    incidents.combat.invulnerable = 0;
    records.UpdateCitizen(incidents, 0, .01f);
    check(incidents.Player().health == 0 && records.history.back().kind == SocietyEvent::Death &&
              records.history.back().actor == 0 && records.history.back().subject == -1,
          "NPC killing a player logs the known killer exactly at lethal damage");
    const auto afterDeath = records.history.size();
    records.UpdateCitizen(incidents, 0, .01f);
    check(records.history.size() == afterDeath, "dead player does not produce repeated killings");
    std::stringstream incidentSave;
    records.Write(incidentSave);
    SettlementWorld restoredIncidents;
    check(restoredIncidents.Read(incidentSave, 0) &&
              restoredIncidents.history.size() == records.history.size() &&
              restoredIncidents.history[initialEvents].kind == SocietyEvent::Rumor,
          "expanded saves preserve rumor deliveries and killings");
    const auto json = BuildWorldSnapshot(incidents, 1, 1000);
    check(json.find("\"killingsTotal\":1") != std::string::npos &&
              json.find("\"rumorReportsTotal\":1") != std::string::npos &&
              json.find("\"verification\":\"unverified\"") != std::string::npos &&
              json.find("\"incidentEvents\":[") != std::string::npos,
          "monitor exports separate killing and unverified rumor data");
    PrototypeWorld mapWorld;
    mapWorld.Stream();
    mapWorld.Player().SetWorldPosition(Place(100, -100, 3.5f, 4.5f));
    mapWorld.Stream();
    mapWorld.combat.enemies.clear();
    auto& mapEnemy = mapWorld.Scene().Create<EnemyActor>(0);
    mapEnemy.SetWorldPosition(Place(-2, -1, 4, 5));
    mapEnemy.boss = true;
    auto& deadEnemy = mapWorld.Scene().Create<EnemyActor>(0);
    deadEnemy.health = 0;
    const auto mapJson = BuildWorldSnapshot(mapWorld, 2, 2000);
    const auto enemyRecord = "\"enemies\":[{\"id\":" + std::to_string(mapEnemy.Id()) +
                             ",\"boss\":true,\"health\":32,\"position\":";
    check(mapJson.find(enemyRecord) != std::string::npos &&
              mapJson.find("\"monstersAlive\":1,\"bossesAlive\":1") != std::string::npos,
          "map exports offscreen living enemies with stable actor IDs, excluding dead ones");
    check(mapJson.find("\"width\":" + std::to_string(TownSize) +
                       ",\"height\":" + std::to_string(TownSize)) != std::string::npos &&
              mapJson.find("\"mapColor\":[") != std::string::npos &&
              mapJson.find("\"chunkX\":-2,\"chunkY\":-2,\"loaded\":false") != std::string::npos &&
              mapJson.find("\"chunkX\":100,\"chunkY\":-100,\"loaded\":true") != std::string::npos,
          "map retains complete home region and town bounds while streaming far away");
    check(mapJson.find("\"player\":{\"position\":{\"chunkX\":100,\"chunkY\":-100") !=
                  std::string::npos &&
              mapWorld.chunks.size() == (ChunkRadius * 2 + 1) * (ChunkRadius * 2 + 1),
          "monitor exports player location without generating extra terrain");
    for (int version : {1, 2})
    {
        std::ostringstream legacy;
        legacy << "SETTLEMENT_WORLD_" << version << "\n35 0 0 0\n"
               << "500 60 0 0\n500 60 0 0\n12 12 12\n13\n";
        for (int i = 0; i < 13; ++i)
        {
            // Old layout: two positions, identity/stats, four weights, six relationships.
            legacy << "0 0 3.5 4.5 0 0 3.5 4.5 "
                   << "1 "
                   << (i == 0   ? 3
                       : i == 1 ? 6
                                : 0)
                   << " 1 " << (i < 7 ? 0 : 1) << ' ' << (i == 0 ? 12 : -1) << ' '
                   << (i == 12 ? 0 : -1) << " 30 0 0 " << (i == 1 ? 0 : 100)
                   << " 100 0 0 0 0 0 0 0 "
                   << ".6 .05 .5 .2 0 0 0 0 0 0\n";
        }
        legacy << "2\n0 0 12 -1 0 1\n0 " << (version == 1 ? 4 : 10) << " 0 1 1 0\n";
        std::istringstream legacyInput(legacy.str());
        SettlementWorld oldSave;
        const bool migrated = oldSave.Read(legacyInput, 1);
        check(migrated && oldSave.citizens.size() == 211 && oldSave.citizens[12].heir == 0 &&
                  oldSave.citizens[1].health == 0 && oldSave.citizens[13].rosterId == 12 &&
                  oldSave.Name(13) == L"엘다" && oldSave.history[0].actor == 12 &&
                  oldSave.citizens[0].house >= 0,
              "legacy migration appends residents without shifting heirs, targets or event IDs");
        if (migrated)
        {
            std::stringstream expandedSave;
            oldSave.Write(expandedSave);
            SettlementWorld reloaded;
            check(reloaded.Read(expandedSave, 1) && reloaded.citizens.size() == 211 &&
                      reloaded.Name(13) == L"엘다" && reloaded.citizens[12].heir == 0,
                  "reloading migrated saves preserves names without duplicating residents");
            oldSave.citizens[13].rosterId = 0;
            std::stringstream duplicate;
            oldSave.Write(duplicate);
            check(!reloaded.Read(duplicate, 1), "duplicate authored identities are rejected");
        }
    }
    for (int version : {3, 4})
    {
        std::ostringstream old;
        old << "SETTLEMENT_WORLD_" << version << "\n35 0 0 0\n";
        for (int town = 0; town < 7; ++town)
            old << "500 60 0 0\n";
        old << "12 12 12\n42\n";
        for (int i = 0; i < 42; ++i)
        {
            const int town = i < 12 ? (i < 7 ? 0 : 1) : 2 + (i - 12) / 6;
            const float x = version == 3 ? 3.5f : 7.5f;
            const float y = version == 3 ? 4.5f : 9.5f;
            old << "0 0 " << x << ' ' << y << " 0 0 " << x << ' ' << y << " 1 0 1 " << town
                << " -1 -1 30 0 0 100 100 0 0 0 0 0 0 0 " << i << " .6 .05 .5 .2 0 0 0 0 0 0\n";
        }
        old << "0\n";
        std::istringstream oldInput(old.str());
        SettlementWorld upgraded;
        check(upgraded.Read(oldInput, 0) && upgraded.citizens.size() == 210 &&
                  upgraded.homes.size() == 210 && upgraded.Name(12) == L"엘다",
              "version three/four migration adds housing and residents without changing names");
    }

    PrototypeWorld communications;
    communications.Stream();
    auto& post = communications.society;
    post.TickCommunication(communications, 1);
    check(post.news.size() == 7 && post.letters.size() == 7 && post.towns[1].knownNews[0] == -1,
          "publishing local news queues physical letters without informing distant villages");
    auto& courier = post.citizens[1];
    courier.position = SettlementWorld::Market(0);
    check(post.TakeLetter(communications, 1) && courier.activity == Activity::DeliverMail &&
              post.letters[courier.letter].state == MailState::Carried &&
              post.towns[1].knownNews[0] == -1,
          "mail pickup requires a carrier at the source market, not an elapsed delivery timer");
    const int mail = courier.letter;
    {
        auto oldLayout = post;
        std::array<int, SettlementWorld::TownCount> oldLots{};
        for (auto& home : oldLayout.homes)
            home.lot = oldLots[home.town]++; // Unique legacy IDs, not compact-road validated.
        std::stringstream encoded;
        oldLayout.Write(encoded);
        auto legacyText = encoded.str();
        // Version seven appends the recovery latch to each citizen; old fixtures must omit it.
        std::vector<std::string> legacyLines;
        std::istringstream currentRows(legacyText);
        std::string legacyRow;
        while (std::getline(currentRows, legacyRow))
            legacyLines.push_back(legacyRow);
        legacyLines[0] = "SETTLEMENT_WORLD_5";
        const int firstCitizen = 2 + SettlementWorld::TownCount * 2 + 2;
        for (std::size_t i = 0; i < oldLayout.citizens.size(); ++i)
        {
            auto& line = legacyLines[firstCitizen + i];
            line.erase(line.find_last_of(' '));
        }
        legacyText.clear();
        for (const auto& line : legacyLines)
            legacyText += line + '\n';
        std::istringstream oldInput(legacyText);
        SettlementWorld compacted;
        const bool converted = compacted.Read(oldInput, 0);
        bool preserved = converted && compacted.homes.size() == oldLayout.homes.size() &&
                         compacted.citizens.size() == oldLayout.citizens.size() &&
                         compacted.history.size() == oldLayout.history.size() &&
                         compacted.letters[mail].state == MailState::Carried;
        if (converted)
        {
            for (std::size_t i = 0; i < compacted.homes.size(); ++i)
            {
                const auto& home = compacted.homes[i];
                const auto position = SettlementWorld::LotPosition(home.town, home.lot);
                preserved = preserved && home.owner == oldLayout.homes[i].owner &&
                            home.town == oldLayout.homes[i].town &&
                            !SettlementWorld::IsRoad(position);
            }
            for (std::size_t i = 0; i < compacted.citizens.size(); ++i)
                preserved = preserved &&
                            compacted.citizens[i].house == oldLayout.citizens[i].house &&
                            compacted.citizens[i].coins == oldLayout.citizens[i].coins &&
                            compacted.citizens[i].health == oldLayout.citizens[i].health;
            preserved =
                preserved && Distance(compacted.citizens[1].destination,
                                      SettlementWorld::Market(compacted.letters[mail].to)) < .001f;
            std::stringstream nextSave;
            compacted.Write(nextSave);
            SettlementWorld nextLoad;
            bool stable =
                nextLoad.Read(nextSave, 0) && nextLoad.homes.size() == compacted.homes.size();
            if (stable)
                for (std::size_t i = 0; i < nextLoad.homes.size(); ++i)
                    stable = stable && nextLoad.homes[i].lot == compacted.homes[i].lot;
            check(stable, "version-six saves do not repeatedly repack existing houses");
        }
        check(preserved,
              "version-five compaction preserves home IDs, ownership, state and physical mail");
    }
    courier.position = courier.destination;
    post.UpdateCitizen(communications, 1, 2.1f);
    check(post.letters[mail].state == MailState::Delivered && post.towns[1].knownNews[0] >= 0,
          "only physical arrival publishes the letter at the destination board");
    auto& migrant = post.citizens[5];
    migrant.ambition = Ambition::Insight;
    migrant.weights[1] = 0;
    migrant.knownNews[0] = post.towns[0].knownNews[0];
    migrant.migrationCooldown = 0;
    check(!post.PlanMigration(communications, 5),
          "NPC cannot migrate using unknown foreign conditions");
    migrant.migrationCooldown = 0;
    migrant.knownNews[3] = post.towns[3].knownNews[3];
    const int oldHouse = migrant.house;
    check(post.PlanMigration(communications, 5) && migrant.moveTown == 3 && migrant.home == 0,
          "insight preference plus received news plans a real journey, without teleporting home");
    post.FinishMigration(communications, 5);
    check(migrant.home == 0,
          "migration cannot complete before arriving in the destination village");
    migrant.position = migrant.destination;
    post.FinishMigration(communications, 5);
    check(migrant.home == 3 && migrant.house != oldHouse && post.homes[oldHouse].owner == -1 &&
              post.homes[migrant.house].owner == 5,
          "arrival transfers residence to a private new home and releases the old house");
    std::stringstream communicationSave;
    post.Write(communicationSave);
    SettlementWorld loadedPost;
    check(
        loadedPost.Read(communicationSave, 0) && loadedPost.citizens[5].home == 3 &&
            loadedPost.letters[mail].state == MailState::Delivered &&
            loadedPost.citizens[5].knownNews[3] == migrant.knownNews[3],
        "save reload preserves homes, local knowledge, delivered letters, and completed migration");
    auto& interrupted = post.citizens[8];
    interrupted.position = SettlementWorld::Market(1);
    const bool pickedUp = post.TakeLetter(communications, 8);
    check(pickedUp, "a second village can start a real outgoing letter");
    if (pickedUp)
    {
        const int inTransit = interrupted.letter;
        std::stringstream transitSave;
        post.Write(transitSave);
        SettlementWorld transitReload;
        check(transitReload.Read(transitSave, 0) &&
                  transitReload.citizens[8].activity == Activity::DeliverMail &&
                  transitReload.letters[inTransit].state == MailState::Carried,
              "in-flight mail survives save reload without being marked delivered");
        interrupted.health = 0;
        interrupted.activity = Activity::Dead;
        post.CancelJourney(communications, 8);
        check(post.letters[inTransit].state == MailState::Lost && interrupted.letter == -1,
              "carrier death interrupts mail instead of remotely delivering it");
    }
    std::cout << "Failures: " << failures << '\n';
    return failures ? 1 : 0;
}
