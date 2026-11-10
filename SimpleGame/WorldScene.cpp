#include "PrototypeWorld.h"
#include "CitizenActor.h"
#include "EchoActor.h"

namespace prototype
{
    void PrototypeWorld::SyncScene()
    {
        auto scenery = [this](ActorId parent, SceneryKind kind, Position position) -> SceneryActor&
        {
            auto& actor = Scene().Create<SceneryActor>(parent);
            actor.kind = kind;
            actor.position = position;
            return actor;
        };
        // Chunk actors are persistent between stream calls, not rebuilt every frame.
        for (auto it = chunkActors.begin(); it != chunkActors.end();)
        {
            if (!chunks.count(it->first))
            {
                Scene().Destroy(it->second);
                it = chunkActors.erase(it);
            }
            else
                ++it;
        }
        for (const auto& entry : chunks)
        {
            auto existing = chunkActors.find(entry.first);
            if (existing != chunkActors.end())
            {
                if (Scene().Find(existing->second))
                    continue;
                chunkActors.erase(existing);
            }
            const auto cx = entry.first.first, cy = entry.first.second;
            auto& chunk = Scene().Create<Actor>(0);
            chunk.name = "Chunk";
            chunk.position = Place(cx, cy, 0, 0);
            chunkActors.emplace(entry.first, chunk.Id());
            for (int y = 0; y < ChunkSize; ++y)
                for (int x = 0; x < ChunkSize; ++x)
                {
                    const auto& tile = entry.second.tiles[y * ChunkSize + x];
                    const int town = tile.town;
                    const auto local = Place(0, 0, x + .5f, y + .5f);
                    const auto hash = WorldHash(cx * ChunkSize + x, cy * ChunkSize + y);
                    auto& ground = scenery(chunk.Id(), SceneryKind::Ground, local);
                    ground.tone = tile.tone;
                    ground.town = town;
                    ground.surface = tile.surface;
                    ground.cover = tile.cover;
                    ground.boundary = tile.boundary;
                    const bool plaza = town >= 0 && Distance(Place(cx, cy, x + .5f, y + .5f),
                                                             SettlementWorld::Center(town)) < 4;
                    ground.road = tile.road || plaza;
                    ground.variation = hash;
                    if (tile.prop != Prop::None)
                    {
                        auto kind = tile.prop == Prop::Tree           ? SceneryKind::Tree
                                    : tile.prop == Prop::Rock         ? SceneryKind::Rock
                                    : tile.prop == Prop::House        ? SceneryKind::House
                                    : tile.prop == Prop::Fence        ? SceneryKind::Fence
                                    : tile.prop == Prop::TownLandmark ? SceneryKind::TownLandmark
                                    : tile.prop == Prop::Water        ? SceneryKind::Water
                                                                      : SceneryKind::Ruin;
                        auto& prop = scenery(chunk.Id(), kind, local);
                        prop.variation = hash;
                        prop.town = town;
                    }
                }
            if (entry.second.refuge)
                scenery(chunk.Id(), SceneryKind::Fire, Place(0, 0, TownCenter, TownCenter));
            const int wayside = entry.second.waysideTile;
            if (wayside >= 0)
            {
                auto local = Place(0, 0, wayside % ChunkSize + .5f, wayside / ChunkSize + .5f);
                if (entry.second.waysideCamp)
                {
                    scenery(chunk.Id(), SceneryKind::Fire, local);
                    local.x += .35f;
                    local.y -= .25f;
                    scenery(chunk.Id(), SceneryKind::WaysideSupplies, local);
                }
                else
                    scenery(chunk.Id(), SceneryKind::WaysideRuin, local);
            }
            for (int town = 0; town < SettlementWorld::TownCount; ++town)
            {
                const auto center = SettlementWorld::Center(town);
                if (center.cx != cx || center.cy != cy)
                    continue;
                auto relative = [cx, cy](Position p)
                {
                    p.cx -= cx;
                    p.cy -= cy;
                    return p;
                };
                auto market = SettlementWorld::Market(town);
                auto shrine = SettlementWorld::Shrine(town);
                scenery(chunk.Id(), SceneryKind::Market, relative(market)).town = town;
                scenery(chunk.Id(), SceneryKind::Shrine, relative(shrine)).town = town;
                scenery(chunk.Id(), SceneryKind::Fire, relative(center)).town = town;
                for (int detail = 0; detail < 3; ++detail)
                {
                    auto location = center;
                    location.x += -6 + detail * 2;
                    location.y += 3;
                    if (town == 6 && detail == 0)
                    {
                        location = center;
                        location.x -= 5;
                        location.y -= 3;
                    }
                    if (town == 6 && detail == 1)
                    {
                        location = center;
                        location.x -= 4;
                        location.y += 1;
                    }
                    auto& prop = scenery(chunk.Id(), SceneryKind::TownDetail, relative(location));
                    prop.town = town;
                    prop.record = detail;
                }
            }
        }
        // Personal homes persist independently of their owner or the chunk stream.
        for (auto it = homeActors.begin(); it != homeActors.end();)
        {
            const auto& home = society.homes[it->first];
            const auto location = SettlementWorld::LotPosition(home.town, home.lot);
            if (!chunks.count({location.cx, location.cy}) || !Scene().Find(it->second))
            {
                Scene().Destroy(it->second);
                it = homeActors.erase(it);
            }
            else
                ++it;
        }
        for (std::size_t i = 0; i < society.homes.size(); ++i)
        {
            const auto& home = society.homes[i];
            const auto location = SettlementWorld::LotPosition(home.town, home.lot);
            if (homeActors.count(i) || !chunks.count({location.cx, location.cy}))
                continue;
            auto& house = scenery(0, SceneryKind::House, location);
            house.town = home.town;
            house.record = i;
            house.name = "PersonalHome";
            house.variation = WorldHash(location.cx * ChunkSize + int(location.x),
                                        location.cy * ChunkSize + int(location.y));
            homeActors.emplace(i, house.Id());
        }
        if (!guideActor)
        {
            guideActor = Scene().Create<Actor>(0).Id(); // Landmark root, not a duplicate NPC.
            scenery(0, SceneryKind::Altar, LevelOne::Altar());
            scenery(0, SceneryKind::Camp, LevelOne::Camp());
            for (int site = 0; site < 3; ++site)
                scenery(guideActor, SceneryKind::HuntingGround, SettlementWorld::HuntingSite(site))
                    .record = site;
        }
        for (auto it = echoActors.begin(); it != echoActors.end();)
        {
            if (!Scene().Find(it->second) || it->first >= echoes.size() ||
                Distance(echoes[it->first].birth, Player().WorldPosition()) >
                    ChunkSize * ChunkRadius)
            {
                Scene().Destroy(it->second);
                it = echoActors.erase(it);
            }
            else
                ++it;
        }
        for (std::size_t i = 0; i < echoes.size(); ++i)
        {
            if (Distance(echoes[i].birth, Player().WorldPosition()) > ChunkSize * ChunkRadius)
                continue;
            auto it = echoActors.find(i);
            if (it == echoActors.end())
            {
                auto& group = Scene().Create<Actor>(0);
                group.name = "GraveRemnant";
                const ActorId root = group.Id();
                echoActors.emplace(i, root);
                scenery(root, SceneryKind::Grave, echoes[i].birth).record = i;
                auto& soul = Scene().Create<EchoActor>(root);
                soul.name = "Soul";
                soul.position = echoes[i].birth;
                soul.record = i;
                // Visual remnant only: the independent heir still lives at its own settlement.
            }
        }
        Scene().FlushDestroyed();
    }

    void PrototypeWorld::RefreshCollision()
    {
        collision.clear();
        for (const auto& chunk : chunks)
            collision.emplace(chunk.first, std::array<bool, ChunkSize * ChunkSize>{});
        for (const auto& entry : Scene().OfType(std::type_index(typeid(SceneryActor))))
        {
            const auto& actor = static_cast<const SceneryActor&>(*entry.second);
            if ((actor.kind != SceneryKind::Tree && actor.kind != SceneryKind::Rock &&
                 actor.kind != SceneryKind::Ruin && actor.kind != SceneryKind::House &&
                 actor.kind != SceneryKind::Fence && actor.kind != SceneryKind::TownLandmark &&
                 actor.kind != SceneryKind::Water) ||
                !Scene().Enabled(actor.Id()))
                continue;
            const auto position = actor.WorldPosition();
            auto chunk = collision.find({position.cx, position.cy});
            if (chunk != collision.end())
                chunk->second[int(position.y) * ChunkSize + int(position.x)] = true;
        }
    }

    Position PrototypeWorld::GuidePosition() const
    {
        return society.citizens.empty() ? SettlementWorld::Center(0) : society.citizens[0].position;
    }

    Position PrototypeWorld::EchoPosition(std::size_t index) const
    {
        for (const auto& citizen : society.citizens)
            if (citizen.heir == int(index))
                return citizen.position;
        const auto entry = echoActors.find(index);
        if (entry != echoActors.end())
        {
            const auto root = Scene().Find(entry->second);
            if (root)
                for (auto id : root->Children())
                {
                    const auto actor = dynamic_cast<const SceneryActor*>(Scene().Find(id));
                    if (actor && actor->kind == SceneryKind::Echo)
                        return actor->WorldPosition();
                }
        }
        return echoes[index].birth;
    }
}
