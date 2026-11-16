#include "SettlementWorld.h"
#include "PrototypeWorld.h"
#include <algorithm>

namespace prototype
{
    std::wstring SettlementWorld::Describe(std::size_t index) const
    {
        const auto& c = citizens[index];
        static const wchar_t* voices[][4] = {
            {L"불이 작아졌네요. 장작부터 보태고 이야기할까요?",
             L"추운 손부터 녹여요. 밤을 버티려면 온기가 필요하니까요.",
             L"불씨를 옮길 때는 서두르면 안 돼요. 작은 불도 오래 지킬 수 있어요.",
             L"빈자리가 보여도 불은 꺼 두지 않아요. 돌아올 사람이 있을 테니까요."},
            {L"발소리를 조금 줄여 줘요. 숲에서는 우리가 먼저 들키거든요.",
             L"바람이 바뀌었어요. 오늘은 짐승의 냄새를 쫓기 어렵겠군요.",
             L"잡은 것보다 놓친 것을 더 오래 기억해요. 다음 사냥에 도움이 되죠.",
             L"멀리 가려면 신발 끈부터 살펴요. 숲에서는 사소한 게 목숨을 지켜요."},
            {L"물건을 보기 전에 필요한 것부터 말해 봐요. 쓸모없는 짐은 무겁기만 하죠.",
             L"동전 소리보다 손님 발소리가 반갑죠. 오늘은 뭘 찾나요?",
             L"값에는 이유가 있어요. 여기까지 물건을 가져오는 길도 공짜는 아니거든요.",
             L"좋은 거래는 다음 만남을 남겨요. 한 번 보고 끝낼 생각은 없어요."},
            {L"그렇게 가까이 서지 마. 서로 손이 보이는 거리가 좋겠어.",
             L"길에서 주운 걸 전부 훔친 거라고 부르진 마. 주인이 없는 것도 있으니까.",
             L"내 주머니 사정은 묻지 마. 네 것도 묻지 않을 테니.",
             L"약한 모습을 보이면 길이 더 험해져. 적어도 나는 그렇게 배웠어."},
            {L"잠깐만요. 방금 떠오른 생각을 적고 나면 듣겠습니다.",
             L"같은 문양이라도 남긴 시기가 다를 수 있어요. 순서가 중요하지요.",
             L"기록의 빈칸이 마음에 걸려요. 적힌 것만큼 지워진 것도 봐야 합니다.",
             L"그럴듯한 설명은 많아요. 확인할 수 있는 설명을 찾는 중입니다."},
            {L"길 한가운데는 비워 두세요. 급히 지나갈 사람이 있을 수 있습니다.",
             L"마을에 들어올 때 낯선 발자국을 보았습니까? 작은 흔적도 알려 주세요.",
             L"조용한 순찰이 좋은 순찰이지요. 아무 일 없이 돌아오는 게 목표입니다.",
             L"무기는 내려 두고 말합시다. 여기서는 다들 잠시 쉬어야 하니까요."}};
        const std::size_t identity = c.rosterId >= 0 ? std::size_t(c.rosterId) : index;
        std::wstring text = voices[int(c.profession)][(identity / 6) % 4];
        static const wchar_t* introductions[] = {
            L"장작 타는 소리를 들으면 사람들이 잠들었는지 알 수 있어요. 오늘도 불을 지키고 있지요.",
            L"저는 발자국보다 꺾인 가지를 먼저 봐요. 급히 달아난 짐승은 흔적을 많이 남기거든요.",
            L"사냥이 끝나면 활시위를 꼭 풀어 둬요. 오래 쓰려면 쉬게 해 줘야 하니까요.",
            L"물건을 고를 때 손잡이부터 살펴요. 매일 잡는 부분이 튼튼해야 오래 쓰죠.",
            L"길에서는 모르는 사람의 친절부터 의심해. 덕분에 여기까지 살아왔지.",
            L"읽을 수 없는 글자도 모양은 남겨 둬요. 나중에 다른 기록과 맞아떨어질 수 있으니까요.",
            L"순찰을 마치면 문단속을 한 번 더 봅니다. 마지막 확인이 늘 마음에 남더군요.",
            L"가벼운 짐을 좋아해요. 사냥길이 길어지면 작은 무게도 어깨를 누르니까요.",
            L"손님에게 산 물건의 쓰임을 물어보곤 해요. 다음에 뭘 들여올지 알 수 있거든요.",
            L"남들이 지나친 각주를 읽는 게 좋아요. 중요한 말이 구석에 남을 때가 있거든요.",
            L"빈 주머니로 길을 나서 본 적 있나? 그때는 풍경 같은 건 눈에도 안 들어와.",
            L"밤 순찰 때는 발소리를 세어 봅니다. 익숙한 길에서도 낯선 소리가 들릴 수 있으니까요."};
        if (c.rosterId >= 0 && c.rosterId < 12 && c.heir < 0)
            text = introductions[c.rosterId];
        static const wchar_t* habits[] = {
            L" 비 오는 날에는 처마 밑에서 빗소리를 듣는 게 좋아요.",
            L" 잠들기 전에는 오늘 한 일을 한 가지씩 떠올려요.",
            L" 새 길보다는 익숙한 길로 돌아오는 편이에요.",
            L" 해 뜨기 전의 조용한 시간을 좋아해요.",
            L" 작은 돌을 보면 손에 쥐어 보곤 해요. 모양이 다 다르거든요.",
            L" 낯선 사람을 만나면 어느 길로 왔는지부터 궁금해져요.",
            L" 밤하늘을 보면 별자리에 제멋대로 이름을 붙이곤 해요.",
            L" 쉬는 날에는 아무 목적 없이 천천히 걷고 싶어요.",
            L" 따뜻한 식사를 할 때가 하루 중 가장 좋아요."};
        text += habits[(identity / 24) % 9];
        text += L"\n저는 " + Name(index) + L". " + TownName(c.home) + L"에 살고 있어요.";
        if (c.health < c.maximumHealth * .4f)
            text += L" 지금은 상처가 깊어서 오래 이야기하기 어렵겠어요.";
        else if (c.activity == Activity::Flee || c.activity == Activity::FightMonster)
            text += L" 가까이에 위험이 있어요. 안전한 곳으로 먼저 움직여요.";
        else if (c.letter >= 0)
            text += L" 전할 편지가 있어서 곧 길을 나서야 해요.";
        else
        {
            static const wchar_t* activities[] = {L" 잠깐 쉬면서 끼니를 챙기는 중이에요.",
                                                  L" 사냥할 곳을 살피고 있어요.",
                                                  L" 오늘 거래할 물건을 챙기고 있어요.",
                                                  L" 지금은 길을 살피고 있어요.",
                                                  L" 조사하던 것을 조금 더 살펴보려 해요.",
                                                  L" 순찰하던 길로 곧 돌아가야 해요.",
                                                  L"",
                                                  L" 전할 편지가 있어요.",
                                                  L" 새로 살 곳으로 가는 중이에요.",
                                                  L" 안전한 곳부터 찾아야겠어요.",
                                                  L" 가까운 위험부터 막아야겠어요."};
            text += activities[int(c.activity)];
        }
        if (c.heir >= 0)
            text += L"\n낯익은 습관은 남았지만, 누군가의 삶을 모두 기억하지는 못해요.";
        if (c.moveTown >= 0)
            text += L"\n전해 들은 소식을 따라 " + std::wstring(TownName(c.moveTown)) +
                    L"로 이사하고 있어요.";
        return text;
    }

    std::wstring SettlementWorld::ClueDialogue(std::size_t index) const
    {
        const auto& c = citizens[index];
        std::wstring text;
        int newest = -1;
        for (int report : c.knownNews)
            if (report >= 0 && std::size_t(report) < news.size() && news[report].town != c.home)
                newest = (std::max)(newest, report);
        if (newest >= 0)
            text += L"\n전해 들은 소식: " + std::wstring(TownName(news[newest].town)) +
                    L"의 살림과 치안에 관한 이야기예요. 최신 상황인지는 아직 몰라요.";
        if (c.clues & 1u)
            text += L"\n직접 본 사실: 폐탑에 흰 문 모양의 문양이 있었어요. 뜻은 아직 몰라요.";
        else
        {
            static const wchar_t* rumors[] = {
                L"불 곁에서 자장가 이야기를 들었어요. 먼 곳에서도 들린다지만 직접 확인하지는 못했어요.",
                L"숲에서도 그 자장가가 들린다는 말이 돌아요. 저는 발자국만 쫓았지, 노래의 출처는 못 봤어요.",
                L"길을 오가는 손님들이 같은 자장가 이야기를 해요. 전해 들었을 뿐이라 사실인지는 몰라요.",
                L"그 노래? 먼 길에서도 들린다더군. 내 귀로 들은 건 아니야.",
                L"같은 자장가를 들었다는 전언은 있어요. 출처가 분명하지 않아 아직 증거로 삼지 않습니다.",
                L"자장가에 관한 신고는 들었습니다. 제가 직접 확인한 사실은 아닙니다."};
            text += L"\n" + std::wstring(rumors[int(c.profession)]);
        }
        if (c.clues & 2u)
            text += L"\n확인한 장부: 사망일과 출생 기록의 연결이 드러났어요.";
        return text.empty() || text.front() != L'\n' ? text : text.substr(1);
    }

    std::wstring SettlementWorld::GoalDialogue(std::size_t index) const
    {
        const auto& c = citizens[index];
        static const wchar_t* goals[][3] = {
            {L"아침까지 모두가 불 곁에서 버틸 수 있으면 좋겠어요.",
             L"겨울이 오기 전에 장작과 식량을 넉넉히 모으고 싶어요.",
             L"왜 사람들은 같은 불을 그리워하는지 알고 싶어요."},
            {L"다치지 않고 돌아오는 사냥꾼이 되고 싶어요.",
             L"다음 사냥을 걱정하지 않을 만큼 전리품을 모으고 싶어요.",
             L"짐승들이 피하는 길에 무엇이 있는지 알아보고 싶어요."},
            {L"물건을 팔고도 건강하게 다음 마을에 닿는 게 우선이에요.",
             L"언젠가는 제 이름을 건 가게를 열고 싶어요.",
             L"물건이 오가는 길을 따라 사람들의 이야기도 모으고 싶어요."},
            {L"내일도 살아 있는 것. 지금 내게는 그게 전부야.",
             L"남의 눈치를 보지 않아도 될 만큼 챙겨 둘 거야.",
             L"누가 이 길의 주인을 정했는지, 그 이유를 알고 싶어."},
            {L"밤새 기록을 읽어도 몸이 버텨 줬으면 해요.",
             L"연구를 중단하지 않을 만큼 자금을 마련하고 싶어요.",
             L"흰 문 문양과 생명의 기록 사이에 빠진 연결을 찾고 싶어요."},
            {L"제 순찰 구역에서 모두가 무사히 아침을 맞는 겁니다.",
             L"급료를 모아 가족이 머물 안전한 집을 마련하고 싶습니다.",
             L"위험이 시작되는 이유를 알아야 다음 일을 막을 수 있겠지요."}};
        std::wstring text = goals[int(c.profession)][int(c.ambition)];
        static const wchar_t* personal[] = {
            L"\n아침에 서두르지 않아도 되는 날을 기다려요.",
            L"\n한 번 정한 약속은 끝까지 지키고 싶어요.",
            L"\n제가 떠나도 누군가는 제 이름을 기억해 줬으면 해요.",
            L"\n언젠가는 아직 가 보지 못한 마을에서 살아 보고 싶어요.",
            L"\n제가 가진 것을 누군가에게 떳떳하게 물려주고 싶어요.",
            L"\n남의 도움 없이 해낼 수 있는 일을 하나씩 늘리고 있어요.",
            L"\n좋아하는 일을 그만두지 않아도 될 만큼이면 충분해요.",
            L"\n멀리 가더라도 돌아올 자리는 남겨 두고 싶어요.",
            L"\n오늘보다 내일 덜 두려워지는 게 제 작은 바람이에요."};
        const std::size_t identity = c.rosterId >= 0 ? std::size_t(c.rosterId) : index;
        text += personal[(identity / 24) % 9];
        if (c.relationship[0] >= 8)
            text += L"\n마을을 도와준 일은 기억하고 있어요. 당신에게는 이 이야기를 해도 되겠네요.";
        else if (c.relationship[3] > 10 || c.relationship[1] > 10)
            text += L"\n아직 당신을 믿기는 어려워요. 오늘은 여기까지만 이야기하죠.";
        if (c.heir >= 0)
            text += L"\n누군가의 흔적이 남아 있어도 이번 삶의 선택은 제가 하고 싶어요.";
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
            world.dialogueText = Describe(std::size_t(speaker));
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
            // Residents start with their own lives; the shared story is an explicit topic.
            if (TownAt(c.position) == 0 &&
                world.OpenEmberDialogue(TownAt(world.Player().WorldPosition())))
                return;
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
                world.dialogueText = ClueDialogue(std::size_t(speaker));
                if (!(c.clues & 1u))
                    Record(world, SocietyEvent::Rumor, speaker, -1, 1, c.home);
            }
        }
        else
        {
            c.relationship[0] = (std::min)(100.f, c.relationship[0] + 1);
            c.relationship[5] = (std::min)(100.f, c.relationship[5] + 1);
            world.dialogueText = GoalDialogue(std::size_t(speaker));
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
