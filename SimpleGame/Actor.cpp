#include "Actor.h"
#include "SceneGraph.h"

namespace prototype
{
    Actor::Actor() : position(Place(0, 0, 0, 0))
    {
    }

    Actor::Actor(const Actor& other)
        : position(other.position), enabled(other.enabled), visible(other.visible), name(other.name)
    {
    }

    Actor::~Actor() = default;

    ActorId Actor::Id() const
    {
        return id;
    }

    ActorId Actor::Parent() const
    {
        return parent;
    }

    const std::vector<ActorId>& Actor::Children() const
    {
        return children;
    }

    Position Actor::WorldPosition() const
    {
        return scene ? scene->WorldPosition(id) : position;
    }

    void Actor::SetWorldPosition(Position value)
    {
        if (scene)
            scene->SetWorldPosition(id, value);
        else
            position = value;
    }

    UpdatePhase Actor::Phase() const
    {
        return UpdatePhase::Scene;
    }

    void Actor::Update(const ActorUpdateContext&)
    {
    }
}
