#pragma once

#include "Actor.h"
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
#include <typeindex>
#include <utility>

namespace prototype
{
    // Sole owner of actors. IDs remain valid until recursive removal; never recycled.
    class SceneGraph
    {
    public:
        using Index = std::map<ActorId, Actor*>;

        std::size_t Size() const
        {
            return actors.size();
        }

        SceneGraph() = default;
        SceneGraph(const SceneGraph&) = delete;
        SceneGraph& operator=(const SceneGraph&) = delete;
        SceneGraph(SceneGraph&&) = delete;
        SceneGraph& operator=(SceneGraph&&) = delete;

        template <class T, class... Args> T& Create(ActorId parent, Args&&... args)
        {
            if (parent && !Find(parent))
                throw std::invalid_argument("Unknown actor parent");
            std::unique_ptr<T> value(new T(std::forward<Args>(args)...));
            T& actor = *value;
            actor.scene = this;
            actor.id = nextId++;
            actor.parent = parent;
            actors.emplace(actor.id, std::move(value));
            types[std::type_index(typeid(T))].emplace(actor.id, &actor);
            if (parent)
                Find(parent)->children.push_back(actor.id);
            else
                roots.push_back(actor.id);
            return actor;
        }

        Actor* Find(ActorId id);
        const Actor* Find(ActorId id) const;
        Position WorldPosition(ActorId id) const;
        void SetWorldPosition(ActorId id, Position position);
        bool Reparent(ActorId id, ActorId parent, bool keepWorldPosition = true);
        bool Enabled(ActorId id) const;
        bool Visible(ActorId id) const;
        void Destroy(ActorId id);
        void FlushDestroyed();
        void Update(const ActorUpdateContext& context);
        // Rendering traversal is read-only; perform structural edits during Update instead.
        void VisitVisible(const std::function<void(const Actor&, const Position&)>& visitor) const;
        const Index& OfType(std::type_index type) const;

    private:
        ActorId nextId = 1;
        std::map<ActorId, std::unique_ptr<Actor>> actors;
        std::map<std::type_index, Index> types;
        std::vector<ActorId> roots;
        std::vector<ActorId> pending;
        unsigned traversalDepth = 0;
        void Remove(ActorId id);
    };

    // Typed non-owning view; creation and removal always go through the graph.
    // The shared graph handle also keeps staged save loading safely movable.
    template <class T> class ActorCollection
    {
    public:
        explicit ActorCollection(std::shared_ptr<SceneGraph> scene) : graph(std::move(scene))
        {
        }

        class Iterator
        {
        public:
            explicit Iterator(SceneGraph::Index::const_iterator value) : it(value)
            {
            }

            T& operator*() const
            {
                return *static_cast<T*>(it->second);
            }

            T* operator->() const
            {
                return static_cast<T*>(it->second);
            }

            Iterator& operator++()
            {
                ++it;
                return *this;
            }

            bool operator!=(const Iterator& other) const
            {
                return it != other.it;
            }

        private:
            SceneGraph::Index::const_iterator it;
        };

        Iterator begin() const
        {
            return Iterator(Items().begin());
        }

        Iterator end() const
        {
            return Iterator(Items().end());
        }

        std::size_t size() const
        {
            return Items().size();
        }

        bool empty() const
        {
            return Items().empty();
        }

        T& operator[](std::size_t index) const
        {
            if (index >= size())
                throw std::out_of_range("Actor index");
            auto it = begin();
            while (index--)
                ++it;
            return *it;
        }

        template <class Predicate> void RemoveIf(Predicate predicate)
        {
            std::vector<ActorId> removed;
            for (const auto& actor : *this)
                if (predicate(actor))
                    removed.push_back(actor.Id());
            for (auto id : removed)
                graph->Destroy(id);
            graph->FlushDestroyed();
        }

        void clear()
        {
            RemoveIf(
                [](const T&)
                {
                    return true;
                });
        }

    private:
        const SceneGraph::Index& Items() const
        {
            return graph->OfType(std::type_index(typeid(T)));
        }

        std::shared_ptr<SceneGraph> graph;
    };
}
