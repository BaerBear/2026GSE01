#pragma once

#include "WorldPosition.h"
#include "ActorUpdateContext.h"
#include <string>
#include <vector>

namespace prototype
{
    using ActorId = std::uint64_t;
    class SceneGraph;

    // Position is local to the parent. Identity is zero, not the player spawn position.
    class Actor
    {
    public:
        Actor();
        Actor(const Actor& other);
        Actor& operator=(const Actor&) = delete;
        virtual ~Actor();

        Position position;
        bool enabled = true;
        bool visible = true;
        std::string name;

        ActorId Id() const;
        ActorId Parent() const;
        const std::vector<ActorId>& Children() const;
        Position WorldPosition() const;
        void SetWorldPosition(Position value);
        virtual UpdatePhase Phase() const;
        virtual void Update(const ActorUpdateContext& context);

    private:
        friend class SceneGraph;
        ActorId id = 0;
        SceneGraph* scene = nullptr;
        ActorId parent = 0;
        std::vector<ActorId> children;
    };
}
