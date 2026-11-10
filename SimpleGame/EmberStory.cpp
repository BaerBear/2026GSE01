#include "PrototypeWorld.h"
#include <algorithm>

namespace prototype
{
    bool PrototypeWorld::AtEmberRuin() const
    {
        return combat.emberStage == EmberStage::Ruin &&
               Distance(Player().WorldPosition(), SettlementWorld::RuinSite()) < 2.5f;
    }

    const wchar_t* PrototypeWorld::EmberObjective() const
    {
        switch (combat.emberStage)
        {
        case EmberStage::Rumor:
            return L"모닥불 마을에서 소문 듣기";
        case EmberStage::Ruin:
            return L"광장 북동쪽 폐탑 조사";
        case EmberStage::Testimony:
            return L"폐탑의 흔적을 주민에게 전하기";
        case EmberStage::Lair:
            return combat.bossActive ? L"동쪽 굴의 그라브 막기" : L"동쪽 마을 밖 재의 흔적 찾기";
        case EmberStage::Return:
            return L"모닥불 마을로 돌아가 보고";
        case EmberStage::Complete:
            return society.ledger < 2 ? L"서쪽 마을의 등록 장부 조사" : nullptr;
        }
        return nullptr;
    }

    bool PrototypeWorld::OpenEmberDialogue(int town)
    {
        if (town != 0)
            return false;
        const int resident = society.speaker;
        switch (combat.emberStage)
        {
        case EmberStage::Rumor:
            emberTalk = EmberTalk::Rumor;
            dialogueText = L"어젯밤 우물가와 성벽 길에서 같은 자장가를 들었다는 사람이 있었어요. "
                           L"둘 다 노랫소리가 멎자 사냥개 울음이 들렸대요. "
                           L"새벽에는 재 묻은 발자국이 광장 북동쪽 폐탑에서 끊겼어요.";
            if (resident >= 0 && society.citizens[resident].rosterId == 0)
                dialogueText += L" 라우는 모닥불에 장작을 한 조각 더 넣었다.";
            break;
        case EmberStage::Testimony:
            emberTalk = EmberTalk::Testimony;
            dialogueText =
                L"그 발자국은 그라브의 것이에요. 그런데 탑에 적힌 노랫말은 "
                L"그 사냥개가 남긴 게 아니겠죠. 동쪽 길에서 꺼진 횃불 두 개를 따라가 보세요. "
                L"불을 살려 두면 놈을 둘러싼 재가 벗겨질 거예요.";
            if (!echoes.empty())
                dialogueText += L" 계승자도 그 노래의 첫 소절을 안다고 했어요.";
            break;
        case EmberStage::Return:
            emberTalk = EmberTalk::Return;
            dialogueText =
                L"목줄 안쪽의 흰 문 문양이 탑에 남은 문양과 같군요. "
                L"사람들이 이제 밤에도 불 곁에 남겠다고 해요. "
                L"하지만 누가 그라브에게 목줄을 채웠는지는 서쪽 메마른 방앗간의 장부를 봐야겠어요.";
            break;
        default:
            return false;
        }
        if (resident < 0)
            dialogueName = L"모닥불 마을 · 게시판";
        dialogueOpen = true;
        return true;
    }

    const wchar_t* PrototypeWorld::EmberDialogueChoices() const
    {
        const bool resident = society.speaker >= 0;
        switch (emberTalk)
        {
        case EmberTalk::Rumor:
            return resident ? L"1 폐탑을 살피겠다    2 자장가에 대해 묻기    3 평소 대화"
                            : L"1 폐탑 조사 기록하기    2 남겨진 증언 읽기";
        case EmberTalk::Testimony:
            return resident ? L"1 횃불 준비 (물품 1개)    2 곧장 추적    3 평소 대화"
                            : L"1 횃불 준비 (물품 1개)    2 곧장 추적";
        case EmberTalk::Return:
            return resident ? L"1 소식을 전하고 안식처 복구    2 목줄 살피기    3 평소 대화"
                            : L"1 기록을 남기고 안식처 복구    2 목줄 살피기";
        case EmberTalk::Done:
            return L"";
        case EmberTalk::None:
            return nullptr;
        }
        return nullptr;
    }

    void PrototypeWorld::ChooseEmberDialogue(int choice)
    {
        const int resident = society.speaker;
        if (resident >= 0 &&
            (society.citizens[resident].health <= 0 ||
             Distance(society.citizens[resident].position, Player().WorldPosition()) > 3))
        {
            CloseDialogue();
            notice = L"상대가 자리를 떠났습니다. 모닥불 마을 게시판에도 증언이 남아 있습니다.";
            return;
        }
        if (emberTalk == EmberTalk::Done)
            return;
        if (choice == 2)
        {
            if (resident >= 0)
            {
                emberTalk = EmberTalk::None;
                dialogueText = society.Describe(std::size_t(resident));
            }
            return;
        }
        switch (emberTalk)
        {
        case EmberTalk::Rumor:
            if (choice == 1)
            {
                dialogueText = L"두 사람 모두 첫 소절을 똑같이 기억했어요. "
                               L"‘불이 꺼지면 문을 열어 주렴.’ 옛 자장가에 그런 구절은 없었어요.";
                return;
            }
            combat.emberStage = EmberStage::Ruin;
            dialogueText = L"폐탑 돌 밑에 남은 발자국부터 보세요. 발자국의 끝에서 기다릴게요.";
            break;
        case EmberTalk::Testimony:
            if (choice == 0 && society.playerGoods == 0)
            {
                dialogueText =
                    L"불을 살리려면 물품이 하나 필요해요. 사냥이나 거래로 구해 와도 되고, "
                    L"어둠 속에서 곧장 따라가도 돼요.";
                return;
            }
            combat.emberTorches = choice == 0;
            if (combat.emberTorches)
                --society.playerGoods;
            combat.emberStage = EmberStage::Lair;
            dialogueText =
                combat.emberTorches
                    ? L"횃불에 쓸 물품을 챙겼어요. 동쪽 마을 경계 밖에서 재의 흔적을 찾으세요."
                    : L"동쪽 마을 경계 밖으로 나가 재의 흔적을 따라가세요. 어둠에서는 그라브가 강해요.";
            break;
        case EmberTalk::Return:
            if (choice == 1)
            {
                dialogueText = L"목줄 안에는 흰 문 문양 아래에 두 날짜가 적혀 있어요. "
                               L"한쪽은 묘표의 사망일이고, 다른 쪽은 그 이튿날이에요.";
                return;
            }
            combat.emberStage = EmberStage::Complete;
            society.towns[0].restored = true;
            society.towns[0].relief = (std::max)(society.towns[0].relief, 3);
            dialogueText = L"오늘 밤은 광장의 불을 지킬 수 있어요. "
                           L"서쪽 메마른 방앗간의 게시판에서 두 날짜가 적힌 장부를 찾아보세요.";
            break;
        default:
            return;
        }
        emberTalk = EmberTalk::Done;
        Save();
    }
}
