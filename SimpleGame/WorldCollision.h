#pragma once

#include "WorldLayout.h"
#include <algorithm>
#include <cmath>
#include <vector>

// Spatial buckets for immutable houses/trees; rebuilding the world replaces this snapshot.
class WorldCollision
{
  public:
    WorldCollision(const std::vector<Vec2>& houses,
                   const std::vector<Vec2>& trees,
                   Vec2 lake,
                   bool lakeActive)
        : m_Lake(lake), m_LakeActive(lakeActive)
    {
        for (Vec2 point : houses)
            Add({point, false});
        for (Vec2 point : trees)
            Add({point, true});
    }

    bool Walkable(Vec2 point) const
    {
        if (point.x < WorldLayout::MinX || point.x > WorldLayout::MaxX ||
            point.y < WorldLayout::MinY || point.y > WorldLayout::MaxY)
            return false;
        const float lakeX = (point.x - m_Lake.x) / 3.5f;
        const float lakeY = (point.y - m_Lake.y) / 2.6f;
        if (m_LakeActive && lakeX * lakeX + lakeY * lakeY < 0.72f)
            return false;
        for (const Blocker& blocker : m_Buckets[BucketY(point.y) * Columns + BucketX(point.x)])
        {
            const float x = point.x - blocker.position.x, y = point.y - blocker.position.y;
            if (blocker.tree ? x * x + y * y < 0.46f * 0.46f
                             : std::fabs(x) < 1.15f && std::fabs(y) < 0.95f)
                return false;
        }
        return true;
    }

  private:
    struct Blocker
    {
        Vec2 position;
        bool tree;
    };

    static constexpr int Columns = (WorldLayout::Width + 3) / 4;
    static constexpr int Rows = (WorldLayout::Height + 3) / 4;

    static int BucketX(float x)
    {
        return (std::max)(0, (std::min)(Columns - 1, int(std::floor((x - WorldLayout::MinX) / 4))));
    }

    static int BucketY(float y)
    {
        return (std::max)(0, (std::min)(Rows - 1, int(std::floor((y - WorldLayout::MinY) / 4))));
    }

    void Add(Blocker blocker)
    {
        const float radius = blocker.tree ? 0.46f : 1.15f;
        for (int y = BucketY(blocker.position.y - radius);
             y <= BucketY(blocker.position.y + radius);
             ++y)
            for (int x = BucketX(blocker.position.x - radius);
                 x <= BucketX(blocker.position.x + radius);
                 ++x)
                m_Buckets[y * Columns + x].push_back(blocker);
    }

    Vec2 m_Lake;
    bool m_LakeActive;
    std::vector<Blocker> m_Buckets[Columns * Rows];
};
