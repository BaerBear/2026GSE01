#include "LootActor.h"
#include "PrototypeWorld.h"
#include <algorithm>
#include <cmath>

namespace prototype
{
    namespace
    {
        float X(const Position& p)
        {
            return float(p.cx * ChunkSize) + p.x;
        }

        float Y(const Position& p)
        {
            return float(p.cy * ChunkSize) + p.y;
        }
    }

    UpdatePhase LootActor::Phase() const
    {
        return UpdatePhase::Loot;
    }

    void LootActor::Update(const ActorUpdateContext& context)
    {
        if (!context.world)
            return;
        auto& world = *context.world;
        auto& fight = world.combat;
        const float dt = context.dt;
        if (world.Player().health <= 0 || !LevelOne::InRegion(world.Player().WorldPosition()))
            return;

        float distance = Distance(world.Player().WorldPosition(), WorldPosition());
        if (kind == DropKind::Healing && world.Player().health >= fight.MaximumHealth())
            return;
        if (distance > fight.PickupRange() ||
            !fight.Visible(world, WorldPosition(), world.Player().WorldPosition()))
            return;
        if (distance > .5f)
        {
            const float step = (std::min)(distance, dt * (fight.magnetTime > 0 ? 14.f : 8.f));
            Position next = WorldPosition();
            fight.Move(world,
                       next,
                       (X(world.Player().WorldPosition()) - X(WorldPosition())) / distance * step,
                       (Y(world.Player().WorldPosition()) - Y(WorldPosition())) / distance * step);
            SetWorldPosition(next);
            distance = Distance(world.Player().WorldPosition(), WorldPosition());
        }
        if (distance > .5f)
            return;
        switch (kind)
        {
        case DropKind::Soul:
            fight.GainExperience(world, value);
            break;
        case DropKind::Weapon:
            fight.weapon = (std::min)(20, fight.weapon + value);
            world.notice =
                L"무기 강화 +" + std::to_wstring(fight.weapon) + L" · 공격력 증가 / 발사 간격 감소";
            break;
        case DropKind::Healing:
            world.Player().health =
                (std::min)(fight.MaximumHealth(), world.Player().health + value);
            break;
        case DropKind::Magnet:
            fight.magnetTime = (std::min)(60.f, fight.magnetTime + value);
            world.notice = L"자석 활성화! 12칸 안의 드랍을 끌어당깁니다.";
            break;
        case DropKind::Relic:
            fight.CollectRelic(world, relic, value);
            break;
        }
        value = 0;
        fight.collected = (std::min)(1000000, fight.collected + 1);
        fight.MarkDirty();
        world.Scene().Destroy(Id());
    }

}
