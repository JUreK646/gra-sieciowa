#pragma once
// Sterowanie kamerą: widok operatora (strategiczny), spacer (FPP), przelot w menu.

#include "core/window.h"
#include "render/camera.h"
#include "world/map.h"

struct ControlSettings {
  float mouseSensitivity = 1.0f;
  bool invertY = false;
  float fov = 60.f;
};

class OperatorCamera {
public:
  vec3 target{0}, tTarget{0};
  float yaw = 0.4f, pitch = 0.8f, distance = 900;
  float tYaw = 0.4f, tPitch = 0.8f, tDistance = 900;
  vec3 eye{0};

  void set(vec3 t, float yaw, float pitch, float dist, bool instant);
  void update(Window& win, const MapData& map, const Camera& cam, const ControlSettings& cs, float dt, bool uiHasMouse);
  void apply(Camera& cam, const MapData& map, const ControlSettings& cs);
  bool pick(const Camera& cam, const MapData& map, vec2 px, vec2 size, vec3& hit) const;

private:
  bool dragging_ = false;
  vec3 dragStart_{0};
};

class WalkController {
public:
  vec3 pos{0};  // stopy
  vec3 vel{0};
  float yaw = 0, pitch = 0;
  bool onGround = false, swimming = false;
  float eyeHeight = 1.72f;
  bool crouching = false;   // Ctrl – kucanie (niżej oczy, wolniejszy krok)
  float crouchT = 0;
  bool forceForward = false;   // test
  int dbgRevert = 0;            // diagnostyka: krok cofnięty (za stromy próg) w tej klatce
  vec2 dbgCollide{0};           // diagnostyka: przesunięcie przez kolizje w tej klatce
  float bob = 0;
  float zoom = 0;   // 0 = normalnie, 1 = pełne przybliżenie (lornetka)

  void spawn(const WorldQuery& wq, float x, float z, float yaw);
  void update(Window& win, const WorldQuery& wq, const ControlSettings& cs, float dt);
  void look(Window& win, const ControlSettings& cs);   // samo rozglądanie (na drabinie)
  void apply(Camera& cam, const ControlSettings& cs);
};

class MenuFlyover {
public:
  vec3 center{0};
  float t = 0;
  void update(float dt) { t += dt; }
  void apply(Camera& cam, const MapData& map);
};
