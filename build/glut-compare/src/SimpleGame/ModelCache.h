#pragma once

class Renderer;

// Hunting-level model IDs backed by the shared, immutable resource atlas.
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

    bool Initialize(const Renderer& renderer);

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
              bool hideWeapon = false,
              float direction = 0) const;

  private:
    bool m_Loaded = false;
    bool m_Saved = false;
};
