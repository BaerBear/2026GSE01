#include "PlayerSkills.h"
#include "PrototypeWorld.h"
#include "PerformanceLog.h"
#include <algorithm>
#include <cmath>
#include <istream>
#include <ostream>

namespace prototype
{
    const wchar_t* PlayerSkills::Name(SkillId skill)
    {
        const wchar_t* names[] = {L"대쉬 사격", L"사냥꾼의 표식", L"영혼 파동"};
        return names[int(skill)];
    }

    const wchar_t* PlayerSkills::Description(SkillId skill)
    {
        const wchar_t* descriptions[] = {
            L"대쉬 후 3초 안의 다음 사격을 강화합니다. Space로 자동 발동합니다.",
            L"2키로 가까운 적에게 표식을 남겨 사격 피해를 높입니다.",
            L"3키로 주변 적에게 장비 공격력에 비례하는 파동을 발사합니다."};
        return descriptions[int(skill)];
    }

    const wchar_t* PlayerSkills::DiscoveryHint(SkillId skill)
    {
        const wchar_t* hints[] = {L"모닥불 마을의 자장가 소문 조사 시작",
                                  L"그라브를 막고 모닥불 마을에 보고",
                                  L"서쪽 방앗간 마을의 등록 장부 공개"};
        return hints[int(skill)];
    }

    const wchar_t* PlayerSkills::BranchName(SkillId skill, int branch)
    {
        if (branch < 1 || branch > 2)
            return L"미선택";
        const wchar_t* names[][2] = {{L"추격", L"장막"}, {L"집중", L"연결"}, {L"척력", L"회수"}};
        return names[int(skill)][branch - 1];
    }

    const wchar_t* PlayerSkills::BranchDescription(SkillId skill, int branch)
    {
        const wchar_t* descriptions[][2] = {
            {L"대쉬 사격의 재사용이 빨라지고 대쉬 직후 바로 사격합니다.",
             L"대쉬 시작 시 짧은 무적 시간을 얻습니다."},
            {L"한 대상에게 남기는 표식의 피해 증폭이 커집니다.",
             L"가까이 모인 최대 세 적에게 표식을 나눠 남깁니다."},
            {L"일반·정예 적을 밀어내고 준비 중인 공격을 끊습니다.",
             L"적중한 적 수에 따라 체력을 회복합니다. 한 번에 최대 25 회복합니다."}};
        return descriptions[int(skill)][branch == 2 ? 1 : 0];
    }

    bool PlayerSkills::Known(SkillId skill) const
    {
        return (discovered & (1u << int(skill))) != 0;
    }

    void PlayerSkills::Tick(float dt)
    {
        for (auto& cooldown : cooldowns)
            cooldown = (std::max)(0.f, cooldown - dt);
        dashShotTime = (std::max)(0.f, dashShotTime - dt);
    }

    void PlayerSkills::ResetLife()
    {
        points = 0;
        learned = {};
        cooldowns = {};
        dashShotTime = 0;
    }

    bool PlayerSkills::Train(PrototypeWorld& world, SkillId skill, int branch)
    {
        auto& progress = learned[int(skill)];
        if (!Known(skill))
        {
            world.notice = DiscoveryHint(skill);
            return false;
        }
        if (points <= 0 || progress.rank >= MaxRank)
        {
            world.notice = progress.rank >= MaxRank ? L"최대 단계에 도달한 기술입니다."
                                                    : L"레벨업으로 스킬 포인트를 얻으세요.";
            return false;
        }
        if (progress.rank == 1 && (branch < 1 || branch > 2))
        {
            world.notice = L"좌우 방향키로 강화 분기를 고른 뒤 Enter를 누르세요.";
            return false;
        }
        if (progress.rank == 1)
            progress.branch = branch;
        ++progress.rank;
        --points;
        world.combat.MarkDirty();
        world.notice = std::wstring(Name(skill)) + L" " + std::to_wstring(progress.rank) +
                       L"단계 습득 · 남은 포인트 " + std::to_wstring(points);
        PerformanceLog::Get().Event("skill_trained skill=" + std::to_string(int(skill)) +
                                    " rank=" + std::to_string(progress.rank) +
                                    " branch=" + std::to_string(progress.branch));
        return true;
    }

    void PlayerSkills::OnDash(PrototypeWorld& world)
    {
        const auto& progress = learned[int(SkillId::DashShot)];
        auto& cooldown = cooldowns[int(SkillId::DashShot)];
        if (progress.rank <= 0 || cooldown > 0)
            return;
        dashShotTime = 3;
        cooldown = (5.f - progress.rank * .2f) * (progress.branch == 1 ? .7f : 1.f);
        if (progress.branch == 1)
            world.combat.shotCooldown = 0;
        if (progress.branch == 2)
            world.combat.invulnerable =
                (std::max)(world.combat.invulnerable, .15f + progress.rank * .01f);
        world.combat.MarkDirty();
        PerformanceLog::Get().Event("skill_dash rank=" + std::to_string(progress.rank) +
                                    " branch=" + std::to_string(progress.branch));
    }

    float PlayerSkills::ShotMultiplier() const
    {
        return dashShotTime > 0 ? 1.4f + learned[int(SkillId::DashShot)].rank * .08f : 1.f;
    }

    bool PlayerSkills::Use(PrototypeWorld& world, SkillId skill)
    {
        const auto& progress = learned[int(skill)];
        if (world.dialogueOpen || world.deathEffect > 0 || world.Player().health <= 0 ||
            !world.Scene().Enabled(world.Player().Id()) || progress.rank <= 0 ||
            cooldowns[int(skill)] > 0 || skill == SkillId::DashShot)
            return false;
        const auto origin = world.Player().WorldPosition();
        auto& fight = world.combat;
        if (skill == SkillId::HunterMark)
        {
            const auto target = fight.NearestEnemy(world, fight.AttackRange() + 1);
            if (!target)
                return false;
            const auto center = target->WorldPosition();
            target->markTime = 4.f + progress.rank * .25f;
            target->markMultiplier = 1.2f + progress.rank * .02f + (progress.branch == 1 ? .3f : 0);
            int marked = 1;
            if (progress.branch == 2)
                for (auto& enemy : fight.enemies)
                    if (marked < 3 && enemy.Id() != target->Id() && enemy.health > 0 &&
                        world.Scene().Enabled(enemy.Id()) &&
                        Distance(center, enemy.WorldPosition()) <= 2.5f &&
                        fight.Visible(world, origin, enemy.WorldPosition()))
                    {
                        enemy.markTime = target->markTime;
                        enemy.markMultiplier = target->markMultiplier;
                        ++marked;
                    }
            cooldowns[int(skill)] = 10.f - (progress.rank - 1) * .3f;
        }
        else if (skill == SkillId::SoulWave)
        {
            const float radius = 3.2f + progress.rank * .08f;
            std::array<ActorId, LevelOne::RegularEnemyLimit + 1> victims{};
            std::size_t count = 0;
            for (const auto& enemy : fight.enemies)
                if (enemy.health > 0 && world.Scene().Enabled(enemy.Id()) &&
                    Distance(origin, enemy.WorldPosition()) <= radius &&
                    fight.Visible(world, origin, enemy.WorldPosition()) && count < victims.size())
                    victims[count++] = enemy.Id();
            if (count == 0)
                return false;
            auto& effect = world.Scene().Create<BlastActor>(0);
            effect.SetWorldPosition(origin);
            effect.radius = radius;
            effect.soul = true;
            for (std::size_t i = 0; i < count; ++i)
            {
                auto enemy = static_cast<EnemyActor*>(world.Scene().Find(victims[i]));
                if (!enemy)
                    continue;
                enemy->TakeDamage(world, fight.Damage() * (1.5f + progress.rank * .1f));
                enemy = static_cast<EnemyActor*>(world.Scene().Find(victims[i]));
                if (!enemy || enemy->health <= 0 || progress.branch != 1 || enemy->boss)
                    continue;
                enemy->Interrupt();
                enemy->route.clear();
                enemy->waypoint = 0;
                enemy->repath = 0;
                const auto from = enemy->WorldPosition();
                const float distance = (std::max)(.01f, Distance(origin, from));
                const float dx =
                    (float(from.cx - origin.cx) * ChunkSize + from.x - origin.x) / distance;
                const float dy =
                    (float(from.cy - origin.cy) * ChunkSize + from.y - origin.y) / distance;
                for (int step = 0; step < 15; ++step)
                {
                    auto next = enemy->WorldPosition();
                    next.x += dx * .1f;
                    next.y += dy * .1f;
                    next.Normalize();
                    if (!world.society.CanStand(next))
                        break;
                    enemy->SetWorldPosition(next);
                }
            }
            if (progress.branch == 2)
                world.Player().health =
                    (std::min)(fight.MaximumHealth(),
                               world.Player().health +
                                   (std::min)(25.f, float(count) * (2 + progress.rank)));
            cooldowns[int(skill)] = 12.f - (progress.rank - 1) * .3f;
        }
        fight.MarkDirty();
        PerformanceLog::Get().Event("skill_used skill=" + std::to_string(int(skill)) +
                                    " rank=" + std::to_string(progress.rank) +
                                    " branch=" + std::to_string(progress.branch));
        return true;
    }

    void PlayerSkills::Write(std::ostream& out) const
    {
        out << "PLAYER_SKILLS_1 " << discovered << ' ' << points;
        for (const auto& progress : learned)
            out << ' ' << progress.rank << ' ' << progress.branch;
        for (float cooldown : cooldowns)
            out << ' ' << cooldown;
        out << ' ' << dashShotTime << '\n';
    }

    bool PlayerSkills::Read(std::istream& in, int level)
    {
        std::string tag;
        if (!(in >> tag >> discovered >> points) || tag != "PLAYER_SKILLS_1" || discovered > 7 ||
            points < 0 || points > 29)
            return false;
        int spent = 0;
        for (int i = 0; i < Count; ++i)
        {
            auto& progress = learned[i];
            if (!(in >> progress.rank >> progress.branch) || progress.rank < 0 ||
                progress.rank > MaxRank ||
                (progress.rank < 2 ? progress.branch != 0
                                   : progress.branch < 1 || progress.branch > 2) ||
                (progress.rank > 0 && !Known(static_cast<SkillId>(i))))
                return false;
            spent += progress.rank;
        }
        if (spent + points != level - 1)
            return false;
        for (int i = 0; i < Count; ++i)
            if (!(in >> cooldowns[i]) || !std::isfinite(cooldowns[i]) || cooldowns[i] < 0 ||
                cooldowns[i] > 12 || (learned[i].rank == 0 && cooldowns[i] > 0))
                return false;
        return bool(in >> dashShotTime) && std::isfinite(dashShotTime) && dashShotTime >= 0 &&
               dashShotTime <= 3 && (dashShotTime == 0 || learned[int(SkillId::DashShot)].rank > 0);
    }
}
