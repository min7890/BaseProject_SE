#pragma once
class Renderer;
class SceneGraph;
struct MonitorScene;

namespace LevelOne
{
void Initialize(Renderer& renderer, int width, int height);
void Shutdown();
void Update(float deltaTime);
void Render();
void Resize(int width, int height);
void OnKeyDown(unsigned char key);
void OnKeyUp(unsigned char key);
void RequestAttack(int mouseX, int mouseY);
MonitorScene CaptureMonitor();
SceneGraph& Graph();
} // namespace LevelOne
