#include "stdafx.h"
#include <Windows.h>
#include <iostream>
#include "Dependencies/glew.h"
#include "Dependencies/freeglut.h"
#include "Renderer.h"
#include "Profiler.h"
#include "TutorialScene.h"
#include "LevelOne.h"

namespace
{
Renderer* g_Renderer = nullptr;
int g_WindowWidth = 1000;
int g_WindowHeight = 700;
int g_LastUpdateMs = 0;
bool g_FirstLevel = true;
bool g_Shutdown = false;

void Shutdown()
{
    if (g_Shutdown)
        return;
    g_Shutdown = true;
    LevelOne::Shutdown();
    TutorialScene::Shutdown();
    delete g_Renderer;
    g_Renderer = nullptr;
    Profiler::Get().Stop();
}

void SpecialKey(int key, int, int)
{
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
    if (key != GLUT_KEY_F1 && key != GLUT_KEY_F2)
        return;
    for (int i = 0; i < 256; ++i)
    {
        TutorialScene::KeyUp(static_cast<unsigned char>(i));
        LevelOne::OnKeyUp(static_cast<unsigned char>(i));
    }
    g_FirstLevel = key == GLUT_KEY_F2;
}

void RenderScene()
{
    if (!g_Renderer)
        return;
    g_Renderer->BeginFrame();
    Profiler::Get().SetScene(g_FirstLevel ? "level1" : "tutorial");
    {
        PROFILE_SCOPE("render.cpu_total");
        if (g_FirstLevel)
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
    TutorialScene::Resize(g_WindowWidth, g_WindowHeight);
    LevelOne::Resize(g_WindowWidth, g_WindowHeight);
}

void KeyDown(unsigned char key, int, int)
{
    PROFILE_SCOPE("input.key_down");
    if (key == 27)
        glutLeaveMainLoop();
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
        LevelOne::Update(deltaTime);
    else
        TutorialScene::Tick(deltaTime);
    glutPostRedisplay();
    glutTimerFunc(16, Timer, 0);
}

void MouseButton(int button, int state, int, int)
{
    PROFILE_SCOPE("input.mouse_button");
    if (button != GLUT_LEFT_BUTTON || state != GLUT_DOWN || g_Shutdown)
        return;
    // Mouse input does not alter the independent F key state.
    if (g_FirstLevel)
        LevelOne::RequestAttack();
    else
        TutorialScene::RequestAttack();
}
} // namespace

int main(int argc, char** argv)
{
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA);
    glutInitWindowPosition(80, 60);
    glutInitWindowSize(g_WindowWidth, g_WindowHeight);
    glutCreateWindow("Greyhaven Tutorial Prototype");
    SetWindowTextW(GetActiveWindow(), L"회암 마을 - F1 튜토리얼 / F2 안개 사냥터");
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
    TutorialScene::Initialize(*g_Renderer, g_WindowWidth, g_WindowHeight);
    LevelOne::Initialize(*g_Renderer, g_WindowWidth, g_WindowHeight);
    g_LastUpdateMs = glutGet(GLUT_ELAPSED_TIME);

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
