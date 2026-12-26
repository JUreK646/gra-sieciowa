#include <cstdlib>
#include "game/controllers.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>

static float damp(float a, float b, float lambda, float dt) { return a + (b - a) * (1 - std::exp(-lambda * dt)); }

// ------------------------------------------------------------------ operator

void OperatorCamera::set(vec3 t, float y, float p, float d, bool instant) {
  tTarget = t;
  tYaw = y;
  tPitch = p;
  tDistance = d;
  if (instant) {
    target = t;
    yaw = y;
    pitch = p;
    distance = d;
  }
}

bool OperatorCamera::pick(const Camera& cam, const MapData& map, vec2 px, vec2 size, vec3& hit) const {
  vec3 o, d;
  cam.ray(px, size, o, d);
  return map.raycast(o, d, hit);
}

void OperatorCamera::update(Window& win, const MapData& map, const Camera& cam, const ControlSettings& cs, float dt, bool uiHasMouse) {
  float pan = tDistance * 1.1f * (win.down(GLFW_KEY_LEFT_SHIFT) ? 2.5f : 1.f);
  float mx = 0, mz = 0;
  if (win.down(GLFW_KEY_W) || win.down(GLFW_KEY_UP)) mz -= 1;
  if (win.down(GLFW_KEY_S) || win.down(GLFW_KEY_DOWN)) mz += 1;
  if (win.down(GLFW_KEY_A) || win.down(GLFW_KEY_LEFT)) mx -= 1;
  if (win.down(GLFW_KEY_D) || win.down(GLFW_KEY_RIGHT)) mx += 1;
  if (mx != 0 || mz != 0) {
    float c = std::cos(tYaw), s = std::sin(tYaw);
    vec2 f(-s, -c), r(c, -s);
    vec2 m = r * mx - f * mz;
    tTarget.x += m.x * pan * dt;
    tTarget.z += m.y * pan * dt;
  }
  if (win.down(GLFW_KEY_Q)) tYaw += 1.5f * dt;
  if (win.down(GLFW_KEY_E)) tYaw -= 1.5f * dt;
  if (win.down(GLFW_KEY_R)) tPitch += 0.9f * dt;
  if (win.down(GLFW_KEY_F)) tPitch -= 0.9f * dt;
  if (!uiHasMouse && win.scroll() != 0) tDistance *= std::pow(1.16f, -win.scroll());
  if (win.mouseDown(2)) {
    vec2 d = win.mouseDelta();
    tYaw -= d.x * 0.005f * cs.mouseSensitivity;
    tPitch += d.y * 0.004f * cs.mouseSensitivity * (cs.invertY ? -1.f : 1.f);
  }
  // prawy przycisk: chwytanie terenu
  vec2 size(float(win.width()), float(win.height()));
  if (win.mouseDown(1) && !uiHasMouse) {
    vec3 hit;
    if (pick(cam, map, win.mouse(), size, hit)) {
      if (!dragging_) {
        dragging_ = true;
        dragStart_ = hit;
      } else {
        tTarget.x += (dragStart_.x - hit.x) * 0.9f;
        tTarget.z += (dragStart_.z - hit.z) * 0.9f;
      }
    }
  } else {
    dragging_ = false;
  }
  float half = map.size / 2 - 50;
  tTarget.x = std::clamp(tTarget.x, -half, half);
  tTarget.z = std::clamp(tTarget.z, -half, half);
  static const float lift = std::getenv("SHOT_Y") ? float(std::atof(std::getenv("SHOT_Y"))) : 0.f;   // test: kamera nad gruntem
  tTarget.y = map.heightAt(tTarget.x, tTarget.z) + lift;
  tPitch = std::clamp(tPitch, 0.10f, 1.45f);
  tDistance = std::clamp(tDistance, 3.f, 4000.f);
  float k = 11;
  target.x = damp(target.x, tTarget.x, k, dt);
  target.y = damp(target.y, tTarget.y, k, dt);
  target.z = damp(target.z, tTarget.z, k, dt);
  yaw = damp(yaw, tYaw, k, dt);
  pitch = damp(pitch, tPitch, k, dt);
  distance = damp(distance, tDistance, 9, dt);
}

void OperatorCamera::apply(Camera& cam, const MapData& map, const ControlSettings& cs) {
  float cp = std::cos(pitch);
  vec3 off(std::sin(yaw) * cp * distance, std::sin(pitch) * distance, std::cos(yaw) * cp * distance);
  eye = target + off;
  float g = map.heightAt(eye.x, eye.z);
  if (eye.y < g + 4) eye.y = g + 4;
  cam.position = eye;
  vec3 d = target - eye;
  cam.yaw = std::atan2(-d.x, -d.z);
  cam.pitch = std::atan2(d.y, std::hypot(d.x, d.z));
  cam.nearZ = std::clamp(distance * 0.004f, 0.3f, 5.f);
  cam.fov = glm::radians(cs.fov);
}

// ------------------------------------------------------------------ spacer

void WalkController::spawn(const WorldQuery& wq, float x, float z, float y) {
  pos = vec3(x, wq.groundHeight(x, z, 1e9f) + 0.05f, z);
  vel = vec3(0);
  yaw = y;
  pitch = 0;
}

void WalkController::look(Window& win, const ControlSettings& cs) {
  if (!win.cursorCaptured()) return;
  vec2 d = win.mouseDelta();
  float sens = 0.0022f * cs.mouseSensitivity * (1.f - zoom * 0.7f);   // przy przybliżeniu wolniej
  yaw -= d.x * sens;
  pitch -= d.y * sens * (cs.invertY ? -1.f : 1.f);
  pitch = std::clamp(pitch, -1.5f, 1.5f);
}

void WalkController::update(Window& win, const WorldQuery& wq, const ControlSettings& cs, float dt) {
  look(win, cs);
  float mx = 0, mz = 0;
  if (win.down(GLFW_KEY_W) || win.down(GLFW_KEY_UP) || forceForward) mz += 1;
  if (win.down(GLFW_KEY_S) || win.down(GLFW_KEY_DOWN)) mz -= 1;
  if (win.down(GLFW_KEY_A) || win.down(GLFW_KEY_LEFT)) mx -= 1;
  if (win.down(GLFW_KEY_D) || win.down(GLFW_KEY_RIGHT)) mx += 1;
  bool run = win.down(GLFW_KEY_LEFT_SHIFT) || win.down(GLFW_KEY_RIGHT_SHIFT);
  crouching = !swimming && (win.down(GLFW_KEY_LEFT_CONTROL) || win.down(GLFW_KEY_RIGHT_CONTROL));
  crouchT += std::clamp((crouching ? 1.f : 0.f) - crouchT, -dt * 6.f, dt * 6.f);
  float ce = crouchT * crouchT * (3 - 2 * crouchT);
  eyeHeight = glm::mix(1.72f, 1.02f, ce);
  float speed = swimming ? 1.8f : crouching ? 1.6f : run ? 7.5f : 3.6f;
  vec2 f(-std::sin(yaw), -std::cos(yaw)), r(std::cos(yaw), -std::sin(yaw));
  vec2 w = f * mz + r * mx;
  if (glm::length(w) > 0) w = glm::normalize(w);
  float accel = onGround ? 12.f : 2.5f;
  vel.x = damp(vel.x, w.x * speed, accel, dt);
  vel.z = damp(vel.z, w.y * speed, accel, dt);
  if (onGround && win.pressed(GLFW_KEY_SPACE) && !swimming && !crouching) {
    vel.y = 5.0f;
    onGround = false;
  }
  vel.y -= 19.6f * dt;
  vec3 np = pos + vel * dt;
  float gNow = wq.groundHeight(pos.x, pos.z, pos.y);
  float gNew = wq.groundHeight(np.x, np.z, pos.y);
  float horiz = glm::length(vec2(np.x - pos.x, np.z - pos.z));
  dbgRevert = 0;
  if (horiz > 1e-4f && (gNew - gNow) / horiz > 1.3f && gNew - gNow > 0.4f) {
    np.x = pos.x;
    np.z = pos.z;
    dbgRevert = 1;
  }
  // kolizje na wysokości stóp sprzed kroku grawitacji: przy niskim FPS krok w dół (np. 0,16 m) zanurzał stopy w dachu bloku
  // i kolizja budynku wypychała gracza z dachu (szarpanie przy chodzeniu po dachu)
  vec2 c = wq.collide(vec2(np.x, np.z), 0.4f, std::max(np.y, pos.y));
  dbgCollide = c - vec2(np.x, np.z);
  float half = wq.map->size / 2 - 2;
  np.x = std::clamp(c.x, -half, half);
  np.z = std::clamp(c.y, -half, half);
  float g = wq.groundHeight(np.x, np.z, np.y);
  float water = -1e9f;
  for (float lv : wq.map->waterLevels)
    if (g < lv - 0.8f) water = std::max(water, lv);
  swimming = water > -1e8f && np.y < water - 1.2f;
  if (swimming) {
    np.y = std::max(np.y, water - 1.35f);
    vel.y = std::max(vel.y, 0.f);
  }
  if (np.y <= g || (np.y - g < 0.35f && vel.y <= 0)) {
    np.y = g;
    vel.y = 0;
    onGround = true;
  } else {
    onGround = false;
  }
  pos = np;
  bob += glm::length(vec2(vel.x, vel.z)) * dt * 1.7f;
}

void WalkController::apply(Camera& cam, const ControlSettings& cs) {
  float hv = glm::length(vec2(vel.x, vel.z));
  float b = onGround ? std::sin(bob * 2) * 0.035f * std::min(hv / 3.6f, 1.5f) * (crouching ? 0.5f : 1.f) : 0;
  cam.position = pos + vec3(0, eyeHeight + b, 0);
  cam.yaw = yaw;
  cam.pitch = pitch;
  cam.nearZ = 0.12f;
  cam.fov = glm::radians(glm::mix(cs.fov, 18.f, zoom));
}

// ------------------------------------------------------------------ menu

void MenuFlyover::apply(Camera& cam, const MapData& map) {
  float a = t * 0.025f + 2.0f;
  float r = 620;
  vec3 p(center.x + std::sin(a) * r, 0, center.z + std::cos(a) * r);
  p.y = std::max(map.heightAt(p.x, p.z), center.y) + 120;
  cam.position = p;
  vec3 d = center - p;
  cam.yaw = std::atan2(-d.x, -d.z) - 0.42f;
  cam.pitch = -0.17f;
  cam.nearZ = 0.5f;
  cam.fov = glm::radians(55.f);
}
