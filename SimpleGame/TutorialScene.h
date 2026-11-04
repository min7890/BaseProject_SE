#pragma once
class Renderer;
class SceneGraph;
struct MonitorScene;

namespace TutorialScene
{
void Initialize(Renderer& renderer, int width, int height);
void Shutdown();
void Tick(float deltaTime);
void TickSociety(float deltaTime);
bool PrepareNavigation();
float NavigationProgress();
bool EnterVillage(int village);
void Render();
void Resize(int width, int height);
void KeyDown(unsigned char key);
void KeyUp(unsigned char key);
void RequestAttack(int mouseX, int mouseY);
MonitorScene CaptureMonitor();
SceneGraph& Graph();
} // namespace TutorialScene
