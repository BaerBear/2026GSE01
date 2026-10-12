#include "Prototype.h"
#include "PrototypeWorld.h"
#include "CitizenActor.h"
#include <iostream>
#include <sstream>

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
    check(world.chunks.size() == 121 && sim.citizens.size() == 12 && sim.Living() == 12,
          "unchanged streaming radius and twelve independent villagers");
    check(world.Scene().OfType(std::type_index(typeid(CitizenActor))).size() == 12,
          "citizens participate through polymorphic scene actors");
    check(world.CanOccupy(SettlementWorld::Market(0)) &&
              world.CanOccupy(SettlementWorld::Market(1)) &&
              world.CanOccupy(SettlementWorld::StudySite()),
          "markets and study destination are reachable floor tiles");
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
    check(world.echoes.size() == 1 && sim.citizens.size() == 13 && sim.citizens[12].heir == 0,
          "one player death adds exactly one independent heir");
    std::stringstream saved;
    sim.Write(saved);
    SettlementWorld loaded;
    check(loaded.Read(saved, world.echoes.size()) && loaded.citizens.size() == 13 &&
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
    std::cout << "Failures: " << failures << '\n';
    return failures ? 1 : 0;
}
