#pragma once

#include <string>
#include <cstdint>
#include <chrono>
#include <vector>
#include <map>
#include <array>
#include <Windows.h>
#include "Dependencies\glew.h"

class Renderer
{
  public:
    Renderer(int windowSizeX, int windowSizeY);
    ~Renderer();

    bool IsInitialized() const;

    bool HasResourceAtlas() const
    {
        return m_ResourceTexture != 0;
    }

    void BeginFrame();
    void EndFrame();
    void FinishFrame();
    void Flush();
    void SetOpacity(float opacity);
    float GetOpacity() const;
    void DrawText(float x,
                  float y,
                  const std::wstring& text,
                  float r = 0.94f,
                  float g = 0.91f,
                  float b = 0.78f);
    void BeginStaticCapture(unsigned key);
    void EndStaticCapture();
    void DrawStaticBatch(unsigned key, float x, float y, float time);
    void ClearStaticBatches();
    void SetViewport(int windowSizeX, int windowSizeY);
    void BeginScene(float r, float g, float b, float a);
    void EndScene(float elapsedTime);
    void SetLight(int index, float x, float y, float radius);
    void DrawEffect(float x, float y, float width, float height, int kind, float time);
    void DrawQuad(const float* points, float r, float g, float b, float a);
    bool DrawResource(const std::string& name,
                      float x,
                      float y,
                      float scale = 1,
                      float phase = 0,
                      float direction = 0,
                      float opacity = 1,
                      float rotation = 0);

    void DrawSolidRect(
        float x, float y, float z, float width, float height, float r, float g, float b, float a);
    void DrawDiamond(
        float x, float y, float z, float width, float height, float r, float g, float b, float a);
    void DrawCircle(
        float x, float y, float z, float width, float height, float r, float g, float b, float a);

  private:
    struct ResourceSprite
    {
        float u, v, anchorX, anchorY, meters;
    };

    void LoadResourceAtlas();
    std::map<std::string, std::vector<ResourceSprite>> m_ResourceSprites;
    GLuint m_ResourceTexture = 0;
    int m_ResourceAtlasSize = 0;

    struct Instance
    {
        float corners[8];
        float color[4];
        float uv[4];
        float shape;
    };

    struct StaticBatch
    {
        GLuint vao = 0, buffer = 0;
        GLsizei count = 0;
        float minX = 0, minY = 0, maxX = 0, maxY = 0;
    };

    struct Glyph
    {
        GLuint texture = 0;
        float uv[4] = {};
        int width = 0, height = 0, bearingX = 0, bearingY = 0, advance = 9;
    };

    struct AtlasPage
    {
        GLuint texture = 0;
        int x = 1, y = 1, rowHeight = 0;
    };

    struct GpuSlot
    {
        GLuint queries[6] = {};
        std::uint64_t frame = 0;
        bool pending = false;
    };

    void QueueQuad(const float* points, float r, float g, float b, float a, int shape);
    void QueueRect(
        float x, float y, float w, float h, float r, float g, float b, float a, int shape);
    void ConfigureInstanceVAO(GLuint vao, GLuint buffer);
    void BindBatch(GLuint vao, float offsetX, float offsetY);
    const Glyph& GetGlyph(wchar_t character);
    void PollGPU();
    void Stamp(int index);
    GLuint m_BatchShader = 0, m_BatchVAO = 0, m_BatchBuffer = 0, m_PostVAO = 0;
    GLint m_BatchResolution = -1, m_BatchOffset = -1, m_BatchTime = -1, m_BatchAtlas = -1;
    GLint m_PostScene = -1, m_PostTime = -1, m_PostLights = -1, m_PostResolution = -1;
    std::vector<Instance> m_Queue;
    std::map<unsigned, StaticBatch> m_StaticBatches;
    bool m_Capturing = false;
    unsigned m_CaptureKey = 0;
    float m_Time = 0;
    GLuint m_BatchTexture = 0;
    HDC m_FontDC = nullptr;
    HFONT m_Font = nullptr;
    HGDIOBJ m_PreviousFont = nullptr;
    std::map<wchar_t, Glyph> m_Glyphs;
    std::vector<AtlasPage> m_AtlasPages;
    std::array<GpuSlot, 8> m_GpuSlots;
    int m_ActiveGpu = -1;
    bool m_GpuTimers = false;
    bool m_FrameFinished = true;
    std::uint64_t m_PrimitiveRequests = 0;
    std::uint64_t m_UploadBytes = 0;
    std::uint64_t m_StaticDrawCalls = 0;
    std::uint64_t m_UIStartCalls = 0;
    std::uint64_t m_GlyphRequests = 0;
    void SubmitDrawArrays(GLenum mode, GLint first, GLsizei count);
    std::uint64_t m_FrameNumber = 0;
    std::uint64_t m_ArrayDrawCalls = 0;
    std::chrono::steady_clock::time_point m_FpsWindowStart;
    std::uint64_t m_FpsWindowFrames = 0;
    double m_Fps = 0;
    void Initialize(int windowSizeX, int windowSizeY);
    bool ReadFile(const char* filename, std::string* target);
    bool AddShader(GLuint shaderProgram, const char* shaderText, GLenum shaderType);
    GLuint CompileShaders(const char* filenameVS, const char* filenameFS);
    void CreateVertexBufferObjects();
    void CreateFramebuffer();
    void DestroyFramebuffer();

    bool m_Initialized = false;
    float m_Opacity = 1;
    bool m_FramebufferReady = false;
    unsigned int m_WindowSizeX = 0;
    unsigned int m_WindowSizeY = 0;

    GLuint m_VBORect = 0;
    float m_Lights[16 * 3] = {0};
    GLuint m_PostShader = 0;
    GLuint m_Framebuffer = 0;
    GLuint m_SceneTexture = 0;

    GLint m_PostPositionAttribute = -1;
};
