#pragma once
class Renderer;
class SceneGraph;

namespace TutorialScene
{
void Initialize(Renderer& renderer, int width, int height);
void Shutdown();
void Tick(float deltaTime);
void Render();
void Resize(int width, int height);
void KeyDown(unsigned char key);
void KeyUp(unsigned char key);
void RequestAttack();
SceneGraph& Graph();
} // namespace TutorialScene
