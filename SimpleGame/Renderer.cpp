#include "stdafx.h"
#include "Renderer.h"
#include "Profiler.h"
#include <algorithm>
#include <cstddef>
#include <iomanip>

#include <climits>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>

Renderer::Renderer(int windowSizeX, int windowSizeY)
{
    Initialize(windowSizeX, windowSizeY);
}

Renderer::~Renderer()
{
    if (m_ResourceTexture)
        glDeleteTextures(1, &m_ResourceTexture);
    ClearStaticBatches();
    if (m_BatchVAO)
        glDeleteVertexArrays(1, &m_BatchVAO);
    if (m_PostVAO)
        glDeleteVertexArrays(1, &m_PostVAO);
    if (m_BatchBuffer)
        glDeleteBuffers(1, &m_BatchBuffer);
    if (m_BatchShader)
        glDeleteProgram(m_BatchShader);
    for (auto& page : m_AtlasPages)
        glDeleteTextures(1, &page.texture);
    if (m_FontDC && m_PreviousFont)
        SelectObject(m_FontDC, m_PreviousFont);
    if (m_Font)
        DeleteObject(m_Font);
    if (m_FontDC)
        DeleteDC(m_FontDC);
    if (m_GpuTimers)
    {
        unsigned pending = 0;
        for (auto& slot : m_GpuSlots)
        {
            if (slot.pending)
                ++pending;
            glDeleteQueries(6, slot.queries);
        }
        Profiler::Get().Gauge("gpu_pending_at_shutdown", pending);
    }
    DestroyFramebuffer();
    if (m_VBORect != 0)
        glDeleteBuffers(1, &m_VBORect);
    if (m_PostShader != 0)
        glDeleteProgram(m_PostShader);
}

void Renderer::BeginFrame()
{
    PROFILE_SCOPE("render.begin_frame");
    PollGPU();
    if (m_FrameNumber == 0)
        m_FpsWindowStart = std::chrono::steady_clock::now();
    ++m_FrameNumber;
    m_ArrayDrawCalls = m_PrimitiveRequests = m_UploadBytes = 0;
    m_StaticDrawCalls = m_GlyphRequests = 0;
    m_UIStartCalls = 0;
    m_FrameFinished = false;
    m_ActiveGpu = -1;
    if (m_GpuTimers)
    {
        int index = static_cast<int>(m_FrameNumber % m_GpuSlots.size());
        if (!m_GpuSlots[index].pending)
        {
            m_ActiveGpu = index;
            m_GpuSlots[index].frame = m_FrameNumber;
        }
        else
            Profiler::Get().Count("gpu_query_skipped");
    }
}

void Renderer::Stamp(int index)
{
    if (m_ActiveGpu >= 0)
        glQueryCounter(m_GpuSlots[m_ActiveGpu].queries[index], GL_TIMESTAMP);
}

void Renderer::PollGPU()
{
    if (!m_GpuTimers)
        return;
    for (auto& slot : m_GpuSlots)
    {
        if (!slot.pending)
            continue;
        GLint available = GL_FALSE;
        glGetQueryObjectiv(slot.queries[5], GL_QUERY_RESULT_AVAILABLE, &available);
        if (!available)
            continue;
        GLuint64 stamp[6];
        for (int i = 0; i < 6; ++i)
            glGetQueryObjectui64v(slot.queries[i], GL_QUERY_RESULT, &stamp[i]);
        Profiler::Get().GPU(slot.frame,
                            (stamp[1] - stamp[0]) / 1000000.0,
                            (stamp[3] - stamp[2]) / 1000000.0,
                            (stamp[5] - stamp[4]) / 1000000.0);
        slot.pending = false;
    }
}

void Renderer::FinishFrame()
{
    if (m_FrameFinished)
        return;
    Flush();
    Stamp(5);
    Profiler::Get().Count("ui_draw_calls", double(m_ArrayDrawCalls - m_UIStartCalls));
    if (m_ActiveGpu >= 0)
        m_GpuSlots[m_ActiveGpu].pending = true;
    m_FrameFinished = true;
}

void Renderer::EndFrame()
{
    FinishFrame();
    const auto now = std::chrono::steady_clock::now();
    ++m_FpsWindowFrames;
    double elapsed = std::chrono::duration<double>(now - m_FpsWindowStart).count();
    if (elapsed >= 1)
    {
        m_Fps = m_FpsWindowFrames / elapsed;
        m_FpsWindowFrames = 0;
        m_FpsWindowStart = now;
    }
    auto& profiler = Profiler::Get();
    profiler.Count("draw_calls", double(m_ArrayDrawCalls));
    profiler.Count("static_draw_calls", double(m_StaticDrawCalls));
    profiler.Count("primitive_requests", double(m_PrimitiveRequests));
    profiler.Count("glyph_requests", double(m_GlyphRequests));
    profiler.Count("dynamic_upload_bytes", double(m_UploadBytes));
    profiler.Gauge("static_batches", double(m_StaticBatches.size()));
    profiler.Gauge("glyph_cache_entries", double(m_Glyphs.size()));
    profiler.Gauge("atlas_pages", double(m_AtlasPages.size()));
    profiler.Gauge("atlas_gpu_bytes", double(m_AtlasPages.size() * 1024 * 1024));
    profiler.Gauge("postprocess_enabled", m_FramebufferReady ? 1 : 0);
    unsigned pending = 0;
    std::uint64_t staticBytes = 0;
    for (const auto& slot : m_GpuSlots)
        if (slot.pending)
            ++pending;
    for (const auto& entry : m_StaticBatches)
        staticBytes += entry.second.count * sizeof(Instance);
    profiler.Gauge("gpu_pending_queries", pending);
    profiler.Gauge("static_instance_gpu_bytes", double(staticBytes));
    profiler.Gauge("dynamic_queue_capacity_bytes", double(m_Queue.capacity() * sizeof(Instance)));
    profiler.Gauge("framebuffer_gpu_bytes", double(m_WindowSizeX) * m_WindowSizeY * 4);
    if (profiler.Detailed())
    {
        GLenum error = glGetError();
        profiler.Gauge("opengl_error_last", error);
        if (error != GL_NO_ERROR)
            profiler.Count("opengl_errors");
    }
    profiler.Frame(m_FrameNumber, m_Fps, m_WindowSizeX, m_WindowSizeY);
}

void Renderer::SubmitDrawArrays(GLenum mode, GLint first, GLsizei count)
{
    glDrawArrays(mode, first, count);
    ++m_ArrayDrawCalls;
}

void Renderer::Initialize(int windowSizeX, int windowSizeY)
{
    PROFILE_SCOPE("render.initialize");
    if (!GLEW_VERSION_3_3)
    {
        std::cerr << "Renderer requires OpenGL 3.3 or newer." << std::endl;
        return;
    }
    m_WindowSizeX = windowSizeX > 0 ? windowSizeX : 1;
    m_WindowSizeY = windowSizeY > 0 ? windowSizeY : 1;
    glViewport(0, 0, m_WindowSizeX, m_WindowSizeY);

    m_BatchShader = CompileShaders("./Shaders/Batch.vs", "./Shaders/Batch.fs");
    m_PostShader = CompileShaders("./Shaders/PostProcess.vs", "./Shaders/PostProcess.fs");
    CreateVertexBufferObjects();

    if (m_PostShader != 0)
        m_PostPositionAttribute = glGetAttribLocation(m_PostShader, "a_Position");

    glGenVertexArrays(1, &m_BatchVAO);
    glGenBuffers(1, &m_BatchBuffer);
    ConfigureInstanceVAO(m_BatchVAO, m_BatchBuffer);
    glGenVertexArrays(1, &m_PostVAO);
    glBindVertexArray(m_PostVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBORect);
    if (m_PostPositionAttribute >= 0)
    {
        glEnableVertexAttribArray(m_PostPositionAttribute);
        glVertexAttribPointer(
            m_PostPositionAttribute, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);
    }
    glBindVertexArray(0);
    m_BatchResolution = glGetUniformLocation(m_BatchShader, "u_Resolution");
    m_BatchOffset = glGetUniformLocation(m_BatchShader, "u_Offset");
    m_BatchTime = glGetUniformLocation(m_BatchShader, "u_Time");
    m_BatchAtlas = glGetUniformLocation(m_BatchShader, "u_Atlas");
    m_PostScene = glGetUniformLocation(m_PostShader, "u_Scene");
    m_PostTime = glGetUniformLocation(m_PostShader, "u_Time");
    m_PostLights = glGetUniformLocation(m_PostShader, "u_Lights");
    m_PostResolution = glGetUniformLocation(m_PostShader, "u_Resolution");
    m_Queue.reserve(8192);
    m_FontDC = CreateCompatibleDC(nullptr);
    m_Font = CreateFontW(-18,
                         0,
                         0,
                         0,
                         FW_NORMAL,
                         FALSE,
                         FALSE,
                         FALSE,
                         HANGEUL_CHARSET,
                         OUT_TT_PRECIS,
                         CLIP_DEFAULT_PRECIS,
                         ANTIALIASED_QUALITY,
                         FF_DONTCARE | DEFAULT_PITCH,
                         L"맑은 고딕");
    if (m_FontDC && m_Font)
        m_PreviousFont = SelectObject(m_FontDC, m_Font);
    m_GpuTimers = GLEW_VERSION_3_3 || GLEW_ARB_timer_query;
    if (m_GpuTimers)
        for (auto& slot : m_GpuSlots)
            glGenQueries(6, slot.queries);
    const GLubyte* gpu = glGetString(GL_RENDERER);
    const GLubyte* version = glGetString(GL_VERSION);
    Profiler::Get().Metadata(gpu ? reinterpret_cast<const char*>(gpu) : "unknown",
                             version ? reinterpret_cast<const char*>(version) : "unknown",
                             m_GpuTimers);

    CreateFramebuffer();
    m_Initialized = (m_BatchShader != 0 && m_PostShader != 0 && m_BatchVAO != 0 &&
                     m_BatchBuffer != 0 && m_PostVAO != 0 && m_VBORect != 0);
    if (m_Initialized)
    {
        LoadResourceAtlas();
        m_Initialized = HasResourceAtlas();
    }
}

bool Renderer::IsInitialized() const
{
    return m_Initialized;
}

void Renderer::SetViewport(int windowSizeX, int windowSizeY)
{
    PROFILE_SCOPE("render.resize");
    Flush();
    if (m_WindowSizeX == static_cast<unsigned>(windowSizeX) &&
        m_WindowSizeY == static_cast<unsigned>(windowSizeY))
        return;
    m_WindowSizeX = windowSizeX > 0 ? windowSizeX : 1;
    m_WindowSizeY = windowSizeY > 0 ? windowSizeY : 1;
    glViewport(0, 0, m_WindowSizeX, m_WindowSizeY);
    if (m_PostShader != 0)
        CreateFramebuffer();
}

void Renderer::CreateFramebuffer()
{
    PROFILE_SCOPE("render.framebuffer_create");
    DestroyFramebuffer();
    glGenFramebuffers(1, &m_Framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, m_Framebuffer);

    glGenTextures(1, &m_SceneTexture);
    glBindTexture(GL_TEXTURE_2D, m_SceneTexture);
    glTexImage2D(GL_TEXTURE_2D,
                 0,
                 GL_RGBA8,
                 m_WindowSizeX,
                 m_WindowSizeY,
                 0,
                 GL_RGBA,
                 GL_UNSIGNED_BYTE,
                 NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_SceneTexture, 0);

    m_FramebufferReady = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (!m_FramebufferReady)
        std::cerr << "Post-process framebuffer creation failed." << std::endl;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::DestroyFramebuffer()
{
    if (m_SceneTexture != 0)
        glDeleteTextures(1, &m_SceneTexture);
    if (m_Framebuffer != 0)
        glDeleteFramebuffers(1, &m_Framebuffer);
    m_SceneTexture = 0;
    m_Framebuffer = 0;
    m_FramebufferReady = false;
}

void Renderer::BeginScene(float r, float g, float b, float a)
{
    Flush();
    Stamp(0);
    glBindFramebuffer(GL_FRAMEBUFFER, m_FramebufferReady ? m_Framebuffer : 0);
    glViewport(0, 0, m_WindowSizeX, m_WindowSizeY);
    glClearColor(r, g, b, a);
    glClear(GL_COLOR_BUFFER_BIT);
}

void Renderer::EndScene(float elapsedTime)
{
    Flush();
    Stamp(1);
    Profiler::Get().Count("world_draw_calls", double(m_ArrayDrawCalls));
    Stamp(2);
    PROFILE_SCOPE("render.post_submit");
    if (m_FramebufferReady)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, m_WindowSizeX, m_WindowSizeY);
        glDisable(GL_BLEND);
        glUseProgram(m_PostShader);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_SceneTexture);
        glUniform1i(m_PostScene, 0);
        glUniform1f(m_PostTime, elapsedTime);
        glUniform3fv(m_PostLights, 16, m_Lights);
        glUniform2f(m_PostResolution, float(m_WindowSizeX), float(m_WindowSizeY));
        glBindVertexArray(m_PostVAO);
        SubmitDrawArrays(GL_TRIANGLES, 0, 6);
        Profiler::Get().Count("post_draw_calls");
        glBindVertexArray(0);
        glBindTexture(GL_TEXTURE_2D, 0);
        glEnable(GL_BLEND);
    }
    Stamp(3);
    Stamp(4);
    m_UIStartCalls = m_ArrayDrawCalls;
}

void Renderer::CreateVertexBufferObjects()
{
    const float rect[] = {-0.5f,
                          -0.5f,
                          0.0f,
                          -0.5f,
                          0.5f,
                          0.0f,
                          0.5f,
                          0.5f,
                          0.0f,
                          -0.5f,
                          -0.5f,
                          0.0f,
                          0.5f,
                          0.5f,
                          0.0f,
                          0.5f,
                          -0.5f,
                          0.0f};
    glGenBuffers(1, &m_VBORect);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBORect);
    glBufferData(GL_ARRAY_BUFFER, sizeof(rect), rect, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

bool Renderer::AddShader(GLuint shaderProgram, const char* shaderText, GLenum shaderType)
{
    PROFILE_SCOPE("shader.compile");
    GLuint shaderObject = glCreateShader(shaderType);
    if (shaderObject == 0)
        return false;
    const GLchar* source[] = {shaderText};
    const size_t sourceLength = std::strlen(shaderText);
    if (sourceLength > INT_MAX)
    {
        glDeleteShader(shaderObject);
        return false;
    }
    const GLint length[] = {static_cast<GLint>(sourceLength)};
    glShaderSource(shaderObject, 1, source, length);
    glCompileShader(shaderObject);
    GLint success = GL_FALSE;
    glGetShaderiv(shaderObject, GL_COMPILE_STATUS, &success);
    if (success == GL_FALSE)
    {
        GLchar infoLog[1024] = {0};
        glGetShaderInfoLog(shaderObject, sizeof(infoLog), NULL, infoLog);
        std::cerr << "Shader compilation failed: " << infoLog << std::endl;
        glDeleteShader(shaderObject);
        return false;
    }
    glAttachShader(shaderProgram, shaderObject);
    glDeleteShader(shaderObject);
    return true;
}

bool Renderer::ReadFile(const char* filename, std::string* target)
{
    PROFILE_SCOPE("resource.read_shader");
    std::ifstream file(filename);
    if (!file)
    {
        std::cerr << filename << " file loading failed." << std::endl;
        return false;
    }
    std::string line;
    while (std::getline(file, line))
    {
        target->append(line);
        target->append("\n");
    }
    return true;
}

GLuint Renderer::CompileShaders(const char* filenameVS, const char* filenameFS)
{
    PROFILE_SCOPE("shader.load_compile_link");
    std::string vertexSource, fragmentSource;
    if (!ReadFile(filenameVS, &vertexSource) || !ReadFile(filenameFS, &fragmentSource))
        return 0;
    GLuint shaderProgram = glCreateProgram();
    if (shaderProgram == 0)
        return 0;
    if (!AddShader(shaderProgram, vertexSource.c_str(), GL_VERTEX_SHADER) ||
        !AddShader(shaderProgram, fragmentSource.c_str(), GL_FRAGMENT_SHADER))
    {
        glDeleteProgram(shaderProgram);
        return 0;
    }
    glLinkProgram(shaderProgram);
    GLint success = GL_FALSE;
    glGetProgramiv(shaderProgram, GL_LINK_STATUS, &success);
    if (success == GL_FALSE)
    {
        GLchar errorLog[1024] = {0};
        glGetProgramInfoLog(shaderProgram, sizeof(errorLog), NULL, errorLog);
        std::cerr << "Shader linking failed: " << errorLog << std::endl;
        glDeleteProgram(shaderProgram);
        return 0;
    }
    return shaderProgram;
}

void Renderer::ConfigureInstanceVAO(GLuint vao, GLuint buffer)
{
    static_assert(sizeof(Instance) == 17 * sizeof(float), "Instance layout must match Batch.vs");
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    const int components[] = {2, 2, 2, 2, 4, 4, 1};
    const size_t offsets[] = {0, 2, 4, 6, 8, 12, 16};
    for (GLuint i = 0; i < 7; ++i)
    {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i,
                              components[i],
                              GL_FLOAT,
                              GL_FALSE,
                              sizeof(Instance),
                              reinterpret_cast<const void*>(offsets[i] * sizeof(float)));
        glVertexAttribDivisor(i, 1);
    }
    glBindVertexArray(0);
}

void Renderer::BindBatch(GLuint vao, float offsetX, float offsetY)
{
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_ResourceTexture);
    glUseProgram(m_BatchShader);
    glUniform1i(glGetUniformLocation(m_BatchShader, "u_Resources"), 1);
    Profiler::Get().Count("batch_state_submissions");
    glUseProgram(m_BatchShader);
    glUniform2f(m_BatchResolution, float(m_WindowSizeX), float(m_WindowSizeY));
    glUniform2f(m_BatchOffset, offsetX, offsetY);
    glUniform1f(m_BatchTime, m_Time);
    glUniform1i(m_BatchAtlas, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_BatchTexture);
    glBindVertexArray(vao);
}

void Renderer::Flush()
{
    if (m_Capturing || m_Queue.empty() || !m_Initialized)
        return;
    PROFILE_SCOPE("render.batch_flush");
    glBindBuffer(GL_ARRAY_BUFFER, m_BatchBuffer);
    const size_t bytes = m_Queue.size() * sizeof(Instance);
    glBufferData(GL_ARRAY_BUFFER, bytes, m_Queue.data(), GL_STREAM_DRAW);
    m_UploadBytes += bytes;
    BindBatch(m_BatchVAO, 0, 0);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6, static_cast<GLsizei>(m_Queue.size()));
    ++m_ArrayDrawCalls;
    Profiler::Get().Count("dynamic_instances", double(m_Queue.size()));
    glBindVertexArray(0);
    m_Queue.clear();
}

void Renderer::QueueQuad(const float* points, float r, float g, float b, float a, int shape)
{
    a *= m_Opacity;
    if (!m_Initialized || a <= 0)
        return;
    if (!m_Capturing && m_Queue.size() >= 8192)
    {
        Profiler::Get().Count("flush_capacity");
        Flush();
    }
    Instance item = {};
    std::copy(points, points + 8, item.corners);
    item.color[0] = r;
    item.color[1] = g;
    item.color[2] = b;
    item.color[3] = a;
    item.uv[2] = item.uv[3] = 1;
    item.shape = float(shape);
    m_Queue.push_back(item);
    ++m_PrimitiveRequests;
}

void Renderer::QueueRect(
    float x, float y, float w, float h, float r, float g, float b, float a, int shape)
{
    if (w <= 0 || h <= 0)
        return;
    const float points[] = {
        x - w / 2, y - h / 2, x - w / 2, y + h / 2, x + w / 2, y + h / 2, x + w / 2, y - h / 2};
    QueueQuad(points, r, g, b, a, shape);
}

void Renderer::SetOpacity(float opacity)
{
    m_Opacity = (std::max)(0.0f, (std::min)(1.0f, opacity));
}

float Renderer::GetOpacity() const
{
    return m_Opacity;
}

void Renderer::DrawSolidRect(
    float x, float y, float, float w, float h, float r, float g, float b, float a)
{
    QueueRect(x, y, w, h, r, g, b, a, 0);
}

void Renderer::DrawDiamond(
    float x, float y, float, float w, float h, float r, float g, float b, float a)
{
    QueueRect(x, y, w, h, r, g, b, a, 2);
}

void Renderer::DrawCircle(
    float x, float y, float, float w, float h, float r, float g, float b, float a)
{
    QueueRect(x, y, w, h, r, g, b, a, 1);
}

void Renderer::DrawQuad(const float* points, float r, float g, float b, float a)
{
    QueueQuad(points, r, g, b, a, 0);
}

void Renderer::LoadResourceAtlas()
{
    PROFILE_SCOPE("resources.load_atlas");
    const char* roots[] = {"../resource/Greyhaven_Starter/runtime/",
                           "resource/Greyhaven_Starter/runtime/",
                           "../../resource/Greyhaven_Starter/runtime/"};
    for (const char* root : roots)
    {
        std::ifstream metadata(std::string(root) + "world.atlas");
        std::ifstream pixels(std::string(root) + "world.rgba", std::ios::binary);
        std::string signature;
        int version = 0, count = 0;
        if (!(metadata >> signature >> version >> count) || signature != "GREYHAVEN_ATLAS" ||
            version != 2 || count < 1 || count > 576 || !pixels)
            continue;
        unsigned header[3] = {};
        pixels.read(reinterpret_cast<char*>(header), sizeof(header));
        if (!pixels || header[0] != 2 || header[1] != 4608 || header[2] != 4608)
            continue;
        std::vector<unsigned char> bytes(size_t(header[1]) * header[2] * 4);
        pixels.read(reinterpret_cast<char*>(bytes.data()), bytes.size());
        if (!pixels)
            continue;
        std::map<std::string, std::vector<ResourceSprite>> sprites;
        for (int i = 0; i < count; ++i)
        {
            std::string name;
            int direction = 0, frame = 0;
            ResourceSprite sprite = {};
            if (!(metadata >> name >> direction >> frame >> sprite.u >> sprite.v >>
                  sprite.anchorX >> sprite.anchorY >> sprite.meters))
                break;
            if (direction < 0 || direction > 31 || frame < 0 || frame > 3 ||
                !std::isfinite(sprite.meters) || sprite.meters <= 0)
                break;
            sprites[name].push_back(sprite);
        }
        size_t loaded = 0;
        for (const auto& entry : sprites)
            loaded += entry.second.size();
        if (loaded != size_t(count))
            continue;
        m_ResourceSprites = std::move(sprites);
        m_ResourceAtlasSize = int(header[1]);
        glGenTextures(1, &m_ResourceTexture);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_ResourceTexture);
        glTexImage2D(GL_TEXTURE_2D,
                     0,
                     GL_RGBA8,
                     header[1],
                     header[2],
                     0,
                     GL_RGBA,
                     GL_UNSIGNED_BYTE,
                     bytes.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glActiveTexture(GL_TEXTURE0);
        Profiler::Get().Gauge("resources.atlas_bytes", double(bytes.size()));
        Profiler::Get().Gauge("resources.frames", count);
        return;
    }
    std::cerr << "[resources] Missing or invalid Greyhaven runtime atlas\n";
}

bool Renderer::DrawResource(const std::string& name,
                            float x,
                            float y,
                            float scale,
                            float phase,
                            float direction,
                            float opacity,
                            float rotation)
{
    if (opacity <= 0 || m_Opacity <= 0 || scale <= 0)
        return true;
    if (!m_ResourceTexture)
        return false;
    const auto found = m_ResourceSprites.find(name);
    if (found == m_ResourceSprites.end())
        return false;
    const auto& frames = found->second;
    if (frames.empty() || !std::isfinite(direction) || !std::isfinite(phase))
        return false;
    const bool animated = frames.size() == 128;
    const float view = (direction - std::floor(direction / 4) * 4) * 8;
    const int first = int(std::floor(view)) % 32;
    const int frame = int(std::fmod(std::fabs(double(phase)) * 0.63662, 4.0));
    const size_t index = animated ? first * 4 + frame : 0;
    const auto& sprite = frames[index];
    const auto& next = frames[animated ? ((first + 1) % 32) * 4 + frame : 0];
    const float size = sprite.meters * 36 * scale;
    float points[8];
    const float corners[] = {0, 0, 0, 1, 1, 1, 1, 0};
    for (int i = 0; i < 4; ++i)
    {
        const float dx = (corners[i * 2] - sprite.anchorX) * size;
        const float dy = (corners[i * 2 + 1] - sprite.anchorY) * size;
        points[i * 2] = x + dx * std::cos(rotation) - dy * std::sin(rotation);
        points[i * 2 + 1] = y + dx * std::sin(rotation) + dy * std::cos(rotation);
    }
    QueueQuad(points,
              next.u / 192 + (next.v / 192) * 24,
              animated ? view - std::floor(view) : 0,
              1,
              opacity,
              7);
    if (!m_Queue.empty())
    {
        auto& item = m_Queue.back();
        item.uv[0] = (sprite.u + 0.5f) / m_ResourceAtlasSize;
        item.uv[1] = (sprite.v + 0.5f) / m_ResourceAtlasSize;
        item.uv[2] = (sprite.u + 191.5f) / m_ResourceAtlasSize;
        item.uv[3] = (sprite.v + 191.5f) / m_ResourceAtlasSize;
    }
    Profiler::Get().Count("resources.sprite_submissions");
    return true;
}

void Renderer::DrawEffect(float x, float y, float w, float h, int kind, float time)
{
    if (!m_Capturing && m_Time != time && !m_Queue.empty())
        Flush();
    m_Time = time;
    QueueRect(x, y, w, h, 1, 1, 1, 1, kind == 0 ? 3 : 4);
}

void Renderer::SetLight(int index, float x, float y, float radius)
{
    if (index < 0 || index >= 16)
        return;
    m_Lights[index * 3] = x + m_WindowSizeX * 0.5f;
    m_Lights[index * 3 + 1] = y + m_WindowSizeY * 0.5f;
    m_Lights[index * 3 + 2] = radius;
}

void Renderer::BeginStaticCapture(unsigned key)
{
    Flush();
    m_Capturing = true;
    m_CaptureKey = key;
    m_Queue.clear();
}

void Renderer::EndStaticCapture()
{
    PROFILE_SCOPE("render.static_upload");
    if (!m_Capturing)
        return;
    m_Capturing = false;
    StaticBatch& batch = m_StaticBatches[m_CaptureKey];
    if (!batch.vao)
    {
        glGenVertexArrays(1, &batch.vao);
        glGenBuffers(1, &batch.buffer);
        ConfigureInstanceVAO(batch.vao, batch.buffer);
    }
    batch.count = static_cast<GLsizei>(m_Queue.size());
    if (!m_Queue.empty())
    {
        batch.minX = batch.maxX = m_Queue.front().corners[0];
        batch.minY = batch.maxY = m_Queue.front().corners[1];
        for (const auto& item : m_Queue)
            for (int i = 0; i < 4; ++i)
            {
                batch.minX = (std::min)(batch.minX, item.corners[i * 2]);
                batch.maxX = (std::max)(batch.maxX, item.corners[i * 2]);
                batch.minY = (std::min)(batch.minY, item.corners[i * 2 + 1]);
                batch.maxY = (std::max)(batch.maxY, item.corners[i * 2 + 1]);
            }
    }
    glBindBuffer(GL_ARRAY_BUFFER, batch.buffer);
    glBufferData(
        GL_ARRAY_BUFFER, m_Queue.size() * sizeof(Instance), m_Queue.data(), GL_STATIC_DRAW);
    Profiler::Get().Count("static_upload_bytes", double(m_Queue.size() * sizeof(Instance)));
    m_Queue.clear();
}

void Renderer::DrawStaticBatch(unsigned key, float x, float y, float time)
{
    auto found = m_StaticBatches.find(key);
    if (found == m_StaticBatches.end())
        return;
    const StaticBatch& batch = found->second;
    if (batch.count == 0)
        return;
    if (batch.maxX + x < -float(m_WindowSizeX) / 2 || batch.minX + x > float(m_WindowSizeX) / 2 ||
        batch.maxY + y < -float(m_WindowSizeY) / 2 || batch.minY + y > float(m_WindowSizeY) / 2)
    {
        Profiler::Get().Count("terrain_chunks_culled");
        return;
    }
    Flush();
    PROFILE_SCOPE("render.static_submit");
    m_Time = time;
    BindBatch(batch.vao, x, y);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6, batch.count);
    ++m_ArrayDrawCalls;
    ++m_StaticDrawCalls;
    m_PrimitiveRequests += batch.count;
    Profiler::Get().Count("static_instances", batch.count);
    glBindVertexArray(0);
}

void Renderer::ClearStaticBatches()
{
    Flush();
    for (auto& entry : m_StaticBatches)
    {
        glDeleteVertexArrays(1, &entry.second.vao);
        glDeleteBuffers(1, &entry.second.buffer);
    }
    m_StaticBatches.clear();
}

const Renderer::Glyph& Renderer::GetGlyph(wchar_t character)
{
    auto found = m_Glyphs.find(character);
    if (found != m_Glyphs.end())
    {
        Profiler::Get().Count("glyph_cache_hits");
        return found->second;
    }
    PROFILE_SCOPE("text.glyph_rasterize_upload");
    Profiler::Get().Count("glyph_cache_misses");
    Glyph glyph;
    if (!m_FontDC || !m_Font)
    {
        Profiler::Get().Count("glyph_errors");
        return m_Glyphs.emplace(character, glyph).first->second;
    }
    MAT2 identity = {};
    identity.eM11.value = identity.eM22.value = 1;
    GLYPHMETRICS metrics = {};
    DWORD bytes =
        GetGlyphOutlineW(m_FontDC, character, GGO_GRAY8_BITMAP, &metrics, 0, nullptr, &identity);
    if (bytes == GDI_ERROR)
    {
        Profiler::Get().Count("glyph_errors");
        return m_Glyphs.emplace(character, glyph).first->second;
    }
    glyph.advance = metrics.gmCellIncX;
    glyph.width = metrics.gmBlackBoxX;
    glyph.height = metrics.gmBlackBoxY;
    glyph.bearingX = metrics.gmptGlyphOrigin.x;
    glyph.bearingY = metrics.gmptGlyphOrigin.y;
    if (!bytes || !glyph.width || !glyph.height)
        return m_Glyphs.emplace(character, glyph).first->second;
    if (glyph.width > 1020 || glyph.height > 1020)
        return m_Glyphs.emplace(character, Glyph{}).first->second;
    std::vector<unsigned char> bitmap(bytes);
    if (GetGlyphOutlineW(
            m_FontDC, character, GGO_GRAY8_BITMAP, &metrics, bytes, bitmap.data(), &identity) ==
        GDI_ERROR)
    {
        Profiler::Get().Count("glyph_errors");
        return m_Glyphs.emplace(character, Glyph{}).first->second;
    }
    if (!m_AtlasPages.empty())
    {
        AtlasPage& page = m_AtlasPages.back();
        if (page.x + glyph.width + 1 > 1024)
        {
            page.x = 1;
            page.y += page.rowHeight + 1;
            page.rowHeight = 0;
        }
    }
    if (m_AtlasPages.empty() || m_AtlasPages.back().y + glyph.height + 1 > 1024)
    {
        if (m_AtlasPages.size() >= 16)
        {
            Profiler::Get().Count("glyph_atlas_capacity_exceeded");
            return m_Glyphs.emplace(character, Glyph{}).first->second;
        }
        AtlasPage page;
        glGenTextures(1, &page.texture);
        glBindTexture(GL_TEXTURE_2D, page.texture);
        std::vector<unsigned char> zero(1024 * 1024, 0);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 1024, 1024, 0, GL_RED, GL_UNSIGNED_BYTE, zero.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        m_AtlasPages.push_back(page);
    }
    AtlasPage& page = m_AtlasPages.back();
    std::vector<unsigned char> pixels(glyph.width * glyph.height);
    int stride = (glyph.width + 3) & ~3;
    for (int y = 0; y < glyph.height; ++y)
        for (int x = 0; x < glyph.width; ++x)
            pixels[y * glyph.width + x] =
                static_cast<unsigned char>((std::min)(255, int(bitmap[y * stride + x]) * 255 / 64));
    glBindTexture(GL_TEXTURE_2D, page.texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D,
                    0,
                    page.x,
                    page.y,
                    glyph.width,
                    glyph.height,
                    GL_RED,
                    GL_UNSIGNED_BYTE,
                    pixels.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glyph.texture = page.texture;
    glyph.uv[0] = page.x / 1024.0f;
    glyph.uv[1] = (page.y + glyph.height) / 1024.0f;
    glyph.uv[2] = (page.x + glyph.width) / 1024.0f;
    glyph.uv[3] = page.y / 1024.0f;
    page.x += glyph.width + 2;
    page.rowHeight = (std::max)(page.rowHeight, glyph.height);
    Profiler::Get().Count("glyph_upload_bytes", double(pixels.size()));
    return m_Glyphs.emplace(character, glyph).first->second;
}

void Renderer::DrawText(float x, float y, const std::wstring& text, float r, float g, float b)
{
    if (!m_Initialized || m_Opacity <= 0)
        return;
    PROFILE_SCOPE("text.submit");
    const float origin = x;
    for (wchar_t c : text)
    {
        if (c == L'\n')
        {
            x = origin;
            y -= 22;
            continue;
        }
        const Glyph& glyph = GetGlyph(c);
        ++m_GlyphRequests;
        if (glyph.texture && glyph.width > 0 && glyph.height > 0)
        {
            if (m_BatchTexture != glyph.texture)
            {
                Flush();
                m_BatchTexture = glyph.texture;
                Profiler::Get().Count("flush_texture_change");
            }
            QueueRect(x + glyph.bearingX + glyph.width * 0.5f,
                      y + glyph.bearingY - glyph.height * 0.5f,
                      float(glyph.width),
                      float(glyph.height),
                      r,
                      g,
                      b,
                      1,
                      5);
            std::copy(glyph.uv, glyph.uv + 4, m_Queue.back().uv);
        }
        x += glyph.advance;
    }
}
