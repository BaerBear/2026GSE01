#include "SceneGraph.h"

namespace prototype
{
    namespace
    {
        Position Add(Position a, const Position& b)
        {
            a.cx += b.cx;
            a.cy += b.cy;
            a.x += b.x;
            a.y += b.y;
            a.Normalize();
            return a;
        }

        Position Subtract(Position a, const Position& b)
        {
            a.cx -= b.cx;
            a.cy -= b.cy;
            a.x -= b.x;
            a.y -= b.y;
            a.Normalize();
            return a;
        }
    }

    Actor* SceneGraph::Find(ActorId id)
    {
        auto it = actors.find(id);
        return it == actors.end() ? nullptr : it->second.get();
    }

    const Actor* SceneGraph::Find(ActorId id) const
    {
        auto it = actors.find(id);
        return it == actors.end() ? nullptr : it->second.get();
    }

    Position SceneGraph::WorldPosition(ActorId id) const
    {
        Position result = Place(0, 0, 0, 0);
        for (auto actor = Find(id); actor; actor = Find(actor->Parent()))
            result = Add(result, actor->position);
        return result;
    }

    void SceneGraph::SetWorldPosition(ActorId id, Position position)
    {
        if (auto actor = Find(id))
            actor->position = Subtract(position, WorldPosition(actor->Parent()));
    }

    bool SceneGraph::Reparent(ActorId id, ActorId parent, bool keepWorldPosition)
    {
        auto actor = Find(id);
        if (!actor || (parent && !Find(parent)))
            return false;
        for (auto ancestor = Find(parent); ancestor; ancestor = Find(ancestor->Parent()))
            if (ancestor->Id() == id)
                return false;
        auto position = WorldPosition(id);
        auto& siblings = actor->parent ? Find(actor->parent)->children : roots;
        siblings.erase(std::remove(siblings.begin(), siblings.end(), id), siblings.end());
        actor->parent = parent;
        (parent ? Find(parent)->children : roots).push_back(id);
        if (keepWorldPosition)
            SetWorldPosition(id, position);
        return true;
    }

    bool SceneGraph::Enabled(ActorId id) const
    {
        if (!Find(id))
            return false;
        for (auto actor = Find(id); actor; actor = Find(actor->Parent()))
            if (!actor->enabled)
                return false;
        return true;
    }

    bool SceneGraph::Visible(ActorId id) const
    {
        if (!Enabled(id))
            return false;
        for (auto actor = Find(id); actor; actor = Find(actor->Parent()))
            if (!actor->visible)
                return false;
        return true;
    }

    void SceneGraph::Destroy(ActorId id)
    {
        if (auto actor = Find(id))
        {
            actor->enabled = false;
            pending.push_back(id);
        }
    }

    void SceneGraph::Remove(ActorId id)
    {
        auto actor = Find(id);
        if (!actor)
            return;
        const auto children = actor->children;
        for (auto child : children)
            Remove(child);
        auto& siblings = actor->parent ? Find(actor->parent)->children : roots;
        siblings.erase(std::remove(siblings.begin(), siblings.end(), id), siblings.end());
        types[std::type_index(typeid(*actor))].erase(id);
        actors.erase(id);
    }

    void SceneGraph::FlushDestroyed()
    {
        if (traversalDepth)
            return;
        const auto removed = std::move(pending);
        pending.clear();
        for (auto id : removed)
            Remove(id);
    }

    void SceneGraph::Update(const ActorUpdateContext& context)
    {
        // Snapshot IDs, not pointers: actors created during callbacks start next frame.
        struct UpdateEntry
        {
            ActorId id;
            UpdatePhase phase;
        };

        std::vector<UpdateEntry> order;
        std::function<void(ActorId)> collect = [&](ActorId id)
        {
            order.push_back({id, Find(id)->Phase()});
            for (auto child : Find(id)->Children())
                collect(child);
        };
        for (auto id : roots)
            collect(id);
        // One polymorphic update loop. Stable phases keep simulation order independent of spawn IDs.
        std::stable_sort(order.begin(),
                         order.end(),
                         [](const UpdateEntry& a, const UpdateEntry& b)
                         {
                             return a.phase < b.phase;
                         });
        ++traversalDepth;
        try
        {
            for (const auto& entry : order)
                if (Enabled(entry.id) &&
                    (context.playerActive || entry.phase == UpdatePhase::Enemy ||
                     entry.phase == UpdatePhase::Ambient || entry.phase == UpdatePhase::Scene))
                    Find(entry.id)->Update(context);
        }
        catch (...)
        {
            --traversalDepth;
            FlushDestroyed();
            throw;
        }
        --traversalDepth;
        FlushDestroyed();
    }

    void SceneGraph::VisitVisible(
        const std::function<void(const Actor&, const Position&)>& visitor) const
    {
        std::function<void(ActorId, Position)> visit = [&](ActorId id, Position parent)
        {
            const auto& actor = *Find(id);
            if (!actor.enabled || !actor.visible)
                return;
            const auto position = Add(parent, actor.position);
            visitor(actor, position);
            for (auto child : actor.Children())
                visit(child, position);
        };
        for (auto id : roots)
            visit(id, Place(0, 0, 0, 0));
    }

    const SceneGraph::Index& SceneGraph::OfType(std::type_index type) const
    {
        static const Index empty;
        auto it = types.find(type);
        return it == types.end() ? empty : it->second;
    }
}
