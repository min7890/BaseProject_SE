#include "stdafx.h"
#include "LevelWorld.h"
#include "Profiler.h"
#include <cmath>
#include <queue>

namespace LevelWorld
{
Tile Map::At(int x, int y) const
{
    if (x < 0 || y < 0 || x >= Size || y >= Size)
        return Tile::Rock;
    return m_Tiles[y * Size + x];
}

int Map::Index(Point p) const
{
    int x = static_cast<int>(std::floor(p.x + 0.5f));
    int y = static_cast<int>(std::floor(p.y + 0.5f));
    return x >= 0 && y >= 0 && x < Size && y < Size ? y * Size + x : -1;
}

Point Map::Position(int index) const
{
    Point p;
    p.x = static_cast<float>(index % Size);
    p.y = static_cast<float>(index / Size);
    return p;
}

bool Map::Walkable(Point p) const
{
    static const std::string metric = "collision_walkable_tests";
    Profiler::Get().Count(metric);
    // A small collision footprint leaves clearance on every one-cell corridor.
    for (float dx : {-0.20f, 0.20f})
        for (float dy : {-0.20f, 0.20f})
        {
            Tile tile = At(static_cast<int>(std::floor(p.x + dx + 0.5f)),
                           static_cast<int>(std::floor(p.y + dy + 0.5f)));
            if (tile == Tile::Water || tile == Tile::Rock)
                return false;
        }
    return true;
}

std::vector<int> Map::Distances(Point target) const
{
    PROFILE_SCOPE("pathfinding.bfs");
    Profiler::Get().Count("pathfinding_requests");
    unsigned visited = 0;
    std::vector<int> result(Size * Size, -1);
    int start = Index(target);
    if (start < 0 || !Walkable(Position(start)))
        return result;

    std::queue<int> queue;
    queue.push(start);
    result[start] = 0;
    while (!queue.empty())
    {
        int current = queue.front();
        queue.pop();
        ++visited;
        int x = current % Size, y = current / Size;
        const int dx[] = {1, -1, 0, 0};
        const int dy[] = {0, 0, 1, -1};
        for (int i = 0; i < 4; ++i)
        {
            int nx = x + dx[i], ny = y + dy[i];
            if ((At(nx, ny) == Tile::Water || At(nx, ny) == Tile::Rock))
                continue;
            int next = ny * Size + nx;
            if (result[next] < 0)
            {
                result[next] = result[current] + 1;
                queue.push(next);
            }
        }
    }
    Profiler::Get().Count("pathfinding_visited_cells", visited);
    return result;
}

void Map::Generate(unsigned int seed)
{
    PROFILE_SCOPE("world.generate");
    m_Seed = seed;
    std::mt19937 random(seed);
    m_Tiles.fill(Tile::Ground);
    for (int i = 0; i < Size; ++i)
    {
        m_Tiles[i] = m_Tiles[(Size - 1) * Size + i] = Tile::Rock;
        m_Tiles[i * Size] = m_Tiles[i * Size + Size - 1] = Tile::Rock;
    }

    Point camp;
    camp.x = camp.y = static_cast<float>(Center);
    // Reject any obstacle that splits the walkable land. Camp and main paths stay open.
    for (int attempt = 0; attempt < 700; ++attempt)
    {
        int x = 1 + random() % (Size - 2);
        int y = 1 + random() % (Size - 2);
        if ((std::hypot(float(x - Center), float(y - Center)) <= 7.0f) || x == Center ||
            y == Center)
            continue;
        int index = y * Size + x;
        if (m_Tiles[index] != Tile::Ground)
            continue;
        unsigned roll = random() % 100;
        m_Tiles[index] = roll < 75 ? Tile::Tree : (roll < 94 ? Tile::Water : Tile::Rock);
        auto distances = Distances(camp);
        bool connected = true;
        for (int i = 0; i < Size * Size; ++i)
            if (Walkable(Position(i)) && distances[i] < 0)
                connected = false;
        if (!connected)
            m_Tiles[index] = Tile::Ground;
    }

    m_Open.clear();
    for (int i = 0; i < Size * Size; ++i)
        if (Walkable(Position(i)))
            m_Open.push_back(i);
    Profiler::Get().Gauge("map_open_cells", double(m_Open.size()));
}

void Stats::Recalculate()
{
    maxHealth = 100 + (level - 1) * 15;
    attack = 14 + (level - 1) * 3;
    defense = 2 + (level - 1);
}

int Stats::GainExperience(int amount)
{
    int previous = level;
    experience += amount;
    while (experience >= RequiredExperience() && level < 50)
    {
        experience -= RequiredExperience();
        ++level;
    }
    if (level == 50)
        experience = 0;
    Recalculate();
    return level - previous;
}
} // namespace LevelWorld
