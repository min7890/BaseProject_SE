#pragma once

#include <array>
#include <vector>

class Renderer;

// Cached primitive composition, including offsets, dimensions, color and animated limbs.
class ModelCache
{
  public:
    enum Kind
    {
        Player,
        Wolf,
        Slime,
        Tree,
        Rock,
        Loot,
        Count
    };

    bool Initialize();

    bool LoadedFromDisk() const
    {
        return m_Loaded;
    }

    bool SavedToDisk() const
    {
        return m_Saved;
    }

    void Draw(Renderer& renderer,
              Kind kind,
              float x,
              float y,
              float phase = 0,
              float scale = 1,
              float opacity = 1,
              bool hideWeapon = false) const;

  private:
    struct Part
    {
        int shape;
        float x, y, width, height;
        float r, g, b, a;
        float swing;
    };

    std::array<std::vector<Part>, Count> m_Models;
    bool m_Loaded = false;
    bool m_Saved = false;
    bool Load();
    bool Save() const;
    void Build();
};
