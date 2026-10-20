#include "Prototype.h"
#include "PrototypeWorld.h"
#include "CitizenActor.h"
#include "WorldSnapshot.h"
#include <iostream>
#include <sstream>
#include <set>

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
              sim.citizens.size() == 42 && sim.Living() == 42 && sim.towns.size() == 7,
          "expanded chunks stream with seven towns and forty-two villagers");
    check(world.Scene().OfType(std::type_index(typeid(CitizenActor))).size() == 42,
          "citizens participate through polymorphic scene actors");
    check(world.CanOccupy(SettlementWorld::Market(0)) &&
              world.CanOccupy(SettlementWorld::Market(1)) &&
              world.CanOccupy(SettlementWorld::StudySite()),
          "markets and study destination are reachable floor tiles");
    std::set<std::wstring> names;
    std::array<int, SettlementWorld::TownCount> population{};
    for (std::size_t i = 0; i < sim.citizens.size(); ++i)
    {
        names.insert(sim.Name(i));
        ++population[sim.citizens[i].home];
    }
    check(names.size() == 42 && sim.Name(0) == L"라우" && sim.Name(12) == L"엘다",
          "all authored citizens have distinct stable names");
    for (int town = 0; town < SettlementWorld::TownCount; ++town)
    {
        check(SettlementWorld::TownAt(SettlementWorld::Center(town)) == town &&
                  world.CanOccupy(SettlementWorld::Market(town)) &&
                  world.CanOccupy(SettlementWorld::Center(town)),
              "each town has accessible market and central refuge");
        if (town >= 2)
            check(population[town] == 6, "each new town receives six residents");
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
    check(Distance(SettlementWorld::Center(0), SettlementWorld::Center(1)) > 22 &&
              RegionGridSize == 80,
          "town spacing doubles and navigation covers the expanded eighty-tile region");
    for (int town = 0; town < SettlementWorld::TownCount; ++town)
    {
        const auto center = SettlementWorld::Center(town);
        const auto chunk = world.GenerateChunk(center.cx, center.cy);
        int houses = 0;
        for (const auto& tile : chunk.tiles)
            houses += tile.prop == Prop::House;
        check(houses == 8, "expanded villages contain eight spaced houses");
        const auto sample = [&](float x, float y)
        {
            return Place(center.cx, center.cy, x, y);
        };
        check(!world.CanOccupy(sample(.5f, 3.5f)) &&
                  world.CanOccupy(sample(RoadLower + .5f, .5f)) &&
                  world.CanOccupy(sample(RoadUpper + .5f, ChunkSize - .5f)) &&
                  world.CanOccupy(sample(.5f, RoadLower + .5f)) &&
                  world.CanOccupy(sample(ChunkSize - .5f, RoadUpper + .5f)),
              "town perimeter is solid while all four road entrances remain passable");
        check(chunk.tiles[8 * ChunkSize + 8].surface == GetTownTheme(town).surface,
              "authored town surface is retained in generated terrain");
        if (town == 6)
            check(!world.CanOccupy(sample(3.5f, 5.5f)) && world.CanOccupy(sample(4.5f, 9.5f)),
                  "harbor water blocks movement while its connected jetty is walkable");
    }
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
    world.Die();
    world.Die();
    check(world.echoes.size() == 1 && sim.citizens.size() == 43 && sim.citizens[42].heir == 0,
          "one player death adds exactly one independent heir");
    std::stringstream saved;
    sim.Write(saved);
    SettlementWorld loaded;
    check(loaded.Read(saved, world.echoes.size()) && loaded.citizens.size() == 43 &&
              loaded.citizens[3].health == 0 && loaded.history.size() == sim.history.size() &&
              loaded.playerCoins == sim.playerCoins && !loaded.pk,
          "save round trip preserves death, resources, heirs and history; PK resets safely");
    const auto before = loaded.citizens.size();
    std::istringstream truncated(saved.str().substr(0, 100));
    check(!loaded.Read(truncated, 1) && loaded.citizens.size() == before,
          "corrupt save fails without replacing live state");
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
    incidents.Stream();
    auto& records = incidents.society;
    for (auto& citizen : records.citizens)
        citizen.position = Place(2, 2, 3.5f, 3.5f);
    auto& reporter = records.citizens[0];
    reporter.position = incidents.Player().WorldPosition();
    reporter.clues = 0;
    const auto initialEvents = records.history.size();
    check(records.Interact(incidents) && records.history.size() == initialEvents + 1 &&
              records.history.back().kind == SocietyEvent::Rumor &&
              records.history.back().actor == 0 && records.history.back().subject == -1,
          "actual unverified dialogue logs its speaker and player recipient");
    reporter.clues = 1;
    records.Interact(incidents);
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
    check(mapJson.find("\"width\":16,\"height\":16") != std::string::npos &&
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
        check(migrated && oldSave.citizens.size() == 43 && oldSave.citizens[12].heir == 0 &&
                  oldSave.citizens[0].target == 12 && oldSave.citizens[1].health == 0 &&
                  oldSave.citizens[13].rosterId == 12 && oldSave.Name(13) == L"엘다" &&
                  oldSave.history[0].actor == 12 && oldSave.citizens[0].position.x == 7 &&
                  oldSave.citizens[0].position.y == 9,
              "legacy migration appends residents without shifting heirs, targets or event IDs");
        if (migrated)
        {
            std::stringstream expandedSave;
            oldSave.Write(expandedSave);
            SettlementWorld reloaded;
            check(reloaded.Read(expandedSave, 1) && reloaded.citizens.size() == 43 &&
                      reloaded.Name(13) == L"엘다" && reloaded.citizens[12].heir == 0,
                  "reloading migrated saves preserves names without duplicating residents");
            oldSave.citizens[13].rosterId = 0;
            std::stringstream duplicate;
            oldSave.Write(duplicate);
            check(!reloaded.Read(duplicate, 1), "duplicate authored identities are rejected");
        }
    }
    SettlementWorld oldGeometry = records;
    for (auto& citizen : oldGeometry.citizens)
    {
        citizen.position.x /= 2;
        citizen.position.y /= 2;
        citizen.destination.x /= 2;
        citizen.destination.y /= 2;
    }
    std::stringstream oldGeometrySave;
    oldGeometry.Write(oldGeometrySave);
    auto versionThree = oldGeometrySave.str();
    versionThree.replace(0, std::string("SETTLEMENT_WORLD_4").size(), "SETTLEMENT_WORLD_3");
    std::istringstream oldGeometryInput(versionThree);
    SettlementWorld upgradedGeometry;
    check(upgradedGeometry.Read(oldGeometryInput, 0) && upgradedGeometry.citizens.size() == 42 &&
              upgradedGeometry.citizens[0].position.x == records.citizens[0].position.x &&
              upgradedGeometry.Name(12) == L"엘다",
          "seven-town old geometry expands once without changing identities");
    std::cout << "Failures: " << failures << '\n';
    return failures ? 1 : 0;
}
