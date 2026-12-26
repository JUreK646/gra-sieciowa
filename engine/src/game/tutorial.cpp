// Poradnik na start: jak podłączyć internet w garażu i uruchomić stację pod wieżą.
// Kroki zaliczają się same po spełnieniu warunku; znacznik pokazuje, dokąd iść.

#include "game/game.h"
#include <GLFW/glfw3.h>
#include <cmath>

namespace {
struct Step {
  const char* title;
  const char* desc;
};
const Step STEPS[] = {
    {"Zejdź na ziemię", "Naciśnij V, aby wyjść z widoku operatora i chodzić po bazie (WASD, mysz)."},
    {"Otwórz garaż", "Podejdź do zielonej bramy blaszaka i naciśnij E."},
    {"Otwórz szafę serwerową", "W garażu, przy tylnej ścianie po prawej, stoi szafa z perforowanymi drzwiami. Podejdź i naciśnij E."},
    {"Weź patchcord", "Na półce na lewej ścianie garażu leży pudełko z kablami. Spójrz na nie i naciśnij E – koniec kabla będzie w ręce."},
    {"Podłącz internet do routera", "Wyceluj kropką w gniazdo LAN modułu NordaNet CPE (górne, niebieskie urządzenie) i naciśnij E. Potem chwyć wolny koniec kabla (E) i wepnij go w gniazdo WAN routera Teletronik. Z albo PPM – przybliżenie."},
    {"Internet w biurze", "Weź drugi patchcord i połącz router (LAN 0) z gniazdem „1 BIURO” na panelu krosowym. Komputer przy biurku dostanie internet."},
    {"Otwórz szafę stacji", "Wyjdź na plac. Pod wieżą stoi szara szafa zewnętrzna – podejdź i otwórz ją (E)."},
    {"Zamontuj sprzęt", "Przy lewej ścianie garażu stoją 4 kartony: BBU, prostownik, moduł transmisji i akumulatory. Podnieś karton (E), zanieś do szafy stacji i wyceluj w puste miejsce – E montuje. Dwa kartony po prawej to zapasowe przełączniki do szafy w garażu (na później)."},
    {"Pociągnij kabel do wieży", "Weź koniec kabla z bębna na placu (E) i wepnij go w gniazdo LAN 1 routera w garażu. Wróć do bębna, odetnij kabel (E) i zanieś drugi koniec do gniazda DDF „Do garażu” w szafie stacji."},
    {"Transmisja do BBU", "Patchcordami połącz DDF „Wyjście 1” z modułem transmisji („Linia”), a moduł („E1 do BBU”) z gniazdem E1 w BBU."},
    {"Prąd z bazy (230 V)", "Prostownik w szafie stacji zasila się z sieci bazy. Weź przewód z czarnego bębna bliżej garażu (E), wepnij wtyczkę CEE w niebieskie gniazdo rozdzielnicy na prawej ścianie garażu, wróć do bębna, odetnij (E) i zanieś drugi koniec do wejścia „230 V AC” prostownika."},
    {"Zasilanie BBU −48 V", "Połącz prostownik („Wyjście −48 V A”) z BBU („Zasilanie −48 V”) oraz akumulatory („Zaciski DC”) z prostownikiem („Akumulatory”). Kabel w zaciskach staje się przewodem zasilającym."},
    {"Wciągnij i zamontuj RRU", "Przy wieży stoją 3 kartony z RRU i 3 długie z antenami. Zanieś karton RRU do haka wciągarki (E – zaczep), wejdź po drabinie na podest, kręć korbą (E), odczep karton z haka i zamontuj RRU na dolnej części masztu sektora. Powtórz dla 3 sektorów."},
    {"Wciągnij i zamontuj anteny", "Tak samo wciągnij 3 anteny i zamontuj je na masztach nad RRU. Każdy maszt to jeden sektor (A, B, C) skierowany w inną stronę. Celując w antenę, kółkiem myszy ustawisz tilt."},
    {"Światłowody CPRI", "Weź koniec światłowodu z żółtego bębna przy szafie (E), wejdź z nim na wieżę i wepnij w gniazdo CPRI na spodzie RRU. Zejdź, odetnij przy bębnie (E) i wepnij drugi koniec w CPRI 0/1/2 w BBU. Po jednym na sektor."},
    {"Zasilanie RRU −48 V", "Z czarnego bębna przy szafie poprowadź kabel DC: wejście zasilania na spodzie RRU ↔ wyjście „RRU 1/2/3” prostownika. Po jednym na sektor."},
    {"Jumpery RF", "Na podeście leży torba z jumperami. Połącz RRU „ANT 0” z wejściem anteny 790–960 MHz +45° i „ANT 1” z −45° (czerwone pierścienie). Niebieskie wejścia 1710–2690 MHz zostaw na UMTS/LTE."},
    {"Ułóż kable na drabince", "Kable zwisają luźno z podestu. Podejdź do dołu drabinki kablowej przy wieży (albo na podeście) i naciśnij E – kable zostaną ułożone na moście i drabince oraz przymocowane obejmami."},
    {"Stacja gotowa – teraz pomiary PEM", "Trzy sektory GSM 900 są gotowe do pracy. Zanim zaczną nadawać, zgłoś stację w programie SI2PEM na komputerze w biurze – "
                                          "laboratorium przyjedzie w 4–8 dni i zmierzy pole elektromagnetyczne (czekając, przyspiesz czas klawiszem 4). "
                                          "Kolejne anteny, wieże i radiolinie kupisz w Hurtowni."},
};
constexpr int NSTEPS = int(sizeof(STEPS) / sizeof(STEPS[0]));

std::vector<std::string> wrap(UI& ui, const std::string& text, Font f, float px, float width) {
  std::vector<std::string> lines;
  std::string cur, word;
  auto flush = [&]() {
    if (word.empty()) return;
    std::string test = cur.empty() ? word : cur + " " + word;
    if (ui.measure(test, f, px).x > width && !cur.empty()) {
      lines.push_back(cur);
      cur = word;
    } else {
      cur = test;
    }
    word.clear();
  };
  for (char c : text) {
    if (c == ' ') flush();
    else word += c;
  }
  flush();
  if (!cur.empty()) lines.push_back(cur);
  return lines;
}
}  // namespace

bool Game::tutorialCheck(int step) const {
  NetState ns = computeNetwork();
  StationState st = stationState();
  bool anyPatch = false;
  for (auto& r : ropes_)
    if (r.type != 1) anyPatch = true;
  switch (step) {
    case 0: return mode_ == Mode::Walk;
    case 1: return doorOpen_;
    case 2: return rackOpen_;
    case 3: return anyPatch || ns.rackInternet;
    case 4: return ns.rackInternet;
    case 5: return ns.office;
    case 6: return cabOpen_ || st.installed == st.total;
    case 7: return st.installed == st.total && st.total > 0;
    case 8: return ns.tower;
    case 9: return st.transmission;
    case 10: return st.ac;
    case 11: return st.power && st.battery;
    case 12:
    case 13: {
      int n = 0;
      for (int k = 0; k < 3; k++) n += step == 12 ? ns.sec[k].rru : ns.sec[k].ant;
      return n == 3;
    }
    case 14: return ns.sec[0].cpri && ns.sec[1].cpri && ns.sec[2].cpri;
    case 15: return ns.sec[0].power && ns.sec[1].power && ns.sec[2].power;
    case 16:
      for (int k = 0; k < 3; k++)
        if (!ns.sec[k].rf || !ns.sec[k].diversity) return false;
      return true;
    case 17: return ns.towerCablesLaid;
    default: return false;
  }
}

bool Game::tutorialTarget(int step, vec3& out) const {
  const auto& S = map_.base.station;
  auto port = [&](const std::string& k) { return portWorld(k, out); };
  auto plugged = [&](const std::string& k) { return portBusy(k); };
  switch (step) {
    case 0:
    case 1: out = map_.base.door - vec3(0, 0.9f, 0); return true;
    case 2: out = map_.base.rack; return true;
    case 3: out = S.patchSource; return true;
    case 4: return plugged("cpe.lan") ? port("router.wan") : port("cpe.lan");
    case 5: return plugged("router.lan0") ? port("patch.office") : port("router.lan0");
    case 6: out = S.cabFront; return true;
    case 7:
      if (!carrying_.empty()) { out = S.cabFront; return true; }
      for (auto& [id, pos] : floorItems_) {
        const DeviceDef* dd = deviceDef(id);
        if (dd && dd->category != "switch") { out = pos + vec3(0, 0.2f, 0); return true; }
      }
      out = S.cabFront;
      return true;
    case 8: {
      bool atDrum = false, longRope = false;
      for (auto& r : ropes_)
        if (r.type == 1) {
          longRope = true;
          if (r.b.att == 3) atDrum = true;
        }
      if (!longRope) { out = S.drum; return true; }
      if (atDrum) {
        bool garagePlugged = false;
        for (auto& r : ropes_)
          if (r.type == 1 && r.a.att == 2) garagePlugged = true;
        if (!garagePlugged) return port("router.lan1");
        out = S.drum;
        return true;
      }
      return port("ddf.garage");
    }
    case 9: return plugged("tx.line") ? port("bbu.e1") : port("tx.line");
    case 10: {
      int acRope = -1;
      for (int i = 0; i < int(ropes_.size()); i++)
        if (ropes_[i].type == 3) acRope = i;
      if (acRope < 0) { out = S.drumAC; return true; }
      const Rope& r = ropes_[acRope];
      if (r.b.att == 3) {
        if (r.a.att != 2) return port("panel.ac1");
        out = S.drumAC;
        return true;
      }
      return port(plugged("panel.ac1") ? "psu.ac" : "panel.ac1");
    }
    case 11: return plugged("bbu.pwr") ? port("battery.dc") : port("bbu.pwr");
    case 12:
    case 13: {
      std::string cat = step == 12 ? "rru" : "antenna";
      const DeviceDef* cd = carrying_.empty() ? nullptr : deviceDef(carrying_);
      if (cd && cd->category == cat) {
        if (onPlatform()) {
          for (size_t i = 0; i < S.slots.size(); i++)
            if (S.slots[i].tower && S.slots[i].accepts == cat && slotDevice_[i].empty()) {
              out = S.slots[i].origin + vec3(0, cat == "antenna" ? 0.6f : 0.24f, 0);
              return true;
            }
        }
        out = hookPos();
        return true;
      }
      if (!hoistItem_.empty()) {
        if (hoistT_ > 0.5f && onPlatform()) { out = hookPos(); return true; }
        out = hoistT_ > 0.5f ? hookPos() : S.hoistWinch;
        if (!onPlatform() && hoistT_ < 0.5f) out = S.ladderBottom + vec3(0, 1.2f, 0);
        return true;
      }
      for (auto& [id, pos] : floorItems_) {
        const DeviceDef* dd = deviceDef(id);
        if (dd && dd->category == cat) { out = pos + vec3(0, 0.3f, 0); return true; }
      }
      return false;
    }
    case 14:
    case 15: {
      NetState ns = computeNetwork();
      int rt = step == 14 ? 4 : 6;
      vec3 drum = step == 14 ? S.drumFiber : S.drumDC;
      for (int k = 0; k < 3; k++) {
        const auto& sc = ns.sec[k];
        if (!sc.rru || (step == 14 ? sc.cpri : sc.power)) continue;
        std::string rk = sc.rruId + (step == 14 ? ".cpri" : ".dc");
        std::string ck = step == 14 ? "bbu.cpri" + std::to_string(k) : "psu.rru" + std::to_string(k + 1);
        for (auto& r : ropes_) {
          if (r.type != rt) continue;
          if (r.b.att == 3) return (r.a.att == 2) ? (out = drum, true) : port(rk);
          if ((r.a.att == 2 && r.a.port == rk) || (r.b.att == 2 && r.b.port == rk)) return port(ck);
        }
        out = drum;
        return true;
      }
      return false;
    }
    case 16: {
      NetState ns = computeNetwork();
      if (holdRope_ < 0) { out = S.jumperSource; return true; }
      for (int k = 0; k < 3; k++) {
        const auto& sc = ns.sec[k];
        if (!sc.rru || !sc.ant) continue;
        if (!sc.rf) return plugged(sc.rruId + ".ant1") ? port(sc.antId + (era_ == 0 ? ".lb1" : ".hb1")) : port(sc.rruId + ".ant1");
        if (!sc.diversity) return plugged(sc.rruId + ".ant2") ? port(sc.antId + (era_ == 0 ? ".lb2" : ".hb2")) : port(sc.rruId + ".ant2");
      }
      return false;
    }
    case 17:
      if (S.cableRoute.size() < 6) return false;
      out = onPlatform() ? S.cableRoute[5] : S.cableRoute[4];
      return true;
    default: return false;
  }
}

std::vector<std::string> Game::tutorialPorts(int step) const {
  std::vector<std::pair<std::string, std::string>> pairs;
  switch (step) {
    case 4: pairs = {{"cpe.lan", "router.wan"}}; break;
    case 5: pairs = {{"router.lan0", "patch.office"}}; break;
    case 8: pairs = {{"router.lan1", "ddf.garage"}}; break;
    case 9: pairs = {{"ddf.out1", "tx.line"}, {"tx.e1", "bbu.e1"}}; break;
    case 10: pairs = {{"panel.ac1", "psu.ac"}}; break;
    case 11: pairs = {{"psu.dc1", "bbu.pwr"}, {"battery.dc", "psu.bat"}}; break;
    case 14:
    case 15:
    case 16: {
      NetState ns = computeNetwork();
      for (int k = 0; k < 3; k++) {
        const auto& sc = ns.sec[k];
        if (!sc.rru) continue;
        if (step == 14) pairs.push_back({sc.rruId + ".cpri", "bbu.cpri" + std::to_string(k)});
        if (step == 15) pairs.push_back({sc.rruId + ".dc", "psu.rru" + std::to_string(k + 1)});
        if (step == 16 && sc.ant) {
          pairs.push_back({sc.rruId + ".ant1", sc.antId + (era_ == 0 ? ".lb1" : ".hb1")});
          pairs.push_back({sc.rruId + ".ant2", sc.antId + (era_ == 0 ? ".lb2" : ".hb2")});
        }
      }
      if (pairs.empty()) return {};
      break;
    }
    default: return {};
  }
  std::vector<std::string> out;
  // drugi koniec trzymanego kabla już wpięty → świeci tylko jego para
  if (holdRope_ >= 0 && holdRope_ < int(ropes_.size())) {
    const Rope& r = ropes_[holdRope_];
    const RopeEnd& other = holdEnd_ == 0 ? r.b : r.a;
    if (other.att == 2)
      for (auto& [a, b] : pairs) {
        if (other.port == a) out.push_back(b);
        if (other.port == b) out.push_back(a);
      }
    if (!out.empty()) return out;
  }
  for (auto& [a, b] : pairs)
    if (!ropeBetween(a, b)) {
      out.push_back(a);
      out.push_back(b);
    }
  if (out.empty()) out.push_back("-");   // krok gotowy – nic nie świeci
  return out;
}

void Game::toggleWiring() {
  wiringOpen_ = !wiringOpen_;
  if (mode_ == Mode::Walk) win_.setCursorCaptured(!wiringOpen_);
}

void Game::updateTutorial(float dt) {
  if (state_ == State::Playing && !tutWelcome_ && win_.pressed(GLFW_KEY_J)) toggleWiring();
  if (!tutOn_ || tutWelcome_ || state_ != State::Playing) return;
  if (win_.pressed(GLFW_KEY_T)) tutHidden_ = !tutHidden_;
  if (tutStep_ < NSTEPS - 1 && tutorialCheck(tutStep_)) {
    tutFlash_ = 1.f;
    tutStep_++;
    // pomiń kroki już spełnione
    while (tutStep_ < NSTEPS - 1 && tutorialCheck(tutStep_)) tutStep_++;
  }
  tutFlash_ = std::max(0.f, tutFlash_ - dt * 1.5f);
}

void Game::drawTutorial() {
  vec2 S = ui_.size;
  if (tutWelcome_) {
    ui_.rect(Rect{0, 0, S.x, S.y}, vec4(0.01f, 0.015f, 0.02f, 0.45f));
    float w = ui_.s(560), h = ui_.s(360);
    Rect p{S.x / 2 - w / 2, S.y / 2 - h / 2, w, h};
    ui_.glass(p, ui_.s(18), vec4(0.06f, 0.08f, 0.11f, 0.88f), vec4(0.03f, 0.04f, 0.06f, 0.94f));
    Rect ic{p.x + ui_.s(28), p.y + ui_.s(28), ui_.s(48), ui_.s(48)};
    ui_.gradient(ic, vec4(1.0f, 0.80f, 0.36f, 1), vec4(0.95f, 0.55f, 0.16f, 1), ui_.s(12));
    ui_.icon(ic.inset(ui_.s(11)), Icon::RadioTower, vec4(0.12f, 0.08f, 0.02f, 1));
    ui_.text(vec2(p.x + ui_.s(92), p.y + ui_.s(30)), "Witaj w swojej bazie!", Font::Bold, 22, theme::text);
    ui_.text(vec2(p.x + ui_.s(92), p.y + ui_.s(58)), "Poradnik: pierwsze podłączenie sieci", Font::Medium, 13, theme::textDim);
    float y = p.y + ui_.s(104);
    for (auto& line : wrap(ui_, "Masz blaszany garaż z szafą dostawcy NordaNet i pustą wieżę. Poradnik przeprowadzi Cię krok po kroku: "
                                "podłączysz internet w garażu, zamontujesz sprzęt w szafie stacji, pociągniesz kabel do wieży " +
                                std::string("uruchomisz zasilanie i transmisję, a na koniec wciągniesz RRU i anteny na wieżę i włączysz 3 sektory ") +
                                (era_ == 0 ? "GSM" : era_ == 1 ? "UMTS" : "LTE") + ". "
                                "Znacznik w świecie pokaże, dokąd iść.",
                           Font::Regular, 15, w - ui_.s(56))) {
      ui_.text(vec2(p.x + ui_.s(28), y), line, Font::Regular, 15, theme::textDim);
      y += ui_.s(22);
    }
    float bw = (w - ui_.s(56) - ui_.s(12)) / 2, by = p.y + h - ui_.s(70);
    if (ui_.button("tut_start", Rect{p.x + ui_.s(28), by, bw, ui_.s(46)}, "Rozpocznij poradnik", Icon::Play, true)) {
      tutWelcome_ = false;
      tutOn_ = true;
    }
    if (ui_.button("tut_skip", Rect{p.x + ui_.s(40) + bw, by, bw, ui_.s(46)}, "Pomiń", Icon::X)) {
      tutWelcome_ = false;
      tutOn_ = false;
    }
    return;
  }
  if (!tutOn_ || state_ == State::Menu || state_ == State::Intro) return;
  tutStep_ = std::clamp(tutStep_, 0, NSTEPS - 1);

  // --- znacznik celu w świecie
  vec3 tgt;
  if (tutStep_ < NSTEPS - 1 && tutorialTarget(tutStep_, tgt)) {
    vec2 sp;
    float depth;
    vec3 eye = cam_.position;
    float dist = glm::length(tgt - eye);
    bool onScreen = cam_.project(tgt, S, sp, depth) && sp.x > ui_.s(30) && sp.x < S.x - ui_.s(30) && sp.y > ui_.s(90) && sp.y < S.y - ui_.s(30);
    float pulse = 0.5f + 0.5f * std::sin(ui_.time * 5.f);
    if (onScreen) {
      float r = ui_.s(14) + pulse * ui_.s(4);
      ui_.rect(Rect{sp.x - r, sp.y - r, r * 2, r * 2}, vec4(0), r, ui_.s(2.5f), vec4(theme::accent.r, theme::accent.g, theme::accent.b, 0.9f));
      float r2 = ui_.s(4);
      ui_.rect(Rect{sp.x - r2, sp.y - r2, r2 * 2, r2 * 2}, theme::accent, r2);
      char buf[32];
      std::snprintf(buf, sizeof(buf), dist < 10 ? "%.1f m" : "%.0f m", dist);
      ui_.textShadowed(vec2(sp.x, sp.y + r + ui_.s(4)), buf, Font::Bold, 13, theme::accent, Align::Center);
    } else {
      // poza ekranem: znacznik przy krawędzi w kierunku celu
      vec3 d = glm::normalize(tgt - eye);
      vec3 f = cam_.forward(), rgt = glm::normalize(glm::cross(f, vec3(0, 1, 0))), up = glm::cross(rgt, f);
      vec2 dir(glm::dot(d, rgt), -glm::dot(d, up));
      if (glm::length(dir) < 1e-3f) dir = vec2(0, 1);
      dir = glm::normalize(dir);
      vec2 c = S * 0.5f;
      float ext = std::min((S.x * 0.5f - ui_.s(50)) / std::max(std::abs(dir.x), 1e-3f), (S.y * 0.5f - ui_.s(80)) / std::max(std::abs(dir.y), 1e-3f));
      vec2 q = c + dir * ext;
      float r = ui_.s(16);
      ui_.rect(Rect{q.x - r, q.y - r, r * 2, r * 2}, vec4(theme::accent.r, theme::accent.g, theme::accent.b, 0.85f), r);
      for (int k = 1; k <= 3; k++) {
        vec2 a = q + dir * (r + ui_.s(4.f * k));
        float rr = ui_.s(3.f - k * 0.5f);
        ui_.rect(Rect{a.x - rr, a.y - rr, rr * 2, rr * 2}, theme::accent, rr);
      }
      char buf[16];
      std::snprintf(buf, sizeof(buf), "%.0f", dist);
      ui_.text(vec2(q.x, q.y - ui_.s(8)), buf, Font::Bold, 12, vec4(0.1f, 0.07f, 0.02f, 1), Align::Center);
    }
  }

  // --- panel poradnika
  float w = ui_.s(380);
  Rect r{ui_.s(20), ui_.s(86), w, ui_.s(54)};
  if (tutHidden_) {
    r.h = ui_.s(44);
    ui_.glass(r, ui_.s(12));
    ui_.icon(Rect{r.x + ui_.s(14), r.y + ui_.s(12), ui_.s(20), ui_.s(20)}, Icon::Info, theme::accent);
    ui_.text(vec2(r.x + ui_.s(44), r.y + ui_.s(12)), "Poradnik (T – pokaż)", Font::SemiBold, 14, theme::textDim);
    return;
  }
  std::string desc = STEPS[tutStep_].desc;
  if (era_ > 0) {   // UMTS 2100 / LTE 1800: jumpery do wejść pasma wysokiego, warstwa startowa z tej ery
    auto rep = [&](const std::string& a, const std::string& b) {
      for (size_t at = desc.find(a); at != std::string::npos; at = desc.find(a, at + b.size())) desc.replace(at, a.size(), b);
    };
    rep("Niebieskie wejścia 1710–2690 MHz zostaw na UMTS/LTE.", "Wejścia 790–960 MHz zostaw na GSM 900.");
    rep("z wejściem anteny 790–960 MHz", "z niebieskim wejściem anteny 1710–2690 MHz");
    rep("GSM 900", eraTech());
    rep("sektory GSM", std::string("sektory ") + (era_ == 1 ? "UMTS" : "LTE"));
  }
  auto lines = wrap(ui_, desc, Font::Regular, 14, w - ui_.s(36));
  r.h = ui_.s(150) + lines.size() * ui_.s(20);
  ui_.glass(r, ui_.s(14), vec4(0.06f, 0.08f, 0.11f, 0.78f), vec4(0.03f, 0.04f, 0.06f, 0.86f));
  if (tutFlash_ > 0) ui_.rect(r, vec4(0.3f, 0.9f, 0.45f, 0.25f * tutFlash_), ui_.s(14));
  char hdr[48];
  std::snprintf(hdr, sizeof(hdr), "PORADNIK  ·  KROK %d / %d", std::min(tutStep_ + 1, NSTEPS - 1), NSTEPS - 1);
  ui_.text(vec2(r.x + ui_.s(18), r.y + ui_.s(16)), hdr, Font::SemiBold, 11, theme::accent);
  ui_.text(vec2(r.x + w - ui_.s(18), r.y + ui_.s(16)), "T – ukryj", Font::Medium, 11, theme::textFaint, Align::Right);
  Rect bar{r.x + ui_.s(18), r.y + ui_.s(36), w - ui_.s(36), ui_.s(4)};
  ui_.rect(bar, vec4(1, 1, 1, 0.1f), ui_.s(2));
  ui_.rect(Rect{bar.x, bar.y, bar.w * float(tutStep_) / float(NSTEPS - 1), bar.h}, theme::accent, ui_.s(2));
  bool done = tutStep_ >= NSTEPS - 1;
  ui_.icon(Rect{r.x + ui_.s(18), r.y + ui_.s(54), ui_.s(20), ui_.s(20)}, done ? Icon::RadioTower : Icon::ChevronsRight, done ? vec4(0.35f, 0.9f, 0.5f, 1) : theme::accent);
  ui_.text(vec2(r.x + ui_.s(46), r.y + ui_.s(52)), STEPS[tutStep_].title, Font::Bold, 17, theme::text);
  float y = r.y + ui_.s(84);
  for (auto& l : lines) {
    ui_.text(vec2(r.x + ui_.s(18), y), l, Font::Regular, 14, theme::textDim);
    y += ui_.s(20);
  }
  if (ui_.button("tut_wiring", Rect{r.x + ui_.s(18), y + ui_.s(6), ui_.s(170), ui_.s(30)}, "Schemat (J)", Icon::Route)) toggleWiring();
  if (done && ui_.button("tut_close", Rect{r.x + ui_.s(196), y + ui_.s(6), ui_.s(140), ui_.s(30)}, "Zamknij", Icon::X)) tutOn_ = false;
}

// ------------------------------------------------------------------ schemat wszystkich podłączeń (J)

bool Game::ropeBetween(const std::string& a, const std::string& b) const {
  for (auto& r : ropes_)
    if (r.a.att == 2 && r.b.att == 2 && ((r.a.port == a && r.b.port == b) || (r.a.port == b && r.b.port == a))) return true;
  return false;
}

void Game::drawWiring() {
  vec2 S = ui_.size;
  ui_.rect(Rect{0, 0, S.x, S.y}, vec4(0.01f, 0.015f, 0.02f, 0.55f));
  float W = std::min(ui_.s(1240), S.x - ui_.s(40)), H = std::min(ui_.s(760), S.y - ui_.s(90));
  Rect P{S.x / 2 - W / 2, S.y / 2 - H / 2 + ui_.s(20), W, H};
  ui_.glass(P, ui_.s(18), vec4(0.06f, 0.08f, 0.11f, 0.92f), vec4(0.03f, 0.04f, 0.06f, 0.96f));
  ui_.icon(Rect{P.x + ui_.s(26), P.y + ui_.s(24), ui_.s(24), ui_.s(24)}, Icon::Route, theme::accent);
  ui_.text(vec2(P.x + ui_.s(62), P.y + ui_.s(18)), "Schemat podłączeń", Font::Bold, 22, theme::text);
  ui_.text(vec2(P.x + ui_.s(62), P.y + ui_.s(46)), "Wszystko, co trzeba podłączyć: internet w garażu, kabel do wieży, transmisja i zasilanie stacji", Font::Medium, 13,
           theme::textDim);
  if (ui_.iconButton("wiring_close", Rect{P.x + W - ui_.s(56), P.y + ui_.s(20), ui_.s(36), ui_.s(36)}, Icon::X, false, "Zamknij (J / Esc)")) {
    wiringOpen_ = false;
    if (mode_ == Mode::Walk) win_.setCursorCaptured(true);
    return;
  }

  NetState ns = computeNetwork();
  StationState st = stationState();
  auto installed = [&](const std::string& id) {
    for (auto& d : slotDevice_)
      if (d == id) return true;
    return false;
  };
  const vec4 cData(0.30f, 0.55f, 1.0f, 1), cLong(0.78f, 0.80f, 0.82f, 1), cPower(0.95f, 0.25f, 0.2f, 1), ok(0.35f, 0.9f, 0.5f, 1);
  const vec4 cAc(0.45f, 0.62f, 0.95f, 1);

  // --- kolumny z urządzeniami
  float colW = ui_.s(300), top = P.y + ui_.s(108), bh = ui_.s(64), gap = ui_.s(14);
  float gx = P.x + ui_.s(110), sx = P.x + W - colW - ui_.s(110);
  ui_.text(vec2(gx, top - ui_.s(30)), "GARAŻ  ·  szafa serwerowa", Font::SemiBold, 12, theme::accent);
  ui_.text(vec2(sx, top - ui_.s(30)), "STACJA  ·  szafa pod wieżą", Font::SemiBold, 12, theme::accent);
  struct Box { Rect r; };
  auto device = [&](float x, float y, const std::string& name, const std::string& sub, bool present, vec4 tint) {
    Rect r{x, y, colW, bh};
    vec4 top_ = present ? vec4(tint.r * 0.35f, tint.g * 0.35f, tint.b * 0.35f, 1) : vec4(0.08f, 0.09f, 0.1f, 1);
    ui_.gradient(r, top_, top_ * 0.7f + vec4(0, 0, 0, 0.3f), ui_.s(8));
    ui_.rect(r, vec4(0), ui_.s(8), 1, present ? vec4(1, 1, 1, 0.16f) : vec4(1, 1, 1, 0.06f));
    ui_.text(vec2(r.x + ui_.s(14), r.y + ui_.s(12)), name, Font::SemiBold, 14, present ? theme::text : theme::textFaint);
    ui_.text(vec2(r.x + ui_.s(14), r.y + ui_.s(34)), sub, Font::Medium, 11, present ? theme::textDim : vec4(0.9f, 0.55f, 0.3f, 0.9f));
    return r;
  };
  Rect gCpe = device(gx, top, "NordaNet CPE · E1", "łącze od dostawcy (gniazdo LAN)", true, vec4(0.2f, 0.4f, 0.9f, 1));
  Rect gRouter = device(gx, top + (bh + gap), "Router 2621", "WAN · LAN 0 · LAN 1", true, vec4(0.3f, 0.45f, 0.75f, 1));
  Rect gPatch = device(gx, top + 2 * (bh + gap), "Panel krosowy", "gniazdo „1 BIURO”", true, vec4(0.5f, 0.5f, 0.5f, 1));
  Rect gPc = device(gx, top + 3 * (bh + gap) + ui_.s(20), "Komputer w biurze", ns.office ? "ma internet" : "czeka na internet", true, vec4(0.6f, 0.55f, 0.4f, 1));
  Rect gAc = device(gx, top + 4 * (bh + gap) + ui_.s(40), "Rozdzielnica 230 V", "gniazdo siłowe CEE (niebieskie)", true, vec4(0.25f, 0.4f, 0.8f, 1));
  Rect tDdf = device(sx, top, "Przełącznica DDF", "„Do garażu” · „Wyjście 1”", true, vec4(0.45f, 0.45f, 0.5f, 1));
  Rect tTx = device(sx, top + (bh + gap), "Moduł transmisji E1", installed("tx") ? "„Linia” · „E1 do BBU”" : "brak – karton w garażu", installed("tx"), vec4(0.4f, 0.42f, 0.45f, 1));
  Rect tBbu = device(sx, top + 2 * (bh + gap), "BBU", installed("bbu") ? "„E1” · „Zasilanie −48 V”" : "brak – karton w garażu", installed("bbu"), vec4(0.6f, 0.6f, 0.62f, 1));
  Rect tPsu = device(sx, top + 3 * (bh + gap), "Prostownik −48 V", installed("psu") ? "„Wyjście A” · „Akumulatory”" : "brak – karton w garażu", installed("psu"), vec4(0.6f, 0.6f, 0.6f, 1));
  Rect tBat = device(sx, top + 4 * (bh + gap), "Akumulatory 48 V", installed("battery") ? "„Zaciski DC”" : "brak – karton w garażu", installed("battery"), vec4(0.3f, 0.3f, 0.3f, 1));

  // --- połączenia
  auto L = [](Rect r, float fy) { return vec2(r.x, r.y + r.h * fy); };
  auto R = [](Rect r, float fy) { return vec2(r.x + r.w, r.y + r.h * fy); };
  int num = 0;
  auto link = [&](vec2 a, vec2 b, float bulgeX, vec4 col, bool done, const std::string& label, float thick) {
    num++;
    vec2 c1 = a + vec2(bulgeX, 0), c2 = b + vec2(bulgeX, 0);
    vec4 cc = done ? col : vec4(col.r, col.g, col.b, 0.35f);
    vec2 mid{0};
    int N = 60;
    for (int k = 0; k <= N; k++) {
      if (!done && (k / 3) % 2 == 1) continue;   // przerywana linia, gdy brak
      float t = k / float(N), u = 1 - t;
      vec2 q = u * u * u * a + 3 * u * u * t * c1 + 3 * u * t * t * c2 + t * t * t * b;
      float r = ui_.s(thick);
      ui_.rect(Rect{q.x - r, q.y - r, r * 2, r * 2}, cc, r);
    }
    {
      float t = 0.5f, u = 0.5f;
      mid = u * u * u * a + 3 * u * u * t * c1 + 3 * u * t * t * c2 + t * t * t * b;
    }
    for (vec2 e : {a, b}) {
      float r = ui_.s(5);
      ui_.rect(Rect{e.x - r, e.y - r, r * 2, r * 2}, done ? col : vec4(0.2f, 0.22f, 0.25f, 1), r, ui_.s(1.5f), vec4(1, 1, 1, 0.5f));
    }
    // etykieta
    std::string txt = std::to_string(num) + ".  " + label;
    vec2 m = ui_.measure(txt, Font::SemiBold, 12);
    Rect pill{mid.x - (m.x + ui_.s(34)) / 2, mid.y - ui_.s(12), m.x + ui_.s(34), ui_.s(24)};
    ui_.rect(pill, vec4(0.04f, 0.05f, 0.07f, 0.95f), ui_.s(12), 1, done ? vec4(ok.r, ok.g, ok.b, 0.6f) : vec4(1, 1, 1, 0.12f));
    float dr = ui_.s(4);
    ui_.rect(Rect{pill.x + ui_.s(10), pill.y + ui_.s(8), dr * 2, dr * 2}, done ? ok : vec4(0.9f, 0.4f, 0.3f, 1), dr);
    ui_.text(vec2(pill.x + ui_.s(24), pill.y + (pill.h - m.y) / 2), txt, Font::SemiBold, 12, done ? theme::text : theme::textDim);
  };
  bool txLine = portBusy("tx.line") && (ropeBetween("ddf.out1", "tx.line") || ropeBetween("ddf.out2", "tx.line"));
  link(L(gCpe, 0.5f), L(gRouter, 0.35f), -ui_.s(90), cData, ns.rackInternet, "CPE „LAN” → router „WAN”", 2.2f);
  link(L(gRouter, 0.7f), L(gPatch, 0.5f), -ui_.s(90), cData, ns.office, "router „LAN 0” → panel „1 BIURO”", 2.2f);
  link(L(gPatch, 0.75f), L(gPc, 0.4f), -ui_.s(55), vec4(0.6f, 0.6f, 0.6f, 1), ns.office, "okablowanie budynku (gotowe)", 1.6f);
  link(R(gRouter, 0.7f), L(tDdf, 0.6f), ui_.s(170), cLong, ns.tower, "kabel ziemny: router „LAN 1” → DDF „Do garażu”", 3.2f);
  link(R(tDdf, 0.6f), R(tTx, 0.35f), ui_.s(90), cData, txLine || st.transmission, "DDF „Wyjście 1” → moduł „Linia”", 2.2f);
  link(R(tTx, 0.7f), R(tBbu, 0.35f), ui_.s(90), cData, st.transmission, "moduł „E1 do BBU” → BBU „E1”", 2.2f);
  link(L(tBbu, 0.7f), L(tPsu, 0.35f), -ui_.s(90), cPower, st.power, "prostownik „Wyjście A” → BBU „−48 V”", 2.4f);
  link(L(tPsu, 0.7f), L(tBat, 0.5f), -ui_.s(90), cPower, st.battery, "akumulatory → prostownik „Akumulatory”", 2.4f);
  link(R(gAc, 0.5f), L(tPsu, 0.5f), ui_.s(140), cAc, st.ac, "przewód 230 V: rozdzielnica → prostownik „230 V AC”", 3.0f);

  // --- legenda i skąd wziąć
  float lw = ui_.s(560), lx = P.x + W / 2 - lw / 2 + ui_.s(60), ly = P.y + H - ui_.s(212);
  Rect leg{lx, ly, lw, ui_.s(176)};
  ui_.rect(leg, vec4(1, 1, 1, 0.04f), ui_.s(10), 1, vec4(1, 1, 1, 0.08f));
  ui_.text(vec2(leg.x + ui_.s(16), leg.y + ui_.s(12)), "SKĄD WZIĄĆ", Font::SemiBold, 11, theme::accent);
  struct Lg { vec4 c; const char* a; const char* b; };
  const Lg lg[] = {{cData, "Patchcord RJ45", "pudełko na półce w garażu (E)"},
                   {cLong, "Kabel ziemny", "bęben na placu – rozwija się za Tobą"},
                   {cPower, "Przewód −48 V", "patchcord wpięty w zaciski zasilania"},
                   {cAc, "Przewód 230 V", "czarny bęben bliżej garażu (wtyczka CEE)"},
                   {vec4(0.9f, 0.7f, 0.3f, 1), "Sprzęt stacji", "4 kartony przy lewej ścianie garażu"}};
  float yy = leg.y + ui_.s(36);
  for (auto& e : lg) {
    ui_.rect(Rect{leg.x + ui_.s(16), yy + ui_.s(7), ui_.s(22), ui_.s(4)}, e.c, ui_.s(2));
    ui_.text(vec2(leg.x + ui_.s(48), yy), e.a, Font::SemiBold, 13, theme::text);
    ui_.text(vec2(leg.x + ui_.s(48) + ui_.s(150), yy), e.b, Font::Regular, 13, theme::textDim);
    yy += ui_.s(26);
  }
  // podsumowanie
  std::string sum = st.ready ? "Stacja gotowa – brakuje tylko anten" : "Podłączone: " + std::to_string((ns.rackInternet) + (ns.office) + (ns.tower) + (txLine || st.transmission) +
                                                                                           (st.transmission) + (st.power) + (st.battery) + (st.ac) + 1) + " / 9   ·   urządzenia w szafie stacji: " +
                                                                    std::to_string(st.installed) + " / " + std::to_string(st.total);
  ui_.text(vec2(P.x + W / 2, P.y + H - ui_.s(22)), sum, Font::SemiBold, 13, st.ready ? ok : theme::textDim, Align::Center);
  ui_.text(vec2(P.x + ui_.s(26), P.y + H - ui_.s(22)), "Celuj kropką w gniazdo i naciśnij E  ·  Z – przybliżenie", Font::Medium, 12, theme::textFaint);
}
