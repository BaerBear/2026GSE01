#include "PrototypeWorld.h"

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
                        auto kind = tile.prop == Prop::Tree   ? SceneryKind::Tree
                                    : tile.prop == Prop::Rock ? SceneryKind::Rock
                                                              : SceneryKind::Ruin;
                        scenery(chunk.Id(), kind, local).variation = hash;
                    }
                }
            if (entry.second.refuge)
                scenery(chunk.Id(), SceneryKind::Fire, Place(0, 0, 4.5f, 4.5f));
        }
        if (!guideActor)
        {
            guideActor = scenery(0, SceneryKind::Guide, GuidePosition()).Id();
            scenery(0, SceneryKind::Altar, LevelOne::Altar());
            scenery(0, SceneryKind::Camp, LevelOne::Camp());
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
            ActorId root;
            if (it == echoActors.end())
            {
                auto& group = Scene().Create<Actor>(0);
                group.name = "Heir";
                root = group.Id();
                echoActors.emplace(i, root);
                scenery(root, SceneryKind::Grave, echoes[i].birth).record = i;
                scenery(root, SceneryKind::Echo, EchoWanderPosition(i)).record = i;
            }
            else
                root = it->second;
            for (auto id : Scene().Find(root)->Children())
            {
                auto* actor = dynamic_cast<SceneryActor*>(Scene().Find(id));
                if (actor && actor->kind == SceneryKind::Echo && Scene().Enabled(id))
                    actor->position = EchoWanderPosition(i);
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
                 actor.kind != SceneryKind::Ruin) ||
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
        const auto actor = Scene().Find(guideActor);
        return actor ? actor->WorldPosition() : Place(0, 0, 5.2f, 4.5f);
    }

    Position PrototypeWorld::EchoPosition(std::size_t index) const
    {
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
