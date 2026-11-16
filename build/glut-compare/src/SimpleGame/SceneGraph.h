#pragma once

#include "Actor.h"
#include <type_traits>
#include <utility>
#include <unordered_map>

class SceneGraph
{
  public:
    SceneGraph();
    ~SceneGraph();
    SceneGraph(const SceneGraph&) = delete;
    SceneGraph& operator=(const SceneGraph&) = delete;
    Actor& Root();
    const Actor& Root() const;

    template <typename T = Actor, typename... Args> T& Create(Actor& parent, Args&&... args)
    {
        static_assert(std::is_base_of<Actor, T>::value, "Scene nodes must derive from Actor");
        std::unique_ptr<T> actor(new T(std::forward<Args>(args)...));
        T& result = *actor;
        Attach(parent, std::move(actor));
        return result;
    }

    Actor* Find(Actor::Id id);
    const Actor* Find(Actor::Id id) const;
    bool Reparent(Actor::Id actor, Actor::Id parent, bool keepWorldPosition = true);
    void Destroy(Actor::Id id);
    std::uint64_t RemovalRevision() const;
    void Clear();
    void Update(float deltaTime);
    // Update one actor group without ticking the scene root or unrelated actors.
    void UpdateSubtree(Actor::Id root, float deltaTime);
    void Render(Renderer& renderer, ActorLayer first, ActorLayer last);

  private:
    struct RenderEntry
    {
        Actor* actor;
        ActorLayer layer;
        float depth;
    };

    void PrunePending();
    std::uint64_t m_PrunedRevision = 0;
    std::vector<Actor*> m_UpdateScratch;
    std::vector<Actor*> m_CollectScratch;
    std::vector<RenderEntry> m_RenderScratch;
    void Attach(Actor& parent, std::unique_ptr<Actor> actor);
    void Collect(Actor& actor, std::vector<Actor*>& output);
    void Prune(Actor& parent);
    void Forget(Actor& actor);
    Actor m_Root;
    std::unordered_map<Actor::Id, Actor*> m_Index;
    Actor::Id m_NextId = 1;
    std::uint64_t m_RemovalRevision = 0;
    bool m_Traversing = false;
};
