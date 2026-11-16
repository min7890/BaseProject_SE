#include "stdafx.h"
#include <Windows.h>
#include <iostream>
#include <stdexcept>
#include "Dependencies/glew.h"
#include "Dependencies/freeglut.h"
#include "Renderer.h"
#include "Profiler.h"
#include "WorldMonitor.h"
#include "TutorialScene.h"
#include "LevelOne.h"
#include "BuildIdentity.h"

namespace
{
Renderer* g_Renderer = nullptr;
int g_WindowWidth = 1000;
int g_WindowHeight = 700;
int g_LastUpdateMs = 0;
bool g_FirstLevel = false;
bool g_Ready = false;
bool g_LoadingFailed = false;
int g_LoadingStage = 0;
int g_LoadingStartedMs = 0;
float g_LoadingProgress = 0.05f;
std::wstring g_LoadingText = L"마을과 주민을 준비하고 있습니다.";
bool g_Shutdown = false;
WorldMonitor g_Monitor;

void Shutdown()
{
    if (g_Shutdown)
        return;
    g_Shutdown = true;
    g_Monitor.Stop();
    LevelOne::Shutdown();
    TutorialScene::Shutdown();
    delete g_Renderer;
    g_Renderer = nullptr;
    Profiler::Get().Stop();
}

void SpecialKey(int key, int, int)
{
    if (!g_Ready)
        return;
    if (key == GLUT_KEY_F5)
    {
        for (int i = 0; i < 256; ++i)
        {
            TutorialScene::KeyUp(static_cast<unsigned char>(i));
            LevelOne::OnKeyUp(static_cast<unsigned char>(i));
        }
        g_Monitor.OpenBrowser();
        return;
    }
    if (key == GLUT_KEY_F3)
    {
        Profiler::Get().ToggleDetail();
        return;
    }
    if (key == GLUT_KEY_F4)
    {
        Profiler::Get().ToggleConsole();
        return;
    }
    if (key != GLUT_KEY_F1 && key != GLUT_KEY_F2 && key != GLUT_KEY_F6 && key != GLUT_KEY_F7 &&
        key != GLUT_KEY_F8 && key != GLUT_KEY_F9)
        return;
    for (int i = 0; i < 256; ++i)
    {
        TutorialScene::KeyUp(static_cast<unsigned char>(i));
        LevelOne::OnKeyUp(static_cast<unsigned char>(i));
    }
    if (key == GLUT_KEY_F2)
        g_FirstLevel = true;
    else
    {
        const int village = key == GLUT_KEY_F6   ? 1
                            : key == GLUT_KEY_F7 ? 2
                            : key == GLUT_KEY_F8 ? 3
                            : key == GLUT_KEY_F9 ? 4
                                                 : 0;
        if (TutorialScene::EnterVillage(village))
            g_FirstLevel = false;
    }
}

void AdvanceLoading()
{
    if (g_LoadingFailed)
        return;
    PROFILE_SCOPE("startup.step");
    try
    {
        switch (g_LoadingStage)
        {
        case 0:
            TutorialScene::Initialize(*g_Renderer, g_WindowWidth, g_WindowHeight);
            g_LoadingText = L"마을 이동 경로를 준비하고 있습니다.";
            g_LoadingProgress = 0.20f;
            ++g_LoadingStage;
            break;
        case 1:
            if (TutorialScene::PrepareNavigation())
            {
                g_LoadingText = L"사냥터와 모델 캐시를 준비하고 있습니다.";
                g_LoadingProgress = 0.85f;
                ++g_LoadingStage;
            }
            else
                g_LoadingProgress = 0.20f + TutorialScene::NavigationProgress() * 0.60f;
            break;
        case 2:
            LevelOne::Initialize(*g_Renderer, g_WindowWidth, g_WindowHeight);
            g_LoadingText = L"모니터링을 연결하고 안전한 위치를 확인합니다.";
            g_LoadingProgress = 0.95f;
            ++g_LoadingStage;
            break;
        case 3:
            Profiler::Get().Gauge("monitor_enabled", g_Monitor.Start() ? 1 : 0);
            if (!TutorialScene::EnterVillage(0))
                throw std::runtime_error("No safe starting position in village");
            g_Ready = true;
            g_LoadingProgress = 1.0f;
            Profiler::Get().Gauge("startup.total_ms",
                                  glutGet(GLUT_ELAPSED_TIME) - g_LoadingStartedMs);
            break;
        }
        Profiler::Get().Gauge("startup.stage", g_LoadingStage);
    }
    catch (const std::exception& error)
    {
        g_LoadingFailed = true;
        g_LoadingText = L"준비 중 오류가 발생했습니다. 콘솔을 확인하거나 ESC로 종료하세요.";
        std::cerr << "Startup failed: " << error.what() << std::endl;
    }
}

void RenderLoading()
{
    Profiler::Get().SetScene("loading");
    g_Renderer->BeginScene(0.025f, 0.035f, 0.045f, 1.0f);
    g_Renderer->EndScene(0);
    g_Renderer->DrawText(-240, 95, L"다섯 마을의 하루를 준비하는 중", 0.95f, 0.82f, 0.54f);
    g_Renderer->DrawText(-240, 50, g_LoadingText);
    g_Renderer->DrawSolidRect(0, 0, 0, 480, 14, 0.14f, 0.18f, 0.20f, 1);
    const float width = 480 * g_LoadingProgress;
    g_Renderer->DrawSolidRect(-240 + width * 0.5f, 0, 0, width, 14, 0.74f, 0.57f, 0.28f, 1);
    g_Renderer->DrawText(
        -240, -45, L"준비 " + std::to_wstring(int(g_LoadingProgress * 100)) + L"%");
    g_Renderer->DrawText(-240, -85, L"첫 경로 생성 후에는 저장된 캐시를 사용합니다.");
}

void RenderScene()
{
    if (!g_Renderer)
        return;
    g_Renderer->BeginFrame();
    Profiler::Get().SetScene(!g_Ready ? "loading" : g_FirstLevel ? "level1" : "tutorial");
    {
        PROFILE_SCOPE("render.cpu_total");
        if (!g_Ready)
            RenderLoading();
        else if (g_FirstLevel)
            LevelOne::Render();
        else
            TutorialScene::Render();
        g_Renderer->FinishFrame();
    }
    {
        PROFILE_SCOPE("present.swap");
        glutSwapBuffers();
    }
    g_Renderer->EndFrame();
}

void Resize(int width, int height)
{
    g_WindowWidth = width > 0 ? width : 1;
    g_WindowHeight = height > 0 ? height : 1;
    if (g_Renderer && !g_Ready)
        g_Renderer->SetViewport(g_WindowWidth, g_WindowHeight);
    TutorialScene::Resize(g_WindowWidth, g_WindowHeight);
    LevelOne::Resize(g_WindowWidth, g_WindowHeight);
}

void KeyDown(unsigned char key, int, int)
{
    PROFILE_SCOPE("input.key_down");
    if (key == 27)
        glutLeaveMainLoop();
    else if (!g_Ready)
        return;
    else if (g_FirstLevel)
        LevelOne::OnKeyDown(key);
    else
        TutorialScene::KeyDown(key);
}

void KeyUp(unsigned char key, int, int)
{
    PROFILE_SCOPE("input.key_up");
    TutorialScene::KeyUp(key);
    LevelOne::OnKeyUp(key);
}

void Timer(int)
{
    PROFILE_SCOPE("simulation.timer");
    if (g_Shutdown)
        return;
    if (!g_Ready)
    {
        AdvanceLoading();
        g_LastUpdateMs = glutGet(GLUT_ELAPSED_TIME);
        glutPostRedisplay();
        glutTimerFunc(16, Timer, 0);
        return;
    }
    const int now = glutGet(GLUT_ELAPSED_TIME);
    Profiler::Get().Gauge("timer_interval_ms", now - g_LastUpdateMs);
    float deltaTime = (now - g_LastUpdateMs) / 1000.0f;
    if (deltaTime > 0.05f)
    {
        Profiler::Get().Count("simulation_dt_clamped");
        deltaTime = 0.05f;
    }
    g_LastUpdateMs = now;
    if (g_FirstLevel)
    {
        LevelOne::Update(deltaTime);
        TutorialScene::TickSociety(deltaTime);
    }
    else
        TutorialScene::Tick(deltaTime);
    if (g_Monitor.IsDue())
    {
        PROFILE_SCOPE("monitor.capture_total");
        g_Monitor.Publish(g_FirstLevel ? "level1" : "tutorial",
                          {TutorialScene::CaptureMonitor(), LevelOne::CaptureMonitor()});
    }
    glutPostRedisplay();
    glutTimerFunc(16, Timer, 0);
}

void MouseButton(int button, int state, int mouseX, int mouseY)
{
    PROFILE_SCOPE("input.mouse_button");
    if (button != GLUT_LEFT_BUTTON || state != GLUT_DOWN || g_Shutdown || !g_Ready)
        return;
    // Mouse input does not alter the independent F key state.
    if (g_FirstLevel)
        LevelOne::RequestAttack(mouseX, mouseY);
    else
        TutorialScene::RequestAttack(mouseX, mouseY);
}
} // namespace

int main(int argc, char** argv)
{
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA);
    glutInitWindowPosition(80, 60);
    glutInitWindowSize(g_WindowWidth, g_WindowHeight);
    glutCreateWindow("Greyhaven Tutorial Prototype");
    SetWindowTextW(GetActiveWindow(), BuildIdentity::WindowTitle);
    std::cout << "Game revision: " << BuildIdentity::Revision << " | compiled: " << __DATE__ << " "
              << __TIME__ << std::endl;
    wchar_t executable[32768] = {};
    if (GetModuleFileNameW(nullptr, executable, 32768) > 0)
        std::wcout << L"Executable: " << executable << std::endl;
    glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE, GLUT_ACTION_GLUTMAINLOOP_RETURNS);

    glewExperimental = GL_TRUE;
    const GLenum glewResult = glewInit();
    if (glewResult != GLEW_OK)
    {
        std::cerr << "GLEW initialization failed." << std::endl;
        return 1;
    }

    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    g_Renderer = new Renderer(g_WindowWidth, g_WindowHeight);
    if (!g_Renderer->IsInitialized())
    {
        std::cerr << "Renderer could not be initialized." << std::endl;
        delete g_Renderer;
        return 1;
    }
    g_LoadingStartedMs = g_LastUpdateMs = glutGet(GLUT_ELAPSED_TIME);

    glutDisplayFunc(RenderScene);
    glutReshapeFunc(Resize);
    glutKeyboardFunc(KeyDown);
    glutKeyboardUpFunc(KeyUp);
    glutSpecialFunc(SpecialKey);
    glutMouseFunc(MouseButton);
    glutCloseFunc(Shutdown);
    glutIgnoreKeyRepeat(1);
    glutTimerFunc(16, Timer, 0);
    glutMainLoop();

    Shutdown();
    return 0;
}
