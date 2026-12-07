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
        // Match the rendered perimeter and livestock pen, including the road gates.
        for (int village = 0; village < WorldLayout::VillageCount; ++village)
        {
            const Vec2 center = WorldLayout::Center(village);
            const float x = point.x - center.x;
            const float y = point.y - center.y;
            const float ax = std::fabs(x);
            const float ay = std::fabs(y);
            if ((std::fabs(ax - 17) < 0.35f && y > -17.35f && y < 17.35f &&
                 (y < -3.35f || y > 2.65f)) ||
                (std::fabs(ay - 17) < 0.35f && x > -17.35f && x < 17.35f &&
                 (x < -3.35f || x > 2.65f)))
                return false;
            if (((std::fabs(y - 13) < 0.35f || std::fabs(y - 16) < 0.35f) &&
                 x > 2.65f && x < 9.35f) ||
                ((std::fabs(x - 3) < 0.35f || std::fabs(x - 9) < 0.35f) &&
                 y > 12.65f && y < 16.35f))
                return false;
        }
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
