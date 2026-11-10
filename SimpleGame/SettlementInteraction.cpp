#include "SettlementWorld.h"
#include "PrototypeWorld.h"
#include <algorithm>

namespace prototype
{
    std::wstring SettlementWorld::Describe(std::size_t index) const
    {
        const auto& c = citizens[index];
        std::wstring text = std::wstring(JobName(c.profession)) + L" · 목표: " +
                            AmbitionName(c.ambition) + L"\n지금은 " + ActivityName(c.activity) +
                            L" 중입니다. 체력 " + std::to_wstring(int(c.health)) + L" / " +
                            std::to_wstring(int(c.maximumHealth)) + L", 자산 " +
                            std::to_wstring(c.coins) + L", 물품 " + std::to_wstring(c.goods) +
                            L", 깨달음 " + std::to_wstring(int(c.insight)) + L".";
        if (c.heir >= 0)
            text += L"\n낯익은 습관은 남았지만, 누군가의 삶을 모두 기억하지는 못해요.";
        text += L"\n살 곳: " + std::wstring(TownName(c.home)) + L" · 개인 주택 #" +
                std::to_wstring(c.house + 1);
        if (c.moveTown >= 0)
            text += L"\n전해 들은 소식을 따라 " + std::wstring(TownName(c.moveTown)) +
                    L"로 이사하고 있어요.";
        int newest = -1;
        for (int report : c.knownNews)
            if (report >= 0 && news[report].town != c.home)
                newest = (std::max)(newest, report);
        if (newest >= 0)
            text += L"\n전해 들은 소식: " + std::wstring(TownName(news[newest].town)) +
                    L"의 살림과 치안에 관한 이야기예요. 최신 상황인지는 아직 몰라요.";
        if (c.clues & 1u)
            text += L"\n직접 본 사실: 폐탑에 흰 문 모양의 문양이 있었어요. 뜻은 아직 몰라요.";
        else
            text += L"\n소문: 먼 곳에서도 같은 자장가를 들었다지만, 저는 확인하지 못했어요.";
        if (c.clues & 2u)
            text += L"\n확인한 장부: 사망일과 출생 기록의 연결이 드러났어요.";
        return text;
    }

    std::wstring SettlementWorld::EventText(const SocietyRecord& e) const
    {
        const auto who = e.actor < 0 ? L"플레이어" : Name(std::size_t(e.actor));
        const auto other = e.subject < 0 ? L"플레이어" : Name(std::size_t(e.subject));
        switch (e.kind)
        {
        case SocietyEvent::Birth:
            return who + L" 탄생 · 독립된 삶의 시작";
        case SocietyEvent::Hunt:
            return who + L" 사냥 성공 · 물품 +2";
        case SocietyEvent::Trade:
            return who + (e.amount < 0 ? L" 물품 구매" : L" 물품 판매");
        case SocietyEvent::Raid:
            return who + L" → " + other +
                   (e.amount == 0 ? L" 공격" : L" 약탈 " + std::to_wstring(e.amount));
        case SocietyEvent::Death:
            return who + L" → " + other + L" 살해 · 전투 사망 확인";
        case SocietyEvent::MonsterAttack:
            return L"몬스터 → " + other + L" 공격 · 피해 " + std::to_wstring(e.amount);
        case SocietyEvent::MonsterDeath:
            return L"몬스터 → " + other + L" 전투 사망 확인";
        case SocietyEvent::MonsterSlain:
            return who + L" 몬스터 처치 · 사냥 전리품 획득";
        case SocietyEvent::Rumor:
            if (e.amount >= 1000)
                return (e.actor < 0 ? std::wstring(L"마을 게시판") : who) + L" → " + other +
                       L" 마을 소식 전달 · 전언이며 현재 상황은 미확인";
            return who + L" → " + other +
                   L" 소문 전달: 먼 곳에서도 같은 자장가를 들었다는 이야기 (미확인·최초 출처 불명)";
        case SocietyEvent::Insight:
            return who + L" 폐탑 연구 · 깨달음 " + std::to_wstring(e.amount);
        case SocietyEvent::Relief:
            return std::wstring(TownName(e.town)) + L" 구호 물품 확보";
        case SocietyEvent::Treatment:
            return L"플레이어가 마을에서 치료받음";
        case SocietyEvent::WantedCleared:
            if (e.amount > 0)
                return L"벌금 납부 · 플레이어 수배 해제";
            return e.amount < 0 ? L"재탄생 · 이전 삶의 수배 해제"
                                : L"추격을 따돌려 플레이어 수배 해제";
        case SocietyEvent::Ledger:
            return e.amount == 1 ? L"방앗간 등록 장부 발견"
                                 : L"등록 장부 공개 · 주민들이 사실을 알게 됨";
        case SocietyEvent::MailSent:
            return std::wstring(TownName(e.town)) + L" 우편 발송 대기 · 편지 #" +
                   std::to_wstring(e.amount);
        case SocietyEvent::MailDelivered:
            return who + L" 우편 배달 완료 → " + TownName(e.town);
        case SocietyEvent::MailLost:
            return who + L" 우편 운송 중단 · 편지 #" + std::to_wstring(e.amount);
        case SocietyEvent::MigrationPlanned:
            return who + L" 이주 결정 · " + TownName(e.amount) + L" → " + TownName(e.town);
        case SocietyEvent::Migration:
            return who + L" 이주 및 새 집 입주 완료 · " + TownName(e.amount) + L" → " +
                   TownName(e.town);
        }
        return L"기록";
    }

    int SettlementWorld::ConversationTarget(const PrototypeWorld& world) const
    {
        const auto position = world.Player().WorldPosition();
        // Inspectable story locations take priority over nearby residents.
        if (world.dialogueOpen || world.deathEffect > 0 || world.Player().health <= 0 ||
            world.combat.AtEmberLair(position) || world.AtEmberRuin() ||
            (world.combat.emberStage == EmberStage::Complete && ledger < 2 &&
             TownAt(position) == 1 && Distance(position, Market(1)) <= 2.5f))
            return -1;
        return Nearest(position, 2.1f);
    }

    bool SettlementWorld::Interact(PrototypeWorld& world)
    {
        speaker = ConversationTarget(world);
        if (speaker >= 0)
        {
            world.dialogueName =
                Name(std::size_t(speaker)) + L" · " + JobName(citizens[speaker].profession);
            if (TownAt(citizens[speaker].position) == 0 &&
                world.OpenEmberDialogue(TownAt(world.Player().WorldPosition())))
                return true;
            world.dialogueText = Describe(std::size_t(speaker));
            if (!(citizens[speaker].clues & 1u))
                Record(world, SocietyEvent::Rumor, speaker, -1, 1, citizens[speaker].home);
            const int heir = citizens[speaker].heir;
            if (heir >= 0 && std::size_t(heir) < world.echoes.size())
            {
                static const wchar_t* habits[] = {L" 불 곁에 오래 머물고 싶은 습관이 있어요.",
                                                  L" 낯선 길을 계속 걷고 싶은 습관이 있어요.",
                                                  L" 이유도 모르는데 자꾸 달리고 싶어요."};
                world.dialogueText += habits[world.echoes[heir].inherited.Pattern()];
            }
            world.dialogueOpen = true;
            return true;
        }
        // An unmanned village board preserves access even if every named NPC has died.
        const int town = TownAt(world.Player().WorldPosition());
        if (town < 0 || Distance(world.Player().WorldPosition(), Market(town)) > 2.5f)
            return false;
        if (world.OpenEmberDialogue(town))
            return true;
        if (town == 1 && ledger == 0)
        {
            ledger = 1;
            world.notice =
                L"등록 장부 발견: 사망일과 출생 기록이 연결되어 있다. F를 다시 눌러 공개합니다.";
            Record(world, SocietyEvent::Ledger, -1, -1, ledger, town);
        }
        else if (town == 1 && ledger == 1)
        {
            ledger = 2;
            for (auto& c : citizens)
                if (TownAt(c.position) == town && c.health > 0 &&
                    Distance(c.position, Market(town)) < 5)
                    c.clues |= 2u;
            world.notice =
                L"장부를 공개했습니다. 방앗간 주민이 이 사실을 알게 되었고 기록은 다음 삶에도 남습니다.";
            Record(world, SocietyEvent::Ledger, -1, -1, ledger, town);
        }
        else
            world.notice =
                L"마을 게시판: B 구매 / V 판매 / H 치료. 주민과 대화하여 물품을 기부할 수 있습니다.";
        world.Save();
        return true;
    }

    void SettlementWorld::Choose(PrototypeWorld& world, int choice)
    {
        if (speaker < 0 || std::size_t(speaker) >= citizens.size() || !world.dialogueOpen)
            return;
        auto& c = citizens[speaker];
        if (c.health <= 0 || Distance(c.position, world.Player().WorldPosition()) > 3)
        {
            world.CloseDialogue();
            world.notice = L"상대가 자리를 떠났습니다. 월드는 대화 중에도 계속 움직입니다.";
            return;
        }
        if (choice == 0)
        {
            const int town = TownAt(world.Player().WorldPosition());
            if (town < 0 || playerGoods <= 0 || towns[town].stock >= 10000)
                world.dialogueText = L"마을 안에서 물품 1개가 있어야 구호에 기부할 수 있어요.";
            else
            {
                --playerGoods;
                ++towns[town].stock;
                towns[town].relief = (std::min)(10000, towns[town].relief + 1);
                towns[town].restored = towns[town].relief >= 3;
                c.relationship[0] = (std::min)(100.f, c.relationship[0] + 8);
                c.relationship[2] = (std::min)(100.f, c.relationship[2] + 5);
                c.relationship[4] = (std::min)(100.f, c.relationship[4] + 2);
                world.dialogueText =
                    towns[town].restored
                        ? L"안식처가 회복되었어요. 주민 회복 속도와 치료 효과가 좋아집니다."
                        : L"기부를 기록했어요. 물품 3개를 모으면 안식처를 회복할 수 있어요.";
                Record(world, SocietyEvent::Relief, -1, speaker, 1, town);
            }
        }
        else if (choice == 1)
        {
            // Evidence has a second access route through a resident, never a single-NPC gate.
            if (c.home == 1 && ledger < 2)
            {
                ++ledger;
                c.clues |= 2u;
                Record(world, SocietyEvent::Ledger, -1, speaker, ledger, 1);
                world.dialogueText =
                    ledger == 1
                        ? L"직접 확인한 장부예요. 사망일과 출생 기록이 연결돼 있어요. 다시 물으면 공개하겠습니다."
                        : L"장부의 기록을 공개했어요. 이것만으로 생명의 기원을 단정할 수는 없어요.";
                if (ledger == 2)
                    for (auto& resident : citizens)
                        if (TownAt(resident.position) == 1 && resident.health > 0 &&
                            Distance(resident.position, Market(1)) < 5)
                            resident.clues |= 2u;
            }
            else
            {
                world.dialogueText = Describe(std::size_t(speaker));
                if (!(c.clues & 1u))
                    Record(world, SocietyEvent::Rumor, speaker, -1, 1, c.home);
            }
        }
        else
        {
            c.relationship[0] = (std::min)(100.f, c.relationship[0] + 1);
            c.relationship[5] = (std::min)(100.f, c.relationship[5] + 1);
            world.dialogueText = L"제 목표는 " + std::wstring(AmbitionName(c.ambition)) +
                                 L"이에요. 잃은 삶의 흔적을 품더라도, 다음 선택은 제 몫이지요.";
        }
        world.Save();
    }

    void SettlementWorld::PlayerTrade(PrototypeWorld& world, bool buy)
    {
        const int town = TownAt(world.Player().WorldPosition());
        if (town < 0 || Distance(world.Player().WorldPosition(), Market(town)) > 2.5f)
        {
            world.notice = L"거래하려면 마을의 천막 시장 가까이 이동하세요.";
            return;
        }
        if (playerCrime > 0)
        {
            world.notice = L"수배 중에는 거래할 수 없습니다. 마을 안에서 H로 벌금을 납부하세요.";
            return;
        }
        const int price = Price(town) + (buy ? 2 : 0);
        if (!Exchange(town, playerCoins, playerGoods, buy, price))
            world.notice = L"거래 실패: 소지금·물품 또는 시장 재고·자금이 부족합니다.";
        else
        {
            world.notice = buy ? L"물품 1개를 구매했습니다." : L"물품 1개를 판매했습니다.";
            Record(world, SocietyEvent::Trade, -1, -1, buy ? -price : price, town);
            world.Save();
        }
    }

    void SettlementWorld::PlayerRest(PrototypeWorld& world)
    {
        const int town = TownAt(world.Player().WorldPosition());
        if (playerCrime > 0)
        {
            const int fine = WantedFine();
            if (town < 0)
            {
                world.notice = L"마을 안에서 H로 벌금을 납부할 수 있습니다.";
                return;
            }
            if (playerCoins < fine)
            {
                world.notice =
                    L"벌금까지 " + std::to_wstring(fine - playerCoins) + L"전 부족합니다.";
                return;
            }
            playerCoins -= fine;
            towns[town].treasury = (std::min)(1000000, towns[town].treasury + fine);
            ClearWanted(world, town, fine);
            world.notice = L"벌금을 납부했습니다. 수배가 해제되었습니다.";
        }
        else
        {
            if (town < 0 || playerCoins < 5 || towns[town].stock <= 0 ||
                towns[town].treasury > 999995 ||
                world.Player().health >= world.combat.MaximumHealth())
            {
                world.notice = L"마을 치료: 체력이 부족하고 소지금 5, 마을 식량이 필요합니다.";
                return;
            }
            playerCoins -= 5;
            towns[town].treasury += 5;
            --towns[town].stock;
            world.Player().health =
                (std::min)(world.combat.MaximumHealth(),
                           world.Player().health + (towns[town].restored ? 60 : 35));
            world.notice = L"마을에서 치료받았습니다.";
            Record(world, SocietyEvent::Treatment, -1, -1, 5, town);
        }
        world.Save();
    }

    void SettlementWorld::PlayerAttack(PrototypeWorld& world)
    {
        if (!pk || playerAttackTimer > 0 || world.dialogueOpen || world.deathEffect > 0)
        {
            world.notice = L"NPC 공격: P로 PK 모드를 켠 뒤, 가까이서 X를 누르세요.";
            return;
        }
        const int target = Nearest(world.Player().WorldPosition(), 1.8f);
        if (target < 0 ||
            !world.combat.Visible(world, world.Player().WorldPosition(), citizens[target].position))
        {
            world.notice = L"공격 가능한 NPC가 사거리 안에 없습니다.";
            return;
        }
        playerAttackTimer = .65f;
        world.Player().attackMotion.Begin(AttackKind::Melee,
                                          world.clock,
                                          world.Player().WorldPosition(),
                                          citizens[target].position,
                                          .48f);
        Damage(world, -1, target, world.combat.Damage(), false);
        world.notice = L"NPC를 공격했습니다. 수배와 관계 악화가 발생하며 경비병이 대응합니다.";
        world.Save();
    }
}
