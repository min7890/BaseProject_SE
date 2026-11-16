#include "stdafx.h"
#include "SceneGraph.h"
#include "Profiler.h"
#include <algorithm>
#include <stdexcept>

SceneGraph::SceneGraph()
{
    m_Root.m_Scene = this;
    m_Root.name = "Root";
    m_Index.emplace(0, &m_Root);
}

SceneGraph::~SceneGraph() = default;

Actor& SceneGraph::Root()
{
    return m_Root;
}

const Actor& SceneGraph::Root() const
{
    return m_Root;
}

void SceneGraph::Attach(Actor& parent, std::unique_ptr<Actor> actor)
{
    if (parent.m_Scene != this || parent.m_Destroyed)
        throw std::invalid_argument("Actor parent must belong to this scene");
    actor->m_Id = m_NextId++;
    actor->m_Parent = &parent;
    actor->m_Scene = this;
    m_Index.emplace(actor->m_Id, actor.get());
    parent.m_Children.push_back(std::move(actor));
}

void SceneGraph::Collect(Actor& actor, std::vector<Actor*>& output)
{
    if (actor.m_Destroyed)
        return;
    output.push_back(&actor);
    for (auto& child : actor.m_Children)
        Collect(*child, output);
}

Actor* SceneGraph::Find(Actor::Id id)
{
    auto found = m_Index.find(id);
    if (found == m_Index.end())
        return nullptr;
    for (Actor* ancestor = found->second; ancestor; ancestor = ancestor->m_Parent)
        if (ancestor->m_Destroyed)
            return nullptr;
    return found->second;
}

const Actor* SceneGraph::Find(Actor::Id id) const
{
    return const_cast<SceneGraph*>(this)->Find(id);
}

bool SceneGraph::Reparent(Actor::Id id, Actor::Id parentId, bool keepWorldPosition)
{
    // Hierarchy changes are applied between traversals; callbacks may create/destroy nodes.
    if (m_Traversing)
        return false;
    Actor* actor = Find(id);
    Actor* parent = Find(parentId);
    if (!actor || !parent || actor == &m_Root)
        return false;
    for (Actor* ancestor = parent; ancestor; ancestor = ancestor->m_Parent)
        if (ancestor == actor)
            return false;
    Vec2 world = actor->GetWorldPosition();
    auto& siblings = actor->m_Parent->m_Children;
    auto found = std::find_if(siblings.begin(),
                              siblings.end(),
                              [actor](const std::unique_ptr<Actor>& candidate)
                              {
                                  return candidate.get() == actor;
                              });
    std::unique_ptr<Actor> owned = std::move(*found);
    siblings.erase(found);
    actor->m_Parent = parent;
    parent->m_Children.push_back(std::move(owned));
    if (keepWorldPosition)
        actor->SetWorldPosition(world);
    return true;
}

void SceneGraph::Destroy(Actor::Id id)
{
    Actor* actor = Find(id);
    if (actor && actor != &m_Root)
    {
        actor->m_Destroyed = true;
        ++m_RemovalRevision;
    }
}

std::uint64_t SceneGraph::RemovalRevision() const
{
    return m_RemovalRevision;
}

void SceneGraph::Prune(Actor& parent)
{
    auto& children = parent.m_Children;
    for (auto& child : children)
        if (child->m_Destroyed)
            Forget(*child);
    children.erase(std::remove_if(children.begin(),
                                  children.end(),
                                  [](const std::unique_ptr<Actor>& actor)
                                  {
                                      return actor->m_Destroyed;
                                  }),
                   children.end());
    for (auto& child : children)
        Prune(*child);
}

void SceneGraph::Forget(Actor& actor)
{
    for (auto& child : actor.m_Children)
        Forget(*child);
    m_Index.erase(actor.m_Id);
}

void SceneGraph::Clear()
{
    ++m_RemovalRevision;
    for (auto& child : m_Root.m_Children)
        child->m_Destroyed = true;
    if (!m_Traversing)
        PrunePending();
}

void SceneGraph::PrunePending()
{
    if (m_PrunedRevision == m_RemovalRevision)
        return;
    PROFILE_SCOPE("scene.prune");
    Prune(m_Root);
    m_PrunedRevision = m_RemovalRevision;
}

void SceneGraph::Update(float deltaTime)
{
    PROFILE_SCOPE("scene.update");
    UpdateSubtree(m_Root.GetId(), deltaTime);
}

void SceneGraph::UpdateSubtree(Actor::Id root, float deltaTime)
{
    PROFILE_SCOPE("scene.update_subtree");
    if (m_Traversing)
        throw std::logic_error("Scene updates cannot be nested");
    Actor* subtree = Find(root);
    if (!subtree)
        return;
    m_UpdateScratch.clear();
    Collect(*subtree, m_UpdateScratch);
    Profiler::Get().Gauge(subtree == &m_Root ? "scene_actor_count" : "scene_subtree_actor_count",
                          double(m_UpdateScratch.size()));
    m_Traversing = true;
    for (Actor* actor : m_UpdateScratch)
    {
        if (!actor->IsActive())
            continue;
        const bool detailed = Profiler::Get().Detailed();
        const std::string metric = detailed ? "actor.update." + actor->name : "";
        ProfileScope detail(metric.c_str(), detailed);
        actor->Update(deltaTime);
    }
    m_Traversing = false;
    PrunePending();
}

void SceneGraph::Render(Renderer& renderer, ActorLayer first, ActorLayer last)
{
    PROFILE_SCOPE("scene.render");
    PrunePending();
    m_CollectScratch.clear();
    m_RenderScratch.clear();
    {
        PROFILE_SCOPE("scene.collect_filter");
        Collect(m_Root, m_CollectScratch);
        for (Actor* actor : m_CollectScratch)
        {
            ActorLayer layer = actor->GetLayer();
            if (layer < first || layer > last || !actor->IsVisible())
                continue;
            if (actor->culling && !actor->culling())
            {
                Profiler::Get().Count("actors_culled");
                continue;
            }
            m_RenderScratch.push_back({actor, layer, actor->GetDepth()});
        }
    }
    Profiler::Get().Count("render_candidates", double(m_RenderScratch.size()));
    {
        PROFILE_SCOPE("scene.sort");
        std::stable_sort(m_RenderScratch.begin(),
                         m_RenderScratch.end(),
                         [](const RenderEntry& a, const RenderEntry& b)
                         {
                             if (a.layer != b.layer)
                                 return a.layer < b.layer;
                             return a.depth < b.depth;
                         });
    }
    m_Traversing = true;
    {
        PROFILE_SCOPE("scene.actor_submit");
        for (const RenderEntry& entry : m_RenderScratch)
        {
            if (!entry.actor->IsVisible())
                continue;
            const bool detailed = Profiler::Get().Detailed();
            const std::string metric = detailed ? "actor.render." + entry.actor->name : "";
            ProfileScope detail(metric.c_str(), detailed);
            entry.actor->Render(renderer);
        }
    }
    m_Traversing = false;
    PrunePending();
}
