// Montaż własny łącza dla firmy, krok po kroku. Wieża: zestaw spod drabiny, wysięgnik z rurą, antena, kable przy radiu, zejście z kablami
// i wpięcie ich w szafie. Firma: drabina, dwa uchwyty, maszt, antena, kable, skrzynka z zasilaczem i modemem, kable w skrzynce, na koniec
// ustawienie anteny na sygnał. Sprzedaż, trasy radiowe i monterzy są w bizlink.cpp.

#include "core/audio.h"
#include "core/core.h"
#include "game/fiber_util.h"
#include <GLFW/glfw3.h>
#include <random>
using namespace fib;

namespace {
float U(float a, float b) {
  static std::mt19937 r(std::random_device{}());
  return std::uniform_real_distribution<float>(a, b)(r);
}
std::string dayW(double m) {
  const GameDate d = gameDate(m);
  char b[32];
  std::snprintf(b, sizeof(b), "%02d.%02d.%d", d.day, d.month, d.year);
  return b;
}
const char* cableName(const std::string& id) {
  return id == "if" ? "kabel IF (zasilanie i dane)" : id == "opt" ? "światłowód" : id == "dc" ? "zasilanie −48 V" : "uziemienie";
}
std::string metres(float d) {
  char b[24];
  std::snprintf(b, sizeof(b), "%.0f m", std::max(d, 1.f));
  return b;
}
int allBits(const DeviceDef& D) { return (1 << int(D.ports.size())) - 1; }
int farBits(const DeviceDef& D) {   // drugie końce: wszystko poza uziemieniem (to zostaje przy antenie)
  int m = 0;
  for (size_t i = 0; i < D.ports.size(); i++)
    if (D.ports[i].first != "gnd") m |= 1 << (8 + int(i));
  return m;
}
bool ifOnly(const DeviceDef& D) {   // starsze radia: jeden kabel do modemu, który sam potrzebuje zasilania
  for (auto& p : D.ports)
    if (p.first == "if") return true;
  return false;
}
int boxBits(const DeviceDef& D) { return farBits(D) | (ifOnly(D) ? 1 << 16 : 0) | 1 << 17; }
vec2 terminal(const std::string& id) { return id == "dc" ? vec2(-0.150f, -0.072f) : id == "opt" ? vec2(0.020f, -0.066f) : vec2(0.070f, -0.072f); }
void sag(std::vector<vec3>& k, vec3 b, float floor) {   // luźny zwis do dłoni albo na ziemię
  const vec3 a = k.back();
  const float d = glm::length(b - a), s = std::min(0.10f * d, 0.6f);
  const int n = std::clamp(int(d / 0.25f), 4, 24);
  for (int i = 1; i <= n; i++) {
    const float t = float(i) / float(n);
    vec3 p = glm::mix(a, b, t);
    p.y = std::max(p.y - s * 4.f * t * (1.f - t), std::min(floor, b.y));
    k.push_back(p);
  }
}
}  // namespace

// ------------------------------------------------------------------ miejsca

const DeviceDef* Game::bizDev(const std::string& proto) const {
  auto it = map_.base.station.models.find(proto);
  return it == map_.base.station.models.end() ? nullptr : &it->second;
}

vec3 Game::bizLadderFoot(const BizLink& L) const {   // drabina stoi obok masztu, równolegle do ściany
  const vec3 lat(L.out.z, 0, -L.out.x), p = L.p - lat * 0.54f;
  return vec3(p.x, map_.heightAt(p.x, p.z), p.z);
}

float Game::bizLadderTop(const BizLink& L) const { return std::max(bizTop(L).y - 0.25f - bizLadderFoot(L).y, 2.f); }

vec3 Game::bizKitFirm(const BizLink& L) const {
  const vec2 o = xz(L.out), c = xz(L.p) + o * 0.9f + vec2(o.y, -o.x) * 1.7f;
  return vec3(c.x, map_.heightAt(c.x, c.y), c.y);
}

vec3 Game::bizKitTower(const BizLink& L) const {
  const int st = L.from == "base" ? -1 : siteIndex(L.from);
  const StationData& S = st == activeStation_ ? map_.base.station : st < 0 ? baseStore_.st : sites_[size_t(st)].store.st;
  if (!S.valid) return siteTop(L.from);
  vec3 c(0);
  for (int k = 0; k < S.platformN; k++) c += S.platform[k] / float(std::max(S.platformN, 1));
  const vec2 away = glm::normalize(xz(S.ladderBottom) - xz(c) + vec2(1e-4f, 0)), at = xz(S.ladderBottom) + away * 1.1f + vec2(away.y, -away.x) * 1.4f;
  return vec3(at.x, wq_.groundHeight(at.x, at.y, S.ladderBottom.y + 1.f), at.y);
}

vec3 Game::bizBoxPt(const BizLink& L, float x, float z, float depth) const {   // punkt skrzynki; współrzędne jak w firma_skrzynka() (radiolinie.py)
  return vec3(bizWall(L, map_.heightAt(L.p.x, L.p.z) + 1.55f, BIZ_BOX) * vec4(x, z, -depth, 1));
}

mat4 Game::bizFarMat(const BizLink& L, std::string* proto) const {   // antena u firmy; wisi po tej stronie masztu, po której nie ma drabiny
  const LinkAim A = bizAim(L);
  mat4 m = glm::rotate(glm::translate(mat4(1), A.pb), 3.14159265f - glm::radians(A.azB + L.off), vec3(0, 1, 0));
  m = glm::rotate(m, -glm::radians(A.elB), vec3(1, 0, 0));
  if (proto) {
    const LinkDef* l = linkFind(L.model);
    *proto = l ? l->proto : "";
    const vec3 lat(L.out.z, 0, -L.out.x);
    mat4 m0 = glm::rotate(mat4(1), 3.14159265f - glm::radians(A.azB), vec3(0, 1, 0));   // bez odchyłki: strona nie skacze przy ustawianiu
    if (glm::dot(vec3(m0[0]), lat) < 0 && map_.meshes.count(*proto + "_lewa")) *proto += "_lewa";
  }
  return m;
}

std::vector<std::pair<std::string, int>> Game::bizSteps(const BizLink& L, bool tower) const {
  std::vector<std::pair<std::string, int>> v;
  const LinkDef* l = linkFind(L.model);
  const DeviceDef* D = l ? bizDev(l->proto) : nullptr;
  const int now = tower ? nsOf(L) : fsOf(L);
  auto cnt = [&](int mask, int bits) { return " (" + std::to_string(__builtin_popcount(unsigned(bits & mask))) + "/" + std::to_string(__builtin_popcount(unsigned(mask))) + ")"; };
  auto add = [&](int from, int to, const std::string& t) { v.push_back({t, now > to ? 2 : now >= from ? 1 : 0}); };
  const int bits = tower ? L.np : L.fp, all = D ? allBits(*D) : 0;
  if (tower) {
    add(NS_KIT, NS_KIT, "Weź zestaw spod wieży");
    add(NS_ARM, NS_ARM, "Przykręć wysięgnik do wieży");
    add(NS_ANT, NS_ANT, "Powieś antenę i dokręć śruby");
    add(NS_PLUG, NS_PLUG, "Podłącz kable do radia" + (D && now == NS_PLUG ? cnt(all, bits) : ""));
    add(NS_CAB, NS_CAB, "Zejdź i wepnij kable w szafie" + (D && now == NS_CAB ? cnt(farBits(*D), bits) : ""));
    return v;
  }
  add(FS_LADDER, FS_LADDER, "Postaw drabinę przy ścianie");
  add(FS_LOW, FS_HIGH, std::string("Przywierć uchwyty masztu") + (now == FS_LOW ? " (0/2)" : now == FS_HIGH ? " (1/2)" : ""));
  add(FS_MAST, FS_MAST, "Wsuń maszt i skręć obejmy");
  add(FS_ANT, FS_ANT, "Powieś antenę i dokręć śruby");
  add(FS_PLUG, FS_PLUG, "Podłącz kable do radia" + (D && now == FS_PLUG ? cnt(all, bits) : ""));
  add(FS_BOX, FS_BOX, "Przywierć skrzynkę z zasilaniem");
  add(FS_WIRE, FS_WIRE, "Podłącz kable w skrzynce" + (D && now == FS_WIRE ? cnt(boxBits(*D), bits) : ""));
  add(FS_DONE, FS_DONE, "Ustaw antenę na sygnał");
  return v;
}

// ------------------------------------------------------------------ montaż

bool Game::bizLadderStep(float dt) {   // drabina przy firmie: W/S góra–dół, zejście tylko na ziemi
  if (bizLadder_ < 0) return false;
  if (bizLadder_ >= int(biz_.size()) || biz_[size_t(bizLadder_)].state == 0) {
    bizLadder_ = -1;
    return false;
  }
  const BizLink& L = biz_[size_t(bizLadder_)];
  const vec3 foot = bizLadderFoot(L), at = foot + L.out * 0.42f;
  if (glm::length(xz(walk_.pos) - xz(at)) > 3.f) {
    bizLadder_ = -1;
    return false;
  }
  const float dir = (win_.down(GLFW_KEY_W) || win_.down(GLFW_KEY_UP) ? 1.f : 0.f) - (win_.down(GLFW_KEY_S) || win_.down(GLFW_KEY_DOWN) ? 1.f : 0.f), top = bizLadderTop(L) - 1.05f;
  const int rung = int(bizLadY_ / 0.25f);
  bizLadY_ = std::clamp(bizLadY_ + dir * 1.1f * dt, 0.f, std::max(top, 0.5f));
  walk_.pos = at + vec3(0, bizLadY_, 0);
  walk_.vel = vec3(0);
  walk_.onGround = true;
  if (int(bizLadY_ / 0.25f) != rung) {
    const vec3 p = walk_.pos + vec3(0, 1.2f, 0);
    audio::playVariant("ladder", 4, 0.45f, 1.1f, &p);
  }
  const bool off = win_.pressed(GLFW_KEY_SPACE) || (win_.pressed(GLFW_KEY_E) && bizDo_ == 0);
  if ((bizLadY_ <= 0.f && dir < 0) || (off && bizLadY_ < 0.5f)) {
    const vec3 q = foot + L.out * 0.95f;
    walk_.pos = vec3(q.x, wq_.groundHeight(q.x, q.z, foot.y + 1.f), q.z);
    bizLadder_ = -1;
    if (off) stationUsedE_ = true;
    return false;
  }
  if (off) toast("Jesteś na drabinie, zejdź na dół klawiszem S");
  return true;
}

void Game::updateBiz(float dt) {
  const bool walking = mode_ == Mode::Walk && state_ == State::Playing && !inVan_ && panel_ == Interact::None && !wiringOpen_;
  if (walking) bizLadderStep(dt);   // przed wyzerowaniem celu: E przy elemencie montażu to praca, a nie zejście z drabiny
  bizDo_ = 0, bizIdx_ = -1, bizPort_ = -1, bizTool_ = 0;
  bizHint_.clear(), bizText_.clear();
  bizGoalOn_ = bizCable_ = false;
  for (auto& L : biz_) L.door += std::clamp((L.state == 1 && fsOf(L) == FS_WIRE ? 1.f : 0.f) - L.door, -dt * 1.6f, dt * 1.6f);
  auto quiet = [&] {
    bizWork_ = std::max(0.f, bizWork_ - dt * 0.6f);
    bizShow_ = std::max(0.f, bizShow_ - dt * 5.f);
    audio::loop("biz", "wiertarka", 0.f);
  };
  if (!walking) return quiet();
  if (bizAuto_) bizAutopilot(), dt *= 5.f;

  // najbliższy koniec któregoś z łączy montowanych osobiście
  float best = 1e9f;
  bool tower = false;
  const vec2 me = xz(walk_.pos);
  for (size_t i = 0; i < biz_.size(); i++) {
    const BizLink& L = biz_[i];
    if (L.state != 1 || !L.self) continue;
    const float a = glm::length(xz(siteTop(L.from)) - me) - (L.ns > NS_KIT ? 6.f : 0.f), b = glm::length(xz(L.p) - me) - (L.fs > FS_LADDER ? 6.f : 0.f);
    if (!L.near && a < best) best = a, tower = true, bizIdx_ = int(i);
    if ((L.near || !L.far) && b < best) best = b, tower = false, bizIdx_ = int(i);
  }
  if (bizIdx_ < 0) return quiet();
  BizLink& L = biz_[size_t(bizIdx_)];
  bizTowerSide_ = tower;
  if (clock_.minutes < L.ready) {
    if (best < 8.f) bizHint_ = "Zestaw dla firmy " + L.firm + " przyjedzie " + dayW(L.ready);
    return quiet();
  }
  const LinkDef* l = linkFind(L.model);
  const DeviceDef* D = l ? bizDev(l->proto) : nullptr;
  if (!D) return quiet();

  const vec3 o = cam_.position, f = cam_.forward();
  auto off = [&](vec3 p, float range) {   // jak daleko celownik mija punkt (duża liczba = poza zasięgiem rąk)
    const float along = glm::dot(p - o, f);
    return along < 0.1f || along > range ? 1e9f : glm::length(p - (o + f * along));
  };
  auto goal = [&](vec3 p) { bizGoal_ = p, bizGoalOn_ = true; };
  float dur = 1.f;
  auto work = [&](vec3 p, float tol, float range, float seconds, int tool, const std::string& text) {
    goal(p);
    if (off(p, range) > tol) return;
    bizDo_ = 1, dur = seconds, bizTool_ = tool, bizText_ = "Przytrzymaj E: " + text;
  };
  auto plug = [&](const std::vector<std::tuple<int, vec3, std::string>>& c, float tol, float range) {   // najbliższe celownikowi wolne gniazdo
    if (c.empty()) return;
    goal(std::get<1>(c[0]));
    float bd = tol;
    for (auto& [bit, p, text] : c)
      if (const float d = off(p, range); d < bd) bd = d, bizDo_ = 2, bizPort_ = bit, bizText_ = "E: " + text, goal(p);
  };

  if (tower) {
    const int st = L.from == "base" ? -1 : siteIndex(L.from);
    const bool here = activeStation_ == st, up = here && (climbing_ || onPlatform());
    const auto& S = map_.base.station;
    if (L.ns == NS_KIT) {
      work(bizKitTower(L) + vec3(0, 0.25f, 0), 0.6f, 2.8f, 1.f, 0, "weź wysięgnik, antenę i kable dla firmy " + L.firm);
    } else if (L.ns < NS_CAB) {
      const LinkAim A = bizAim(L);
      mat4 m = glm::rotate(glm::translate(mat4(1), A.pa), 3.14159265f - glm::radians(A.azA), vec3(0, 1, 0));
      goal(A.pa);
      const float dy = A.pa.y - walk_.pos.y - 1.4f, dist = glm::length(A.pa - o);
      if (!up) {
        if (best < 30.f) bizHint_ = A.pa.y > S.platformH ? std::string("Wejdź na dach: antena idzie na maszt radiolinii") : "Wejdź na wieżę: wysięgnik idzie na wysokość " + metres(A.pa.y - S.ladderBottom.y);
      } else if (dist > 4.8f || (climbing_ && std::abs(dy) > 2.4f)) {
        bizHint_ = onPlatform() && A.pa.y > S.platformH ? std::string("Podejdź do masztu radiolinii na dachu") : onPlatform() ? "Miejsce na antenę jest " + metres(S.platformH - A.pa.y) + " pod pomostem: zejdź kawałek po drabinie" : (dy > 0 ? "Wejdź jeszcze " : "Zejdź jeszcze ") + metres(std::abs(dy));
      } else if (L.ns == NS_ARM) {
        work(A.pa, 0.6f, 4.8f, 5.f, 2, "przykręć wysięgnik do wieży");
      } else if (L.ns == NS_ANT) {
        work(A.pa, 0.6f, 4.8f, 6.f, 2, "powieś antenę na rurze i dokręć śruby");
      } else {
        for (auto& e : linkEnds())   // ta sama antena, którą widać (strona rury zależy od wieży)
          if (glm::length(e.p - A.pa) < 0.05f && e.station == st) {
            m = e.m;
            if (const DeviceDef* q = bizDev(e.proto)) D = q;
          }
        std::vector<std::tuple<int, vec3, std::string>> c;
        for (size_t i = 0; i < D->ports.size() && i < D->portLocal.size(); i++)
          if (!(L.np >> i & 1)) c.push_back({int(i), vec3(m * vec4(D->portLocal[i], 1)), std::string("podłącz ") + cableName(D->ports[i].first)});
        plug(c, 0.35f, 4.8f);
      }
      if (!bizDo_ && bizHint_.empty() && up) bizHint_ = "Spójrz na wysięgnik po stronie firmy (azymut " + std::to_string(int(std::lround(A.azA))) + "°)";
    } else {
      vec3 pan = S.cabPos + vec3(0, 1.2f, 0);
      for (auto& d : S.ddf)
        if (d.id == "ddf.out2") pan = d.pos;
      if (!here) goal(siteTop(L.from));
      else if (climbing_ || walk_.pos.y > S.cabPos.y + 2.5f) goal(S.cabFront + vec3(0, 1.2f, 0)), bizHint_ = "Zejdź z kablami na dół, do szafy stacji";   // na dachu bloku szafa stoi obok
      else if (!cabOpen_) {
        goal(S.cabFront + (S.cabPos - S.cabFront) * 0.5f);
        if (glm::length(xz(S.cabFront) - me) < 4.f && saim_ != SAim::CabDoor) bizHint_ = "Otwórz szafę stacji";
      } else {
        std::vector<std::tuple<int, vec3, std::string>> c;
        for (size_t i = 0; i < D->ports.size() && c.empty(); i++)
          if (const int b = 8 + int(i); (farBits(*D) >> b & 1) && !(L.np >> b & 1)) c.push_back({b, pan, std::string("wepnij w szafie ") + cableName(D->ports[i].first)});
        plug(c, 0.4f, 2.4f);
        if (!bizDo_ && glm::length(xz(S.cabFront) - me) < 3.f) bizHint_ = "Spójrz na panel w szafie, żeby wpiąć kable";
      }
    }
  } else {
    const int fs = fsOf(L);
    const vec3 foot = bizLadderFoot(L), lad = foot + vec3(0, 1.3f, 0);
    const bool on = bizLadder_ == bizIdx_;
    std::string proto;
    const mat4 m = bizFarMat(L, &proto);
    if (const DeviceDef* q = bizDev(proto)) D = q;
    auto high = [&](vec3 p) {   // robota na wysokości: najpierw drabina, potem odpowiednia wysokość
      if (on) {
        const float dy = p.y - o.y;
        if (glm::length(p - o) < 2.3f) return true;
        goal(p);
        bizHint_ = (dy > 0 ? "W: wejdź jeszcze " : "S: zejdź jeszcze ") + metres(std::abs(dy) - 0.6f);
        return false;
      }
      goal(lad);
      if (off(lad, 2.8f) < 0.7f) bizDo_ = 4, bizText_ = "E: wejdź na drabinę";
      else if (best < 6.f) bizHint_ = "Podejdź do drabiny";
      return false;
    };
    auto low = [&]() {
      if (!on) return true;
      goal(bizBoxPt(L, 0, 0, 0.25f));
      bizHint_ = "S: zejdź na dół";
      return false;
    };
    const vec3 ax(L.p.x, 0, L.p.z);
    const vec3 lo = ax - L.out * 0.3f + vec3(0, L.wall - 1.55f, 0), hi = ax - L.out * 0.3f + vec3(0, L.wall - 0.35f, 0);
    if (fs == FS_LADDER) work(bizKitFirm(L) + vec3(0, 0.25f, 0), 0.6f, 2.8f, 2.5f, 0, "rozłóż i postaw drabinę");
    else if (fs == FS_LOW) { if (high(lo)) work(lo, 0.4f, 2.4f, 4.f, 1, "przywierć dolny uchwyt masztu"); }
    else if (fs == FS_HIGH) { if (high(hi)) work(hi, 0.4f, 2.4f, 4.f, 1, "przywierć górny uchwyt masztu"); }
    else if (fs == FS_MAST) { if (high(hi)) work(hi + L.out * 0.3f, 0.45f, 2.4f, 4.f, 2, "wsuń maszt i skręć obejmy"); }
    else if (fs == FS_ANT) { if (high(bizTop(L))) work(bizTop(L), 0.5f, 2.4f, 6.f, 2, "powieś antenę na maszcie i dokręć śruby"); }
    else if (fs == FS_PLUG) {
      if (high(bizTop(L))) {
        std::vector<std::tuple<int, vec3, std::string>> c;
        for (size_t i = 0; i < D->ports.size() && i < D->portLocal.size(); i++)
          if (!(L.fp >> i & 1)) c.push_back({int(i), vec3(m * vec4(D->portLocal[i], 1)), std::string("podłącz ") + cableName(D->ports[i].first)});
        plug(c, 0.3f, 2.6f);
      }
    } else if (fs == FS_BOX) { if (low()) work(bizBoxPt(L, 0, 0, 0.3f), 0.45f, 2.4f, 4.f, 1, "przywierć skrzynkę z zasilaczem i modemem"); }
    else if (fs == FS_WIRE) {
      if (low()) {
        std::vector<std::tuple<int, vec3, std::string>> c;
        for (size_t i = 0; i < D->ports.size(); i++)
          if (const int b = 8 + int(i); (farBits(*D) >> b & 1) && !(L.fp >> b & 1)) {
            const std::string& id = D->ports[i].first;
            const vec2 t = terminal(id);
            c.push_back({b, bizBoxPt(L, t.x, t.y, 0.408f), std::string("wepnij ") + cableName(id) + (id == "dc" ? " do zasilacza" : " do modemu")});
          }
        if (ifOnly(*D) && !(L.fp >> 16 & 1)) c.push_back({16, bizBoxPt(L, -0.030f, -0.066f, 0.408f), "podłącz zasilanie modemu"});
        if (!(L.fp >> 17 & 1)) c.push_back({17, bizBoxPt(L, 0.115f, -0.066f, 0.408f), "wepnij kabel sieciowy do firmy"});
        plug(c, 0.2f, 1.9f);
      }
    } else if (high(bizTop(L))) {
      const vec3 p = bizTop(L);
      goal(p);
      if (off(p, 2.6f) < 0.8f) bizDo_ = 3;
      else bizHint_ = "Spójrz na antenę, żeby ją ustawić";
    }
    if (!bizDo_ && bizHint_.empty() && best < 5.f) bizHint_ = "Spójrz na znacznik";
  }
  {   // kable z jednym końcem w ręku
    const int bits = tower ? L.np : L.fp;
    for (size_t i = 0; i < D->ports.size(); i++) bizCable_ |= D->ports[i].first != "gnd" && (bits >> i & 1) && !(bits >> (8 + i) & 1);
  }

  const bool e = win_.pressed(GLFW_KEY_E) || bizAutoE_, held = win_.down(GLFW_KEY_E) || bizAutoE_;
  const bool hands = holdRope_ < 0 && carrying_.empty();
  if (bizDo_ == 0) return quiet();
  if (e || held) stationUsedE_ = true;
  if (bizDo_ != 1) quiet();
  if (e && !hands) {
    toast("Najpierw odłóż to, co trzymasz");
    return;
  }
  const vec3 snd = bizGoal_;
  if (bizDo_ == 4) {
    if (e) bizLadder_ = bizIdx_, bizLadY_ = 0.3f, walk_.pos = bizLadderFoot(L) + L.out * 0.42f, toast("W / S – góra i dół, E – praca przy elemencie, na który patrzysz");
    return;
  }
  if (bizDo_ == 3) {
    const float step = bizBeam(L) / 4.f, wheel = bizAuto_ && std::abs(L.off) > step * 0.6f ? (bizAutoE_ && frameNo_ % 6 == 0 ? (L.off < 0 ? 1.f : -1.f) : 0.f) : win_.scroll();
    if (wheel != 0) L.off = std::clamp(L.off + (wheel > 0 ? step : -step), -25.f, 25.f), audio::play("klucz", 0.35f, 1.25f, &snd);
    if (bizAuto_ ? bizAutoE_ && std::abs(L.off) <= step * 0.6f : e) {
      if (bizRsl(L) >= bizAim(L).rslDbm - 1.5f) bizOn(L);
      else toast("Sygnał za słaby: kręć kółkiem myszy, aż pasek dojdzie do zielonego pola");
    }
    return;
  }
  if (bizDo_ == 2) {
    if (!e || (bizAuto_ && frameNo_ % 8)) return;
    int& bits = tower ? L.np : L.fp;
    bits |= 1 << bizPort_;
    audio::play("plug", 0.8f, bizPort_ >= 16 ? 1.2f : 0.85f, &snd);
    if (tower && L.ns == NS_PLUG && (bits & allBits(*D)) == allBits(*D)) {
      L.ns = NS_CAB;
      toast("Kable są przy radiu. Zejdź z nimi na dół i wepnij je w szafie");
    } else if (tower && L.ns == NS_CAB && (bits & farBits(*D)) == farBits(*D)) {
      L.ns = NS_DONE, L.near = true;
      toast(L.far ? "Szafa podłączona. Jedź do firmy i ustaw antenę z drabiny" : "Strona wieży gotowa. Teraz firma: " + L.firm + " (" + L.town + ")");
    } else if (!tower && L.fs == FS_PLUG && (bits & allBits(*D)) == allBits(*D)) {
      L.fs = FS_BOX;
      toast("Kable zwisają po maszcie. Zejdź na dół i powieś skrzynkę");
    } else if (!tower && L.fs == FS_WIRE && (bits & boxBits(*D)) == boxBits(*D)) {
      L.fs = FS_DONE, L.far = true;
      toast(L.near ? "Modem ma zasilanie, a sieć wchodzi do budynku. Wejdź na drabinę i ustaw antenę" : "Firma gotowa. Zostaje wieża: " + siteName(L.from));
    }
    return;
  }
  // praca z przytrzymaniem E
  if (!held) {
    quiet();
    bizShow_ = std::max(bizShow_, 0.01f);
    return;
  }
  const float before = bizWork_;
  bizWork_ += dt / dur;
  bizShow_ = std::min(1.f, bizShow_ + dt * 5.f);
  audio::loop("biz", "wiertarka", bizTool_ == 1 ? 0.75f : 0.f, 0.92f + 0.08f * std::sin(bizWork_ * 25.f), &snd);
  if (bizTool_ != 1 && int(before * dur / 0.55f) != int(bizWork_ * dur / 0.55f)) audio::play(bizTool_ == 2 ? "klucz" : "plug", 0.6f, U(0.92f, 1.08f), &snd);
  if (bizWork_ < 1.f) return;
  bizWork_ = 0;
  audio::loop("biz", "wiertarka", 0.f);
  if (tower) {
    L.ns++;
    if (L.ns == NS_ARM) toast("Zestaw masz przy uprzęży. Wejdź z nim po drabinie"), audio::play("box_pick", 0.7f, 1.f, &snd);
    if (L.ns == NS_ANT) toast("Wysięgnik trzyma. Teraz antena");
    if (L.ns == NS_PLUG) toast("Antena wisi. Podłącz kable do radia");
  } else {
    L.fs++;
    if (L.fs == FS_LOW) toast("Drabina stoi. Wejdź na nią i przywierć uchwyty"), audio::play("ladder_1", 0.8f, 0.8f, &snd);
    if (L.fs == FS_MAST) toast("Uchwyty trzymają. Wsuń maszt");
    if (L.fs == FS_ANT) toast("Maszt stoi. Wejdź wyżej i powieś antenę");
    if (L.fs == FS_PLUG) L.off = (U(0, 1) < 0.5f ? -1.f : 1.f) * bizBeam(L) * U(2.2f, 4.5f), toast("Antena wisi. Podłącz kable do radia");
    if (L.fs == FS_WIRE) toast("Skrzynka wisi. Podłącz w niej kable");
  }
}

bool Game::bizToolModel(std::string& proto, mat4& m) const {   // narzędzie w dłoni
  if (bizDo_ != 1 || bizTool_ == 0 || mode_ != Mode::Walk || state_ != State::Playing || inVan_) return false;
  const float w = bizShow_, t = bizWork_ * 60.f;
  m = glm::inverse(cam_.view);
  if (bizTool_ == 1) {
    proto = "rl_wiertarka";
    m = glm::translate(m, vec3(0.17f - 0.05f * w, -0.27f + 0.03f * w + 0.0015f * w * std::sin(t * 7.f), -0.42f - 0.10f * w - 0.03f * w * bizWork_));
    m = glm::rotate(glm::rotate(m, 3.14159265f - 0.10f, vec3(0, 1, 0)), -0.05f, vec3(1, 0, 0));
  } else {
    proto = "rl_klucz";
    m = glm::translate(m, vec3(0.10f - 0.04f * w, -0.10f + 0.03f * w, -0.50f - 0.05f * w));
    m = glm::rotate(glm::rotate(m, 0.65f + 0.38f * w * std::sin(t), vec3(0, 0, 1)), 3.14159265f - 0.25f, vec3(0, 1, 0));
  }
  return true;
}

// ------------------------------------------------------------------ ekran

void Game::drawBizHud() {
  const vec2 S = ui_.size;
  if (panel_ != Interact::None || inVan_ || bizIdx_ < 0 || bizIdx_ >= int(biz_.size())) return;
  const BizLink& L = biz_[size_t(bizIdx_)];
  if (bizGoalOn_ && L.state == 1) {   // znacznik: co i gdzie teraz zrobić
    const vec3 t = bizGoal_;
    const float d = glm::length(xz(t) - xz(walk_.pos)), full = glm::length(t - cam_.position);
    vec2 q;
    float dep;
    const bool close = full < 9.f;
    const std::string txt = (bizTowerSide_ ? "Wieża: " + siteName(L.from) : L.firm) + " · " + (d < 1000 ? std::to_string(int(d)) + " m" : kmS(d));
    if (cam_.project(t, S, q, dep) && q.x > ui_.s(60) && q.x < S.x - ui_.s(60) && q.y > ui_.s(90) && q.y < S.y - ui_.s(60)) {
      const float r = ui_.s(close ? 7.f : 9.f);
      const vec4 c = bizDo_ ? vec4(0.4f, 0.9f, 0.5f, 1) : theme::accent2;
      ui_.rect(Rect{q.x - r, q.y - r, 2 * r, 2 * r}, vec4(0.05f, 0.07f, 0.1f, close ? 0.25f : 0.6f), r, ui_.s(2), c);
      if (!close) ui_.textShadowed(vec2(q.x, q.y + ui_.s(12)), txt, Font::Bold, 13, c, Align::Center);
    } else {
      const vec3 f = cam_.forward(), rg = glm::normalize(glm::cross(f, vec3(0, 1, 0)));
      const bool right = glm::dot(t - cam_.position, rg) > 0;
      const std::string s = close ? std::string("Tu jest następny krok") : txt;
      const float w = ui_.measure(s, Font::Bold, 13).x;
      const Rect r{right ? S.x - w - ui_.s(64) : ui_.s(20), S.y * 0.47f, w + ui_.s(44), ui_.s(32)};
      ui_.glass(r, ui_.s(9));
      ui_.text(vec2(r.x + r.w / 2, r.y + ui_.s(8)), (right ? "" : "‹ ") + s + (right ? " ›" : ""), Font::Bold, 13, theme::accent2, Align::Center);
    }
    // lista kroków, gdy jesteśmy na miejscu
    if (glm::length(xz(bizTowerSide_ ? siteTop(L.from) : L.p) - xz(walk_.pos)) < 30.f) {
      const auto v = bizSteps(L, bizTowerSide_);
      const std::string h = (bizTowerSide_ ? "Wieża: łącze dla firmy " : "Montaż: ") + L.firm;
      float w = ui_.measure(h, Font::Bold, 13).x;
      for (auto& s : v) w = std::max(w, ui_.measure(s.first, Font::SemiBold, 13).x + ui_.s(24));
      const Rect r{ui_.s(20), S.y * 0.20f, w + ui_.s(36), ui_.s(46 + 23 * float(v.size()))};
      ui_.glass(r, ui_.s(12));
      ui_.text(vec2(r.x + ui_.s(18), r.y + ui_.s(12)), h, Font::Bold, 13, theme::text);
      for (size_t i = 0; i < v.size(); i++) {
        const float y = r.y + ui_.s(37 + 23 * float(i)), k = ui_.s(9);
        const vec4 c = v[i].second == 2 ? vec4(0.4f, 0.9f, 0.5f, 1) : v[i].second == 1 ? theme::accent : theme::textFaint;
        ui_.rect(Rect{r.x + ui_.s(19), y + ui_.s(4), k, k}, v[i].second == 2 ? c : vec4(0), k / 2, ui_.s(1.5f), c);
        ui_.text(vec2(r.x + ui_.s(42), y), v[i].first, v[i].second == 1 ? Font::SemiBold : Font::Medium, 13, v[i].second == 1 ? theme::text : theme::textDim);
      }
    }
  }
  if (!bizHint_.empty() && bizDo_ == 0 && saim_ == SAim::None && gateAim_ < 0) {
    const vec2 m = ui_.measure(bizHint_, Font::SemiBold, 14);
    const Rect r{S.x / 2 - m.x / 2 - ui_.s(18), S.y * 0.60f, m.x + ui_.s(36), ui_.s(40)};
    ui_.glass(r, ui_.s(12));
    ui_.text(vec2(S.x / 2, r.y + (r.h - m.y) / 2), bizHint_, Font::SemiBold, 14, theme::text, Align::Center);
  }
  if (bizDo_ == 0) return;
  if (bizDo_ != 3) {
    const vec2 m = ui_.measure(bizText_, Font::SemiBold, 15);
    const bool bar = bizDo_ == 1;
    const Rect r{S.x / 2 - m.x / 2 - ui_.s(20), S.y * 0.60f, m.x + ui_.s(40), ui_.s(bar ? 54 : 40)};
    ui_.glass(r, ui_.s(12));
    ui_.text(vec2(S.x / 2, r.y + ui_.s(10)), bizText_, Font::SemiBold, 15, theme::text, Align::Center);
    if (!bar) return;
    const Rect b{r.x + ui_.s(16), r.y + ui_.s(38), r.w - ui_.s(32), ui_.s(6)};
    ui_.rect(b, vec4(1, 1, 1, 0.15f), ui_.s(3));
    if (bizWork_ > 0.005f) ui_.rect(Rect{b.x, b.y, b.w * std::min(bizWork_, 1.f), b.h}, theme::accent, ui_.s(3));
    return;
  }
  // miernik poziomu odbioru
  const float top = bizAim(L).rslDbm, now = bizRsl(L), lo = top - 45.f;
  const bool good = now >= top - 1.5f;
  const Rect r{S.x / 2 - ui_.s(210), S.y * 0.58f, ui_.s(420), ui_.s(112)};
  ui_.glass(r, ui_.s(14));
  ui_.text(vec2(r.x + ui_.s(20), r.y + ui_.s(12)), "Ustawianie anteny na BTS", Font::Bold, 15, theme::text);
  ui_.text(vec2(r.x + r.w - ui_.s(20), r.y + ui_.s(12)), std::to_string(int(std::lround(now))) + " dBm", Font::Bold, 15, good ? vec4(0.4f, 0.9f, 0.5f, 1) : theme::accent, Align::Right);
  const Rect b{r.x + ui_.s(20), r.y + ui_.s(44), r.w - ui_.s(40), ui_.s(16)};
  ui_.rect(b, vec4(1, 1, 1, 0.12f), ui_.s(4));
  const float g0 = (top - 1.5f - lo) / (top + 1.f - lo);
  ui_.rect(Rect{b.x + b.w * g0, b.y, b.w * (1.f - g0), b.h}, vec4(0.3f, 0.8f, 0.4f, 0.55f), ui_.s(4));
  ui_.rect(Rect{b.x, b.y, b.w * std::clamp((now - lo) / (top + 1.f - lo), 0.02f, 1.f), b.h}, good ? vec4(0.4f, 0.9f, 0.5f, 1) : theme::accent, ui_.s(4));
  ui_.text(vec2(r.x + r.w / 2, r.y + ui_.s(76)), good ? "E: dokręć śruby i uruchom łącze" : "Kółko myszy: obracaj antenę i szukaj najsilniejszego sygnału", Font::SemiBold, 13, theme::textDim, Align::Center);
}

// ------------------------------------------------------------------ anteny i kable w trakcie i po montażu

void Game::bizEnds(std::vector<LinkEnd>& out) const {   // anteny na obu końcach (razem z radioliniami stacji)
  for (auto& L : biz_) {
    if (L.state < 1) continue;
    const LinkDef* l = linkFind(L.model);
    if (!l) continue;
    const int ns = nsOf(L), fs = fsOf(L);
    if (ns > NS_ARM) {
      const LinkAim A = bizAim(L);
      LinkEnd q;
      q.station = L.from == "base" ? -1 : siteIndex(L.from);
      q.p = A.pa, q.top = A.ma.lo, q.hi = A.ma.hi, q.leg = A.ma.leg;
      q.m = glm::rotate(glm::translate(mat4(1), q.p), 3.14159265f - glm::radians(A.azA), vec3(0, 1, 0));
      q.proto = "rl_rura";   // sam wysięgnik czeka na antenę
      if (ns > NS_ANT) {
        q.proto = l->proto;
        q.m = glm::rotate(q.m, -glm::radians(A.elA), vec3(1, 0, 0));
        const vec3 to0 = (q.top + q.hi) * 0.5f - q.p;
        if (glm::dot(vec3(to0.x, 0, to0.z), vec3(q.m[0])) > 0 && map_.meshes.count(q.proto + "_lewa")) q.proto += "_lewa";
        if (const DeviceDef* D = bizDev(q.proto); D && ns < NS_DONE) {
          q.wires = 0;
          for (size_t i = 0; i < D->ports.size(); i++) q.wires |= (L.np >> (D->ports[i].first == "gnd" ? i : i + 8) & 1) << i;
        }
      }
      out.push_back(q);
    }
    if (fs > FS_ANT) {
      LinkEnd q;
      q.station = -100;
      q.p = q.top = q.hi = bizTop(L);
      q.m = bizFarMat(L, &q.proto);
      out.push_back(q);
    }
  }
}

mat4 Game::bizWall(const BizLink& L, float y, float side) const {   // układ ściany: przód (+Z) od budynku
  const vec3 lat(L.out.z, 0, -L.out.x);
  return glm::rotate(glm::translate(mat4(1), vec3(L.p.x, y, L.p.z) + lat * side), std::atan2(L.out.x, L.out.z), vec3(0, 1, 0));
}

void Game::bizRopes(std::vector<Rope>& out) const {
  auto Y = [](vec3 p, float y) { return vec3(p.x, y, p.z); };
  auto put = [&](int type, std::vector<vec3> key, bool smooth = true) {
    Rope r;
    r.type = type, r.color = 4, r.routed = true, r.longCable = type != 7;
    r.p = smooth ? smoothBiz(key) : key;
    r.prev = r.p;
    out.push_back(r);
  };
  auto kind = [](const std::string& id) { return id == "opt" ? 4 : id == "dc" ? 6 : 5; };
  for (auto& L : biz_) {
    if (L.state < 1) continue;
    const LinkDef* l = linkFind(L.model);
    if (!l) continue;
    const vec3 hand = handPos();
    // wieża: kabel z radia po drabince kablowej do dłoni (wpięty w szafie układa się sam – updateLinkRopes)
    if (const int ns = nsOf(L), st = L.from == "base" ? -1 : siteIndex(L.from); (ns == NS_PLUG || ns == NS_CAB) && st == activeStation_) {
      const auto& S = map_.base.station;
      std::vector<LinkEnd> ends;
      bizEnds(ends);
      const LinkAim A = bizAim(L);
      for (auto& e : ends) {
        if (e.station != st || glm::length(e.p - A.pa) > 0.05f || S.cableRoute.size() < 6) continue;
        const DeviceDef* D = bizDev(e.proto);
        if (!D) continue;
        const vec3 lo = S.cableRoute[4], hi = S.cableRoute[5], dn = -glm::normalize(vec3(e.m[1]));
        const vec3 arm = e.p + vec3(0, -0.485f, 0), leg = glm::mix(arm, Y(e.top, arm.y), 0.85f), rad = glm::normalize(vec3(lo.x - A.ma.lo.x, 0, lo.z - A.ma.lo.z) + vec3(1e-5f, 0, 0));
        int k = 0;
        for (size_t i = 0; i < D->ports.size() && i < D->portLocal.size(); i++) {
          if (D->ports[i].first == "gnd" || !(L.np >> i & 1) || (L.np >> (8 + i) & 1)) continue;
          const vec3 at = vec3(e.m * vec4(D->portLocal[i], 1)), sh(0.02f * float(k), 0, 0.02f * float(k));
          std::vector<vec3> key{at, at + dn * 0.14f, arm + sh, leg + sh};
          const bool near = glm::length(xz(hand) - xz(lo)) < 14.f;
          const vec3 end = near ? hand - vec3(0, 0.05f * float(k), 0) : Y(lo + rad * 0.5f, S.ladderBottom.y + 0.05f);
          const float t = std::clamp((leg.y - 0.35f - lo.y) / std::max(hi.y - lo.y, 0.1f), 0.f, 1.f);
          if (const vec3 a = glm::mix(lo, hi, t) + sh + rad * 0.06f; end.y < a.y - 0.6f) {   // zejście po drabince do wysokości gracza
            const float y1 = std::max(end.y + 0.5f, lo.y), u = std::clamp((y1 - lo.y) / std::max(hi.y - lo.y, 0.1f), 0.f, 1.f);
            const vec3 b = glm::mix(lo, hi, u) + sh + rad * 0.06f;
            const int n = std::max(1, int(glm::length(b - a) / 1.6f));
            for (int q = 0; q <= n; q++) key.push_back(glm::mix(a, b, float(q) / float(n)));
          }
          sag(key, end, S.ladderBottom.y + 0.03f);
          put(kind(D->ports[i].first), key);
          k++;
        }
      }
    }
    // firma: od anteny po maszcie i ścianie do skrzynki
    const int fs = fsOf(L);
    if (fs < FS_PLUG || glm::length(bizTop(L) - cam_.position) > 260.f) continue;
    std::string proto;
    const mat4 m = bizFarMat(L, &proto);
    const DeviceDef* Dp = bizDev(proto);
    if (!Dp) continue;
    const DeviceDef& D = *Dp;
    const int bits = fs == FS_DONE ? -1 : L.fp;
    const vec3 pb = bizTop(L), dn = -glm::normalize(vec3(m[1])), lat(L.out.z, 0, -L.out.x);
    const float ground = map_.heightAt(L.p.x, L.p.z), box = ground + 1.55f;
    const bool close = glm::length(L.p - cam_.position) < 16.f;
    int k = 0;
    for (size_t i = 0; i < D.ports.size() && i < D.portLocal.size(); i++) {
      if (!(bits >> i & 1)) continue;
      const std::string& id = D.ports[i].first;
      const vec3 at = vec3(m * vec4(D.portLocal[i], 1));
      if (id == "gnd") {
        const vec3 e = pb + vec3(0, -0.45f, 0);
        put(7, {at, at + dn * 0.05f, glm::mix(at, e, 0.6f) + vec3(0, -0.05f, 0), e}, false);
        continue;
      }
      const float x = 0.016f - 0.022f * float(k), low = L.wall - 1.95f;
      const vec3 mast = L.p - L.out * 0.047f + lat * x, wall = L.p - L.out * 0.437f + lat * x;
      std::vector<vec3> key{at, at + dn * 0.14f, Y(glm::mix(at, mast, 0.75f), pb.y - 0.62f), Y(mast, pb.y - 0.85f)};
      const float top = pb.y - 0.85f, end = std::min(low + 0.12f, top - 0.2f);
      for (int q = 1; q <= int((top - end) / 0.8f); q++) key.push_back(Y(mast, top - 0.8f * float(q)));
      key.push_back(Y(mast, end));
      if (!(bits >> (8 + i) & 1)) {   // drugi koniec w ręku albo zwinięty pod ścianą
        const vec3 to = glm::length(xz(hand) - xz(L.p)) < 6.f ? hand - vec3(0, 0.05f * float(k), 0) : Y(L.p + L.out * 0.5f + lat * (0.3f + x), ground + 0.03f);
        while (key.size() > 3 && key.back().y < to.y + 0.15f) key.pop_back();
        sag(key, to, ground + 0.02f);
        put(kind(id), key);
        k++;
        continue;
      }
      key.push_back(Y(wall, end - 0.28f));
      if (end - 0.4f > box - 0.4f) key.push_back(Y(wall, box - 0.36f));
      const float gx = k ? 0.f : -0.06f;   // dławik od spodu skrzynki
      const vec3 gl = bizBoxPt(L, gx, 0, 0.35f);
      key.push_back(Y(glm::mix(wall, gl, 0.45f), box - 0.50f));
      key.push_back(Y(gl, box - 0.40f));
      key.push_back(Y(gl, box - 0.27f));
      if (close) {   // w środku: listwą do gniazda modemu albo zasilacza
        const vec2 t = terminal(id);
        key.push_back(bizBoxPt(L, gx, -0.20f, 0.36f));
        key.push_back(bizBoxPt(L, glm::mix(gx, t.x, 0.35f), -0.140f, 0.405f));
        key.push_back(bizBoxPt(L, t.x, -0.115f, 0.408f));
        key.push_back(bizBoxPt(L, t.x, t.y, 0.408f));
      }
      put(kind(id), key);
      k++;
    }
    if (fs < FS_WIRE || !close) continue;
    if (!ifOnly(D) || (bits >> 16 & 1)) put(2, {bizBoxPt(L, -0.110f, -0.070f, 0.408f), bizBoxPt(L, -0.110f, -0.100f, 0.404f), bizBoxPt(L, -0.030f, -0.100f, 0.404f), bizBoxPt(L, -0.030f, -0.066f, 0.408f)});
    if (bits >> 17 & 1)   // kabel sieciowy: przez dławik i ścianę do budynku
      put(0, {bizBoxPt(L, 0.115f, -0.064f, 0.408f), bizBoxPt(L, 0.115f, -0.165f, 0.396f), bizBoxPt(L, -0.115f, -0.185f, 0.375f), bizBoxPt(L, -0.12f, -0.23f, 0.35f), bizBoxPt(L, -0.12f, -0.36f, 0.35f),
              bizBoxPt(L, -0.12f, -0.44f, 0.39f), bizBoxPt(L, -0.12f, -0.45f, 0.47f)});
  }
}

// ------------------------------------------------------------------ test: montaż przechodzi się sam

void Game::bizAutopilot() {   // BIZ_AUTO=1: gracz przenosi się tam, gdzie pracuje, patrzy na znacznik i trzyma E; BIZ_STOP=n<krok>|f<krok>: przed tym krokiem tylko patrzy
  static const char* stop = std::getenv("BIZ_STOP");
  bizAutoE_ = false;
  if (biz_.empty() || frameNo_ < 16) return;
  BizLink& L = biz_[0];
  if (L.state != 1) return;
  const bool tower = !L.near;
  const int step = tower ? nsOf(L) : fsOf(L), st = L.from == "base" ? -1 : siteIndex(L.from);
  static int last = -1, since = 0;
  if (const int k = step + (tower ? 0 : 100); k != last) last = k, since = frameNo_, LOG("biz auto: %s krok %d, klatka %d", tower ? "wieża" : "firma", step, frameNo_);
  const auto& S = map_.base.station;
  if (tower) {
    if (activeStation_ != st) activateStation(st, true);
    const vec3 g = step == NS_KIT ? bizKitTower(L) + vec3(0, 0.25f, 0) : bizAim(L).pa;
    const bool roof = g.y > S.platformH && step > NS_KIT;   // dach bloku: bez drabiny, obok masztu
    climbing_ = step > NS_KIT && step < NS_CAB && !roof;
    if (climbing_) climbS_ = std::clamp((g.y - 1.4f - S.ladderBottom.y) / (S.ladderTop.y - S.ladderBottom.y), 0.f, 1.f);
    else if (roof && step < NS_CAB) walk_.pos = vec3(g.x + 1.3f, S.platformH, g.z + 0.6f);
    else walk_.pos = step == NS_KIT ? vec3(g.x, bizKitTower(L).y, g.z) + glm::normalize(vec3(S.ladderBottom.x - g.x, 0, S.ladderBottom.z - g.z)) * 1.2f : vec3(S.cabFront.x, wq_.groundHeight(S.cabFront.x, S.cabFront.z, S.cabPos.y + 1.f), S.cabFront.z);
    if (step == NS_CAB) cabOpen_ = true;
  } else {
    const bool high = step != FS_LADDER && step != FS_BOX && step != FS_WIRE;
    const float y = step == FS_LOW ? L.wall - 1.55f : step == FS_HIGH || step == FS_MAST ? L.wall - 0.35f : bizTop(L).y;
    if (high) bizLadder_ = 0, bizLadY_ = std::max(y - 1.5f - bizLadderFoot(L).y, 0.4f), walk_.pos = bizLadderFoot(L) + L.out * 0.42f + vec3(0, bizLadY_, 0);
    else {
      bizLadder_ = -1;
      const vec3 lat(L.out.z, 0, -L.out.x), q = step == FS_LADDER ? bizKitFirm(L) + L.out * 1.2f : L.p + lat * BIZ_BOX + L.out * 0.75f;
      walk_.pos = vec3(q.x, map_.heightAt(q.x, q.z), q.z);
    }
  }
  if (frameNo_ > since + 2) {
    const vec3 eye = walk_.pos + vec3(0, walk_.eyeHeight, 0), d = glm::normalize(bizGoal_ - eye + vec3(1e-4f, 0, 0));
    walk_.yaw = std::atan2(-d.x, -d.z), walk_.pitch = std::asin(std::clamp(d.y, -0.99f, 0.99f));
  }
  const bool hold = stop && (stop[0] == 'n') == tower && std::atoi(stop + 1) == step;
  bizAutoE_ = frameNo_ > since + 6 && (!hold || (std::getenv("BIZ_HALF") && bizWork_ < 0.5f && step != NS_CAB && !(tower && step == NS_PLUG)));
}
