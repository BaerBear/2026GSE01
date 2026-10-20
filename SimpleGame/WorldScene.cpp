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
            const int town = SettlementWorld::TownAt(Place(cx, cy, 0, 0));
            auto& chunk = Scene().Create<Actor>(0);
            chunk.name = "Chunk";
            chunk.position = Place(cx, cy, 0, 0);
            chunkActors.emplace(entry.first, chunk.Id());
            for (int y = 0; y < ChunkSize; ++y)
                for (int x = 0; x < ChunkSize; ++x)
                {
                    const auto& tile = entry.second.tiles[y * ChunkSize + x];
                    const auto local = Place(0, 0, x + .5f, y + .5f);
                    const auto hash = WorldHash(cx * ChunkSize + x, cy * ChunkSize + y);
                    auto& ground = scenery(chunk.Id(), SceneryKind::Ground, local);
                    ground.tone = tile.tone;
                    ground.town = town;
                    ground.surface = tile.surface;
                    ground.boundary = tile.boundary;
                    const bool road =
                        x == RoadLower || x == RoadUpper || y == RoadLower || y == RoadUpper;
                    const bool plaza = town >= 0 && x >= RoadUpper - 3 && x <= RoadUpper + 2 &&
                                       y >= RoadUpper - 3 && y <= RoadUpper + 2;
                    const bool jetty = town == 6 && x == 4 && (y == 9 || y == 10);
                    ground.road = road || plaza || jetty;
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
            if (SettlementWorld::TownAt(Place(cx, cy, 0, 0)) >= 0)
            {
                auto market = SettlementWorld::Market(town);
                market.cx = market.cy = 0;
                auto shrine = SettlementWorld::Shrine(town);
                shrine.cx = shrine.cy = 0;
                scenery(chunk.Id(), SceneryKind::Market, market).town = town;
                scenery(chunk.Id(), SceneryKind::Shrine, shrine).town = town;
                const Position entrances[] = {
                    Place(0, 0, RoadUpper, .5f), Place(0, 0, RoadUpper, ChunkSize - .5f),
                    Place(0, 0, .5f, RoadUpper), Place(0, 0, ChunkSize - .5f, RoadUpper)};
                for (int side = 0; side < 4; ++side)
                {
                    auto& gate = scenery(chunk.Id(), SceneryKind::Gate, entrances[side]);
                    gate.town = town;
                    gate.record = side;
                }
                for (int detail = 0; detail < 3; ++detail)
                {
                    auto location = Place(0, 0, 2.5f + detail * 2, 11.5f);
                    if (town == 6 && detail == 0)
                        location = Place(0, 0, 3.5f, 5.5f);
                    if (town == 6 && detail == 1)
                        location = Place(0, 0, 4.5f, 9.5f);
                    auto& prop = scenery(chunk.Id(), SceneryKind::TownDetail, location);
                    prop.town = town;
                    prop.record = detail;
                }
            }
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
