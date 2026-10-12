#include "PrototypeWorld.h"
#include "CitizenActor.h"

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
                    const auto local = Place(0, 0, x + .5f, y + .5f);
                    const auto hash = WorldHash(cx * ChunkSize + x, cy * ChunkSize + y);
                    auto& ground = scenery(chunk.Id(), SceneryKind::Ground, local);
                    ground.tone = tile.tone;
                    ground.road = x == 3 || x == 4 || y == 3 || y == 4;
                    ground.variation = hash;
                    if (tile.prop != Prop::None)
                    {
                        auto kind = tile.prop == Prop::Tree    ? SceneryKind::Tree
                                    : tile.prop == Prop::Rock  ? SceneryKind::Rock
                                    : tile.prop == Prop::House ? SceneryKind::House
                                                               : SceneryKind::Ruin;
                        scenery(chunk.Id(), kind, local).variation = hash;
                    }
                }
            if (entry.second.refuge)
                scenery(chunk.Id(), SceneryKind::Fire, Place(0, 0, 4.5f, 4.5f));
            if (SettlementWorld::TownAt(Place(cx, cy, 0, 0)) >= 0)
            {
                scenery(chunk.Id(), SceneryKind::Market, Place(0, 0, 2.5f, 4.5f));
                scenery(chunk.Id(), SceneryKind::Shrine, Place(0, 0, 4.5f, 2.5f));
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
                Distance(echoes[it->first].birth, Player().WorldPosition()) > 40)
            {
                Scene().Destroy(it->second);
                it = echoActors.erase(it);
            }
            else
                ++it;
        }
        for (std::size_t i = 0; i < echoes.size(); ++i)
        {
            if (Distance(echoes[i].birth, Player().WorldPosition()) > 40)
                continue;
            auto it = echoActors.find(i);
            if (it == echoActors.end())
            {
                auto& group = Scene().Create<Actor>(0);
                group.name = "Heir";
                const ActorId root = group.Id();
                echoActors.emplace(i, root);
                scenery(root, SceneryKind::Grave, echoes[i].birth).record = i;
                // The heir itself is a durable CitizenActor at its own settlement, not a ghost here.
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
                 actor.kind != SceneryKind::Ruin && actor.kind != SceneryKind::House) ||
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
        return society.citizens.empty() ? Place(0, 0, 5.2f, 4.5f) : society.citizens[0].position;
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
