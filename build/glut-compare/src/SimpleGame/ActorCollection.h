#pragma once
#include "SceneGraph.h"
#include <algorithm>
#include <initializer_list>
#include <stdexcept>

// Non-owning ID view; graph removal cannot leave dangling actor pointers here.
template <typename T> class ActorCollection
{
  public:
    ActorCollection(SceneGraph& scene, const std::string& groupName)
        : m_Scene(scene), m_Group(scene.Create<Actor>(scene.Root()).GetId())
    {
        m_Scene.Find(m_Group)->name = groupName;
    }

    template <typename... Args> T& Emplace(Args&&... args)
    {
        Actor* group = m_Scene.Find(m_Group);
        if (!group)
            throw std::logic_error("Actor collection group was removed");
        T& actor = m_Scene.Create<T>(*group, std::forward<Args>(args)...);
        m_Actors.push_back(actor.GetId());
        return actor;
    }

    void Remove(std::size_t index)
    {
        Refresh();
        Actor::Id id = m_Actors.at(index);
        m_Actors.erase(m_Actors.begin() + index);
        m_Scene.Destroy(id);
    }

    void clear()
    {
        for (Actor::Id id : m_Actors)
            m_Scene.Destroy(id);
        m_Actors.clear();
    }

    std::size_t size() const
    {
        Refresh();
        return m_Actors.size();
    }

    Actor::Id GroupId() const
    {
        return m_Group;
    }

    T& operator[](std::size_t index)
    {
        Refresh();
        return static_cast<T&>(*m_Scene.Find(m_Actors.at(index)));
    }

    const T& operator[](std::size_t index) const
    {
        Refresh();
        return static_cast<const T&>(*m_Scene.Find(m_Actors.at(index)));
    }

    ActorCollection& operator=(std::initializer_list<Vec2> positions)
    {
        clear();
        for (Vec2 position : positions)
            Emplace(position);
        return *this;
    }

    class Iterator
    {
      public:
        Iterator(const ActorCollection& owner, std::size_t index) : m_Owner(owner), m_Index(index)
        {
        }

        const T& operator*() const
        {
            return m_Owner[m_Index];
        }

        Iterator& operator++()
        {
            ++m_Index;
            return *this;
        }

        bool operator!=(const Iterator& other) const
        {
            return m_Index != other.m_Index;
        }

      private:
        const ActorCollection& m_Owner;
        std::size_t m_Index;
    };

    Iterator begin() const
    {
        Refresh();
        return Iterator(*this, 0);
    }

    Iterator end() const
    {
        return Iterator(*this, size());
    }

  private:
    void Refresh() const
    {
        if (m_Revision == m_Scene.RemovalRevision())
            return;
        m_Revision = m_Scene.RemovalRevision();
        m_Actors.erase(std::remove_if(m_Actors.begin(),
                                      m_Actors.end(),
                                      [this](Actor::Id id)
                                      {
                                          return m_Scene.Find(id) == nullptr;
                                      }),
                       m_Actors.end());
    }

    SceneGraph& m_Scene;
    Actor::Id m_Group;
    mutable std::vector<Actor::Id> m_Actors;
    mutable std::uint64_t m_Revision = 0;
};
