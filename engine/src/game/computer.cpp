// Komputer w biurze (Pentium III, Windows 98): pulpit z programami firmy.
//  Hurtownia (zamówienia sprzętu), Działki (dzierżawa pod stacje), UKE (licencje, przetargi),
//  Finanse, Poczta, Mapa zasięgu.

#include "core/audio.h"
#include "game/game.h"
#include <algorithm>
#include <cctype>
#include <cmath>

namespace {
const vec4 TEAL(0.0f, 0.42f, 0.44f, 1), GREY(0.76f, 0.76f, 0.76f, 1), DARK(0.5f, 0.5f, 0.5f, 1), WHITE(1, 1, 1, 1), BLACK(0, 0, 0, 1);
const vec4 NAVY(0.0f, 0.0f, 0.5f, 1), BLUE2(0.06f, 0.52f, 0.82f, 1), INK(0.05f, 0.05f, 0.08f, 1), DIM(0.35f, 0.35f, 0.4f, 1);

std::string fmtMoney(double v) {
  long x = long(std::llround(v));
  bool neg = x < 0;
  std::string s = std::to_string(neg ? -x : x), o;
  int n = 0;
  for (int i = int(s.size()) - 1; i >= 0; i--) {
    o.insert(o.begin(), s[i]);
    if (++n % 3 == 0 && i > 0) o.insert(0, " ");
  }
  return (neg ? "−" : "") + o + " zł";
}
std::string dstr(double minutes) {
  GameDate d = gameDate(minutes);
  char b[32];
  std::snprintf(b, sizeof(b), "%02d.%02d.%d", d.day, d.month, d.year);
  return b;
}
std::vector<std::string> wrapText(UI& ui, const std::string& text, Font f, float px, float width) {
  std::vector<std::string> lines;
  std::string cur, word;
  auto flush = [&]() {
    if (word.empty()) return;
    std::string t = cur.empty() ? word : cur + " " + word;
    if (ui.measure(t, f, px).x > width && !cur.empty()) {
      lines.push_back(cur);
      cur = word;
    } else {
      cur = t;
    }
    word.clear();
  };
  for (char c : text) {
    if (c == ' ') flush();
    else if (c == '\n') { flush(); lines.push_back(cur); cur.clear(); }
    else word += c;
  }
  flush();
  if (!cur.empty()) lines.push_back(cur);
  return lines;
}
}  // namespace

// ------------------------------------------------------------------ działki pod stacje

void Game::initPlots() {
  plots_.clear();
  static const char* OWNERS[] = {"Jan Wiśniewski", "Stanisław Mazur", "Krystyna Nowak", "Gospodarstwo Rolne Bednarek", "Parafia św. Wojciecha",
                                 "Spółdzielnia Mieszkaniowa „Przyszłość”", "Andrzej Pawlak", "Nadleśnictwo Radomierz", "Marianna Zając",
                                 "Henryk Dudek", "Zbigniew Król", "Leśniczówka Kamionka"};
  uint32_t h = 777;
  auto rnd = [&]() {
    h ^= h << 13; h ^= h >> 17; h ^= h << 5;
    return (h & 0xffff) / 65535.f;
  };
  int o = 0;
  for (auto& t : map_.towns) {
    int n = t.kind == "miasto" ? 3 : 1;
    for (int k = 0; k < n; k++) {
      // kilka kandydatów wokół miejscowości – najwyżej położony
      vec2 best(0);
      float bh = -1e9f;
      const bool first = mapId_ == "map01";   // numery i położenie działek z pierwszej mapy są w starszych zapisach
      int good = 0;
      for (int c = 0; c < (first ? 10 : 60) && good < 10; c++) {
        float a = rnd() * 6.2831f, r = t.radius * (0.9f + rnd() * 0.9f);
        vec2 q = vec2(t.position.x, t.position.z) + vec2(std::cos(a), std::sin(a)) * r;
        if (!map_.inside(q.x, q.y, 50)) continue;
        float hh = map_.heightAt(q.x, q.y);
        if (!first) {   // miejsce na plac: bez dróg, domów, wody i stromizny – także tych, które dopiero powstaną
          bool bad = nearFuture(q, 26.f);
          for (int gx = -3; gx <= 3 && !bad; gx++)
            for (int gz = -3; gz <= 3 && !bad; gz++) {
              vec2 s = q + vec2(gx, gz) * 5.f;
              float g = map_.heightAt(s.x, s.y);
              bool road;
              wq_.roadHeight(s.x, s.y, road);
              bad = road || std::abs(g - hh) > 4.f;
              for (float lv : map_.waterLevels) bad |= g < lv + 0.8f;
              if (std::abs(gx) < 3 && std::abs(gz) < 3) bad |= glm::length(wq_.collide(s, 0.8f, g + 0.1f) - s) > 0.01f && t.radius * 1.05f > glm::length(q - vec2(t.position.x, t.position.z));
            }
          if (bad) continue;
          good++;
        }
        if (hh > bh) { bh = hh; best = q; }
      }
      if (bh < -1e8f) continue;
      Plot p;
      p.id = "plot" + std::to_string(plots_.size() + 1);
      bool roof = t.kind == "miasto" && k == 0;
      p.pos = roof ? t.position : vec3(best.x, bh, best.y);
      p.place = roof ? t.name + ", dach bloku przy ul. Słonecznej" : t.name + (k == 0 ? ", działka rolna za wsią" : ", wzgórze przy drodze");
      if (t.kind == "miasto" && k == 1) p.place = t.name + ", teren przy oczyszczalni";
      if (t.kind == "miasto" && k == 2) p.place = t.name + ", działka przemysłowa";
      p.kind = roof ? "dach" : (rnd() < 0.4f ? "skraj lasu" : "pole");
      p.owner = roof ? OWNERS[5] : OWNERS[o++ % 12];
      if (!first && p.owner == "Nadleśnictwo Radomierz") p.owner = "Nadleśnictwo " + (map_.mainCity() ? map_.mainCity()->name : t.name);
      if (!first && p.owner == "Leśniczówka Kamionka") p.owner = "Leśniczówka " + t.name;
      if (p.owner == std::string(OWNERS[5])) o++;
      p.area = roof ? 60 : 200 + int(rnd() * 8) * 50;
      float base = t.kind == "miasto" ? 1600.f : 500.f;
      if (roof) base = 2800.f;
      p.rent = std::round((base + rnd() * base * 0.6f) / 50.f) * 50.f;
      if (roof) {   // dach najbliższego bloku (maszt stoi na stropodachu)
        vec3 top;
        float rr;
        if (roofSpot(t.position, top, rr)) {
          p.pos = top;
          p.roofRot = rr;
        }
      }
      p.elevation = map_.heightAt(p.pos.x, p.pos.z);
      plots_.push_back(p);
    }
  }
  // dodatkowe dachy bloków do dzierżawy (na końcu listy – numery wcześniejszych działek zostają jak w zapisach)
  {
    static const char* STREETS[] = {"Ogrodowej", "Kwiatowej", "Lipowej", "Szkolnej", "Polnej", "Kolejowej"};
    static const char* COOPS[] = {"Spółdzielnia Mieszkaniowa „Przyszłość”", "Wspólnota Mieszkaniowa „Lipowa”", "Spółdzielnia Mieszkaniowa „Zgoda”"};
    auto mi = map_.meshes.find("block");
    vec2 basePos(map_.base.station.ladderBottom.x, map_.base.station.ladderBottom.z);
    int added = 0;
    for (auto& g : map_.groups) {
      if (g.proto != "block" || mi == map_.meshes.end()) continue;
      for (int k = 0; k < g.count && added < 6; k++) {
        const float* d = &map_.instances[size_t(g.offset + k) * map_.instStride];
        vec2 q(d[0], d[2]);
        if (glm::length(q - basePos) < 160.f) continue;
        if (mapId_ != "map01") {   // blok, który dopiero powstanie, nie ma jeszcze dachu
          bool later = false;
          for (auto& h : map_.base.station.growth) later |= h.proto == "block" && std::abs(h.pos.x - q.x) < 0.3f && std::abs(h.pos.z - q.y) < 0.3f;
          if (later) continue;
        }
        bool nearRoof = false;
        for (auto& o : plots_)
          if (o.kind == "dach" && glm::length(q - vec2(o.pos.x, o.pos.z)) < 160.f) nearRoof = true;
        if (nearRoof) continue;
        int ti = -1;
        float bd = 1e9f;
        for (size_t t = 0; t < map_.towns.size(); t++) {
          float dd = glm::length(q - vec2(map_.towns[t].position.x, map_.towns[t].position.z));
          if (dd < bd) bd = dd, ti = int(t);
        }
        if (ti < 0) continue;
        Plot p;
        p.id = "plot" + std::to_string(plots_.size() + 1);
        p.pos = vec3(d[0], d[1] + mi->second.bmax.y * d[4], d[2]);
        p.roofRot = d[3];
        p.place = map_.towns[size_t(ti)].name + ", dach bloku przy ul. " + STREETS[added % 6];
        p.kind = "dach";
        p.owner = COOPS[added % 3];
        p.area = 60;
        p.rent = std::round((2400.f + rnd() * 1200.f) / 50.f) * 50.f;
        p.elevation = map_.heightAt(p.pos.x, p.pos.z);
        plots_.push_back(p);
        added++;
      }
    }
  }
  if (std::getenv("PLOT_LOG"))
    for (auto& p : plots_) LOG("plot %s %.2f %.2f %.2f %s | %s | %.0f", p.id.c_str(), p.pos.x, p.pos.y, p.pos.z, p.kind.c_str(), p.place.c_str(), p.rent);
}

// ------------------------------------------------------------------ pulpit

void Game::drawComputerCursor() {
  // strzałka w stylu Windows 98 (biała z czarną obwódką), rysowana na ekranie monitora
  vec2 m = ui_.mouse;
  float k = ui_.s(1.0f);
  const int ROWS[][2] = {{0, 1}, {0, 2}, {0, 3}, {0, 4}, {0, 5}, {0, 6}, {0, 7}, {0, 8}, {0, 9}, {0, 10}, {0, 11}, {0, 12},
                         {0, 7}, {0, 4}, {4, 6}, {5, 7}, {5, 7}, {6, 8}, {6, 8}};
  for (int r = 0; r < 19; r++) {
    int a = ROWS[r][0], b = ROWS[r][1];
    if (r >= 13) {   // „ogonek” strzałki
      ui_.rect(Rect{m.x + (a - 1) * k * 1.3f, m.y + r * k * 1.3f, (b - a + 2) * k * 1.3f, k * 1.3f}, vec4(0, 0, 0, 1));
      ui_.rect(Rect{m.x + a * k * 1.3f, m.y + r * k * 1.3f, (b - a) * k * 1.3f, k * 1.3f}, vec4(1, 1, 1, 1));
      continue;
    }
    ui_.rect(Rect{m.x, m.y + r * k * 1.3f, (b + 1) * k * 1.3f, k * 1.3f}, vec4(0, 0, 0, 1));
    if (b > 1) ui_.rect(Rect{m.x + k * 1.3f, m.y + r * k * 1.3f, (b - 1) * k * 1.3f, k * 1.3f}, vec4(1, 1, 1, 1));
  }
}

void Game::drawComputer() {
  vec2 S = ui_.size;
  auto sc = [&](float v) { return ui_.s(v); };
  // monitor CRT: obudowa i ekran
  ui_.rect(Rect{0, 0, S.x, S.y}, vec4(0.02f, 0.02f, 0.025f, 0.92f));
  float sw = std::min(S.x - sc(80), (S.y - sc(70)) * 4.f / 3.f), sh = sw * 3.f / 4.f;
  Rect bez{S.x / 2 - sw / 2 - sc(26), S.y / 2 - sh / 2 - sc(22), sw + sc(52), sh + sc(54)};
  ui_.rect(bez, vec4(0.80f, 0.77f, 0.68f, 1), sc(18));
  ui_.rect(Rect{bez.x + sc(6), bez.y + sc(6), bez.w - sc(12), bez.h - sc(12)}, vec4(0.74f, 0.71f, 0.62f, 1), sc(14));
  Rect scr{S.x / 2 - sw / 2, S.y / 2 - sh / 2, sw, sh};
  ui_.rect(Rect{bez.x + bez.w - sc(70), bez.y + bez.h - sc(22), sc(10), sc(6)}, vec4(0.2f, 0.9f, 0.3f, 1), sc(3));   // dioda zasilania
  ui_.rect(scr, TEAL, sc(6));
  // skala tekstu na ekranie
  const float T = 13;
  auto bevel = [&](Rect r, bool raised) {
    ui_.rect(r, GREY);
    vec4 a = raised ? WHITE : DARK, b = raised ? DARK : WHITE;
    ui_.rect(Rect{r.x, r.y, r.w, 1.5f}, a);
    ui_.rect(Rect{r.x, r.y, 1.5f, r.h}, a);
    ui_.rect(Rect{r.x, r.y + r.h - 1.5f, r.w, 1.5f}, b);
    ui_.rect(Rect{r.x + r.w - 1.5f, r.y, 1.5f, r.h}, b);
  };
  auto btn = [&](Rect r, const std::string& label, bool enabled = true) {
    bool hov = enabled && ui_.hovered(r);
    bool down = hov && ui_.mouseDown;
    bevel(r, !down);
    vec2 m = ui_.measure(label, Font::SemiBold, T);
    ui_.text(vec2(r.x + r.w / 2 + (down ? 1 : 0), r.y + (r.h - m.y) / 2 + (down ? 1 : 0)), label, Font::SemiBold, T, enabled ? INK : DIM, Align::Center);
    bool c = hov && ui_.clicked;
    static const std::vector<std::string> script = [] {   // test: PC_CLICK=„napis|napis” – kolejne przyciski naciskane same co 15 klatek
      std::vector<std::string> v;
      if (const char* e = std::getenv("PC_CLICK"))
        for (std::string s = e; !s.empty();) {
          const size_t k = s.find('|');
          v.push_back(s.substr(0, k));
          s = k == std::string::npos ? "" : s.substr(k + 1);
        }
      return v;
    }();
    static size_t next = 0;
    if (next < script.size() && enabled && frameNo_ >= 60 + int(next) * 15 && label.find(script[next]) == 0) LOG("klik: %s", label.c_str()), next++, c = true;
    if (c) audio::play("ui_click", 0.5f);
    return c;
  };
  // --- ikony pulpitu
  struct App { const char* name; Icon ic; };
  const App APPS[] = {{"Hurtownia", Icon::Coins}, {"Działki", Icon::Map}, {"UKE", Icon::Landmark},
                      {"Finanse", Icon::Chart}, {"Poczta", Icon::Info}, {"Mapa zasięgu", Icon::Signal},
                      {"Stacje", Icon::RadioTower}, {"SI2PEM", Icon::Gauge}, {"Bank", Icon::Wallet}, {"Reklama", Icon::Users}, {"Wiadomości", Icon::Monitor},
                      {"Oferta", Icon::Calendar}, {"Kadry", Icon::User}, {"Siedziba", Icon::Building}};
  pcPreview_.clear();
  int unread = 0;
  for (auto& m : inbox_) unread += !m.read;
  const int NAPP = 14;
  float step = std::clamp((scr.h - sc(50)) / float(NAPP), sc(48), sc(78));   // ikony ciaśniej, żeby wszystkie mieściły się w kolumnie
  int perCol = std::max(1, int((scr.h - sc(40)) / step));
  for (int i = 0; i < NAPP; i++) {
    Rect cell{scr.x + sc(14) + (i / perCol) * sc(88), scr.y + sc(10) + (i % perCol) * step, sc(84), step - sc(4)};
    if (pcApp_ > 0 && i / perCol > 0) continue;   // druga kolumna chowa się pod oknem programu
    bool hov = ui_.hovered(cell);
    if (hov) ui_.rect(cell, vec4(0, 0, 0.5f, 0.35f));
    const float is = std::min(sc(36), step - sc(24));   // w małym oknie mniejsze ikony, żeby wszystkie się zmieściły
    Rect ic{cell.x + cell.w / 2 - is / 2, cell.y + sc(3), is, is};
    ui_.rect(ic, WHITE, sc(4));
    ui_.icon(ic.inset(sc(6)), APPS[i].ic, NAVY);
    int unreadNews = 0;
    for (auto& n : news_) unreadNews += !n.read;
    if (i == 10 && unreadNews > 0) {
      Rect b{ic.x + ic.w - sc(10), ic.y - sc(6), sc(18), sc(16)};
      ui_.rect(b, vec4(0.85f, 0.1f, 0.1f, 1), sc(8));
      ui_.text(vec2(b.x + b.w / 2, b.y + sc(1)), std::to_string(std::min(unreadNews, 99)), Font::Bold, 11, WHITE, Align::Center);
    }
    if (i == 4 && unread > 0) {
      Rect b{ic.x + ic.w - sc(10), ic.y - sc(6), sc(18), sc(16)};
      ui_.rect(b, vec4(0.85f, 0.1f, 0.1f, 1), sc(8));
      ui_.text(vec2(b.x + b.w / 2, b.y + sc(1)), std::to_string(unread), Font::Bold, 11, WHITE, Align::Center);
    }
    ui_.textShadowed(vec2(cell.x + cell.w / 2, ic.y + is + std::min(sc(6), (step - is) * 0.12f)), APPS[i].name, Font::SemiBold, 12, WHITE, Align::Center);
    if (hov && ui_.clicked) {
      pcApp_ = i + 1;
      pcSel_ = -1;
      pcSel2_ = -1;
      pcTab_ = 0;
      pcScroll_ = 0;
      audio::play("ui_click", 0.5f);
    }
  }
  // --- pasek zadań
  Rect bar{scr.x, scr.y + scr.h - sc(30), scr.w, sc(30)};
  bevel(bar, true);
  Rect start{bar.x + sc(3), bar.y + sc(3), sc(70), sc(24)};
  bevel(start, true);
  ui_.icon(Rect{start.x + sc(5), start.y + sc(4), sc(16), sc(16)}, Icon::RadioTower, NAVY);
  ui_.text(vec2(start.x + sc(25), start.y + sc(4)), "Start", Font::Bold, T, INK);
  Rect clk{bar.x + bar.w - sc(150), bar.y + sc(4), sc(146), sc(22)};
  bevel(clk, false);
  ui_.text(vec2(clk.x + clk.w / 2, clk.y + sc(3)), clock_.timeLabel() + "   " + dstr(clock_.minutes), Font::Medium, 12, INK, Align::Center);
  if (pcApp_ > 0) {
    Rect tb{start.x + start.w + sc(6), bar.y + sc(3), sc(170), sc(24)};
    bevel(tb, false);
    ui_.text(vec2(tb.x + sc(8), tb.y + sc(4)), APPS[pcApp_ - 1].name, Font::SemiBold, T, INK);
  }
  ui_.text(vec2(bez.x + bez.w / 2, bez.y + bez.h - sc(19)), "E / Esc – odejdź od komputera", Font::Medium, 11, vec4(0.3f, 0.28f, 0.24f, 1), Align::Center);
  if (pcApp_ == 0) return;

  // --- okno programu
  Rect win{scr.x + sc(110), scr.y + sc(12), scr.w - sc(122), scr.h - sc(52)};
  bevel(win, true);
  Rect title{win.x + sc(3), win.y + sc(3), win.w - sc(6), sc(22)};
  ui_.gradient(title, NAVY, BLUE2);
  const char* TITLES[] = {"", "Hurtownia TeleSprzęt – sprzęt dla operatorów komórkowych", "Dzierżawa działek pod stacje bazowe",
                          "UKE – rezerwacje częstotliwości", "Finanse firmy", "Poczta – Outlook Express", "Mapa zasięgu sieci",
                          "Stacje bazowe – wyposażenie i transmisja", "SI2PEM – zgłoszenia instalacji i pomiary pól elektromagnetycznych",
                          "Bank Wilga S.A. – bankowość dla firm", "Agencja reklamowa Kreator – kampanie dla operatora",
                          "Wiadomości – Telekom Dziś, serwis branżowy", "Oferta – abonament, karta, światłowód do domu, hurt, łącza dla firm",
                          "Kadry – monterzy, zlecenia montażu na stacjach", "Budimex-Telekom – rozbudowa siedziby firmy"};
  ui_.text(vec2(title.x + sc(8), title.y + sc(3)), TITLES[pcApp_], Font::Bold, T, WHITE);
  Rect xb{title.x + title.w - sc(20), title.y + sc(3), sc(17), sc(16)};
  if (btn(xb, "x")) {
    pcApp_ = 0;
    return;
  }
  Rect body{win.x + sc(8), title.y + title.h + sc(8), win.w - sc(16), win.h - title.h - sc(20)};
  float y0 = body.y;
  // podgląd 3D modelu (render w tle, obraca się)
  auto preview = [&](Rect r, const std::string& proto, const std::string& caption) {
    bevel(r, false);
    Rect img = r.inset(2);
    pcPreview_ = proto;
    GLuint tex = renderer_.previewTexture();
    if (tex) ui_.image(img, tex);
    else ui_.rect(img, vec4(0.3f, 0.32f, 0.36f, 1));
    ui_.rect(Rect{img.x, img.y + img.h - sc(20), img.w, sc(20)}, vec4(0, 0, 0, 0.45f));
    ui_.text(vec2(img.x + sc(6), img.y + img.h - sc(17)), caption, Font::SemiBold, 11, WHITE);
  };
  auto clip = [&](std::string t, Font f, float px, float w) {
    // skraca o jeden znak (UTF-8) na raz i dokleja „…”; najpierw zdejmuje poprzedni „…”, żeby tekst naprawdę się skracał
    // (wcześniej zdejmowany był sam wielokropek i pętla nie kończyła się – gra zawieszała się na długich nazwach)
    const std::string ell = "…";
    while (ui_.measure(t, f, px).x > w && t.size() > 4) {
      if (t.size() >= ell.size() && t.compare(t.size() - ell.size(), ell.size(), ell) == 0) t.resize(t.size() - ell.size());
      size_t cut = t.size() - 1;
      while (cut > 0 && (uint8_t(t[cut]) & 0xC0) == 0x80) cut--;
      t.resize(cut);
      if (t.empty()) break;
      t += ell;
    }
    return t;
  };
  auto tabs = [&](std::initializer_list<const char*> names) {
    float tx = body.x;
    int i = 0;
    for (const char* n : names) {
      float w = ui_.measure(n, Font::SemiBold, T).x + sc(26);
      Rect r{tx, y0, w, sc(24)};
      if (pcTab_ == i) {
        ui_.rect(r, WHITE);
        ui_.text(vec2(r.x + r.w / 2, r.y + sc(4)), n, Font::Bold, T, INK, Align::Center);
      } else if (btn(r, n)) {
        pcTab_ = i;
        pcSel_ = -1;
      }
      tx += w + sc(4);
      i++;
    }
    y0 += sc(32);
  };
  GameDate today = gameDate(clock_.minutes);
  float year = today.year + today.yday / 365.f;

  if (pcApp_ == 1) {
    // ===== HURTOWNIA: sprzęt radiowy, radiolinie, wieże
    const int tab0 = pcTab_;
    tabs({"Anteny i moduły radiowe", "Radiolinie", "Wieże i maszty", "Zwroty"});
    if (pcTab_ != tab0) pcScroll_ = 0;
    ui_.text(vec2(body.x + body.w, body.y + sc(4)), "Saldo: " + fmtMoney(money_), Font::Bold, 13, INK, Align::Right);
    float pvS = std::min(body.w * 0.36f, body.h - (y0 - body.y) - sc(4));
    Rect list{body.x, y0, body.w - pvS - sc(10), body.h * 0.60f};
    Rect pv{body.x + body.w - pvS, y0, pvS, pvS};
    if (pcTab_ == 0) {   // filtry pasm nad listą
      const char* FN[] = {"Wszystko", "Anteny", "GSM", "UMTS", "LTE 800/900", "LTE 1800", "LTE 2600 FDD", "LTE 2600 TDD", "5G", "Szafa"};
      float fx = body.x, fy = y0;
      for (int k = 0; k < 10; k++) {
        float w = ui_.measure(FN[k], Font::SemiBold, 12).x + sc(16);
        if (fx + w > body.x + list.w) fx = body.x, fy += sc(26);
        Rect r{fx, fy, w, sc(22)};
        bool on = pcFilter_ == k;
        ui_.rect(r, on ? NAVY : ui_.hovered(r) ? vec4(0.85f, 0.88f, 0.95f, 1) : WHITE, sc(3), 1, DARK);
        ui_.text(vec2(r.x + r.w / 2, r.y + sc(4)), FN[k], Font::SemiBold, 12, on ? WHITE : INK, Align::Center);
        if (ui_.hovered(r) && ui_.clicked) {
          pcFilter_ = k;
          pcScroll_ = 0;
          pcModel_.clear();
          audio::play("ui_click", 0.5f);
        }
        fx += w + sc(4);
      }
      float used = fy + sc(28) - y0;
      list.y += used;
      list.h -= used;
    }
    bevel(list, false);
    ui_.rect(list.inset(2), WHITE);
    float ry = list.y + sc(6);
    const Rect listAll = list;
    // przewijanie: kółko myszy nad listą, strzałki albo klik w pasek; wiersze przed pcScroll_ są pomijane
    auto scrollList = [&](int n) {
      const int vis = std::max(1, int((list.h - sc(26)) / sc(30)));
      const int top = std::max(0, n - vis);
      if (top > 0) {
        list.w -= sc(20);
        if (ui_.hovered(listAll) && win_.scroll() != 0) pcScroll_ -= win_.scroll() > 0 ? 2.f : -2.f;
        Rect up{list.x + list.w, list.y + sc(2), sc(18), sc(18)}, dn{up.x, list.y + list.h - sc(20), sc(18), sc(18)};
        Rect tr{up.x, up.y + sc(18), sc(18), dn.y - up.y - sc(18)};
        if (btn(up, "▲")) pcScroll_ -= 1;
        if (btn(dn, "▼")) pcScroll_ += 1;
        ui_.rect(tr, vec4(0.88f, 0.88f, 0.88f, 1));
        const float th = std::max(sc(20), tr.h * float(vis) / float(n));
        if (ui_.hovered(tr) && ui_.mouseDown) pcScroll_ = std::round((ui_.mouse.y - tr.y - th / 2) / std::max(1.f, tr.h - th) * float(top));
        pcScroll_ = std::clamp(pcScroll_, 0.f, float(top));
        bevel(Rect{tr.x, tr.y + (tr.h - th) * pcScroll_ / float(top), tr.w, th}, true);
      } else pcScroll_ = 0;
    };
    auto header = [&](const char* a, const char* b2, const char* c) {
      ui_.text(vec2(list.x + sc(10), ry), a, Font::Bold, 12, DIM);
      ui_.text(vec2(list.x + list.w * 0.50f, ry), b2, Font::Bold, 12, DIM);
      ui_.text(vec2(list.x + list.w - sc(10), ry), c, Font::Bold, 12, DIM, Align::Right);
      ry += sc(22);
    };
    auto rowAt = [&](int i, Icon ic, const std::string& name, const std::string& mid, const std::string& price) {
      if (i < int(pcScroll_)) return true;
      Rect row{list.x + sc(4), ry - sc(2), list.w - sc(8), sc(28)};
      if (row.y + row.h > list.y + list.h) return false;
      bool sel = pcSel_ == i;
      if (sel) ui_.rect(row, NAVY);
      else if (ui_.hovered(row)) ui_.rect(row, vec4(0.85f, 0.88f, 0.95f, 1));
      vec4 tc = sel ? WHITE : INK;
      ui_.icon(Rect{row.x + sc(4), row.y + sc(5), sc(18), sc(18)}, ic, tc);
      ui_.text(vec2(row.x + sc(28), row.y + sc(5)), clip(name, Font::SemiBold, T, list.w * 0.47f - sc(30)), Font::SemiBold, T, tc);
      ui_.text(vec2(list.x + list.w * 0.50f, row.y + sc(6)), clip(mid, Font::Medium, 12, list.w * 0.30f), Font::Medium, 12, tc);
      ui_.text(vec2(list.x + list.w - sc(10), row.y + sc(5)), price, Font::SemiBold, T, tc, Align::Right);
      if (ui_.hovered(row) && ui_.clicked) pcSel_ = i;
      ry += sc(30);
      return true;
    };
    float dy = list.y + list.h + sc(10);
    float dw = listAll.w;
    auto para = [&](const std::string& t, Font f = Font::Regular, float px = 13, vec4 c = INK) {
      for (auto& l : wrapText(ui_, t, f, px, dw)) {
        if (dy > body.y + body.h - sc(16)) break;
        ui_.text(vec2(body.x, dy), l, f, px, c);
        dy += sc(px + 5);
      }
    };
    if (pcTab_ == 0) {
      std::vector<const CatalogItem*> items;
      for (auto& c : catalog()) {
        if (!itemAvailable(c)) continue;
        const bool r = c.category == "rru", a = c.category == "antenna";
        const bool show[] = {true, a, r && c.tech == "GSM", r && c.tech == "UMTS", r && (c.tech == "LTE" || c.tech2 == "LTE") && c.band <= 900, r && c.tech == "LTE" && c.band == 1800,
                             r && c.tech == "LTE" && c.band == 2600, r && c.tech == "LTE" && c.band == 2595, r && c.tech == "NR", !r && !a};
        if (show[std::clamp(pcFilter_, 0, 9)]) items.push_back(&c);
      }
      // w obrębie jednego rodzaju najnowsze modele na górze
      if (pcFilter_ > 0) std::stable_sort(items.begin(), items.end(), [](auto* a, auto* b) { return a->from > b->from; });
      if (pcSel_ < 0 || pcModel_.empty()) pcSel_ = std::clamp(pcSel_, 0, std::max(0, int(items.size()) - 1));
      else {   // lista zmienia się z czasem gry – trzymamy wybrany model, nie numer wiersza
        pcSel_ = 0;
        for (size_t i = 0; i < items.size(); i++)
          if (items[i]->model == pcModel_) pcSel_ = int(i);
      }
      if (items.empty()) para("Nic takiego nie ma teraz w sprzedaży.");
      scrollList(int(items.size()));
      header("Producent / model", "Pasma", "Cena");
      for (size_t i = 0; i < items.size(); i++) {
        const CatalogItem& c = *items[i];
        bool cabDev = c.category != "antenna" && c.category != "rru";
        std::string bands = c.category == "antenna"
                                ? (c.lbLo > 0 ? std::to_string(int(c.lbLo)) + "–" + std::to_string(int(c.lbHi)) : "") + (c.hbLo > 0 ? (c.lbLo > 0 ? " / " : "") + std::to_string(int(c.hbLo)) + "–" + std::to_string(int(c.hbHi)) : "") + " MHz"
                            : cabDev ? std::string("szafa stacji")
                                     : itemBands(c) + " · " +
                                           (c.tech == "GSM" ? std::to_string(c.trx) + " TRX"
                                                            : (c.aau ? "AAU " : "") + std::to_string(c.mimo) + "T" + std::to_string(c.mimo) + "R");
        std::string kind = c.category == "antenna" ? "Antena · " : c.category == "rru" ? "RRU · " : "Szafa · ";
        if (!rowAt(int(i), c.category == "antenna" ? Icon::Antenna : cabDev ? Icon::Server : Icon::RadioTower, kind + c.name, bands, fmtMoney(itemPrice(c)))) break;
      }
      pcModel_ = pcSel_ >= 0 && pcSel_ < int(items.size()) ? items[size_t(pcSel_)]->model : "";
      if ((pcSel_ < 0 || pcSel_ >= int(items.size())) && !items.empty()) pcSel_ = 0;
      if (pcSel_ >= 0 && pcSel_ < int(items.size())) {
        const CatalogItem& c = *items[pcSel_];
        preview(pv, c.proto, c.brand + " – model 3D");
        ui_.text(vec2(body.x, dy), c.brand + " · " + c.name, Font::Bold, 14, INK);
        dy += sc(22);
        para(c.desc);
        char spec[160];
        if (c.category == "antenna") {
          int lb = 0, hb = 0;
          auto mit = map_.base.station.models.find(c.proto);
          if (mit != map_.base.station.models.end())
            for (auto& pp : mit->second.ports) (pp.first.rfind("lb", 0) == 0 ? lb : hb)++;
          std::snprintf(spec, sizeof(spec), "Zysk %.1f dBi · wiązka %.0f° · porty: %d × niskie + %d × wysokie · w sprzedaży do %d r.", c.gain, c.hbw, lb, hb, int(c.to));
        } else if (c.category == "rru") {
          std::string gainS = c.aau ? " · zysk " + std::to_string(int(c.gain)) + " dBi" : "";
          std::snprintf(spec, sizeof(spec), "%s%dT%dR · moc %.0f W · %d %s%s · w sprzedaży do %d r.", c.aau ? "Antena aktywna · " : "", c.mimo, c.mimo, c.powerW, c.trx,
                        c.tech == "GSM" ? "TRX" : "nośne", gainS.c_str(), int(c.to));
        }
        else std::snprintf(spec, sizeof(spec), "Montaż w szafie zewnętrznej stacji (bazy lub na działce).");
        para(spec, Font::Medium, 12, DIM);
        if (c.category == "rru") {
          const int lic = licenceOf(c);
          const std::string ln = bandName(layerCode(c.tech2.empty() ? c.tech : c.tech2, c.band));
          if (licences_.count(lic) && bandOff(layerCode(c.tech2.empty() ? c.tech : c.tech2, c.band))) para("Masz rezerwację 900 MHz, ale " + ln + " nie ma przydzielonego kanału – ustaw go w programie UKE → Podział 900 MHz.", Font::SemiBold, 12, vec4(0.7f, 0.35f, 0, 1));
          else if (licences_.count(lic)) para("Masz rezerwację na to pasmo (" + ln + ").", Font::SemiBold, 12, vec4(0, 0.4f, 0.1f, 1));
          else para("Nie masz rezerwacji " + ln + " – to radio nie będzie nadawać, dopóki jej nie wylicytujesz.", Font::SemiBold, 12, vec4(0.7f, 0.1f, 0.1f, 1));
        }
        // miejsce dostawy: baza (kurier) albo plac wybranej stacji
        std::vector<int> dests{-1};
        for (size_t k = 0; k < sites_.size(); k++)
          if (sites_[k].station) dests.push_back(int(k));
        if (pcDest_ >= int(dests.size())) pcDest_ = 0;
        int dst = dests[size_t(pcDest_)];
        Rect dr{pv.x, pv.y + pv.h + sc(8), pv.w, sc(26)};
        if (btn(dr, clip("Dostawa: " + (dst < 0 ? std::string("baza (kurier)") : siteName(sites_[size_t(dst)].id)), Font::SemiBold, T, dr.w - sc(12)), dests.size() > 1))
          pcDest_ = (pcDest_ + 1) % int(dests.size());
        if (btn(Rect{pv.x, dr.y + dr.h + sc(6), pv.w, sc(28)}, "Zamów – " + fmtMoney(itemPrice(c)), money_ >= itemPrice(c)))
          orderModel(c.model, dst < 0 ? std::string() : sites_[size_t(dst)].id);
        ui_.text(vec2(pv.x + pv.w / 2, dr.y + dr.h + sc(40)), "dostawa: 2 dni robocze", Font::Medium, 11, DIM, Align::Center);
      }
      if (!deliveries_.empty()) {
        std::string w = "W drodze: ";
        for (size_t i = 0; i < deliveries_.size() && i < 3; i++) {
          const CatalogItem* c = catalogFind(deliveries_[i].model);
          w += (i ? ", " : "") + (c ? c->name : deliveries_[i].model) + " (" + dstr(deliveries_[i].t) + ")";
        }
        ui_.text(vec2(body.x, body.y + body.h - sc(16)), clip(w, Font::Medium, 12, list.w), Font::Medium, 12, NAVY);
      }
    } else if (pcTab_ == 1) {
      std::vector<const LinkDef*> items;
      for (auto& l : linkCatalog())
        if (year >= l.from && year < l.to) items.push_back(&l);
      scrollList(int(items.size()));
      header("Radiolinia (para)", "Pasmo · przepustowość · zasięg", "Cena");
      for (size_t i = 0; i < items.size(); i++) {
        const LinkDef& l = *items[i];
        char mid[96];
        if (l.capMbps >= 1000) std::snprintf(mid, sizeof(mid), "%.0f GHz · %.0f Gbit/s · %.0f km", l.ghz, l.capMbps / 1000.f, l.maxKm);
        else std::snprintf(mid, sizeof(mid), "%.0f GHz · %.0f Mbit/s · %.0f km", l.ghz, l.capMbps, l.maxKm);
        if (!rowAt(int(i), Icon::Wifi, l.name, mid, fmtMoney(l.price))) break;
      }
      if (items.empty()) para("Brak radiolinii w ofercie w tym roku.");
      if ((pcSel_ < 0 || pcSel_ >= int(items.size())) && !items.empty()) pcSel_ = 0;
      if (pcSel_ >= 0 && pcSel_ < int(items.size())) {
        const LinkDef& l = *items[pcSel_];
        preview(pv, l.proto, l.brand + " – ODU z anteną");
        ui_.text(vec2(body.x, dy), l.name, Font::Bold, 14, INK);
        dy += sc(22);
        para(l.desc);
        char spec[200];
        std::snprintf(spec, sizeof(spec), "Maks. przepustowość %.0f Mbit/s · zasięg do %.0f km · opłata UKE %d zł/mies. · w sprzedaży do %d r.", l.capMbps, l.maxKm,
                      l.feeMonth, int(l.to));
        para(spec, Font::Medium, 12, DIM);
        para("Radiolinię zamawia się razem z montażem na stacji (program Stacje): potrzebna jest widoczność między masztami.", Font::Medium, 12, NAVY);
      }
    } else if (pcTab_ == 3) {
      // zwroty: hurtownia odbiera kartony, które nie są zamontowane
      auto items = returnItems();
      scrollList(int(items.size()));
      header("Sprzęt", "Gdzie jest", "Zwrot");
      for (size_t i = 0; i < items.size(); i++) {
        const DeviceDef* d = deviceDef(items[i].id);
        const std::string kind = !d ? "" : d->category == "antenna" ? "Antena · " : d->category == "rru" ? "RRU · " : "Szafa · ";
        if (!rowAt(int(i), !d || d->category == "antenna" ? Icon::Antenna : d->category == "rru" ? Icon::RadioTower : Icon::Server, kind + (d ? d->name : items[i].id),
                   items[i].where, items[i].why.empty() ? fmtMoney(items[i].price) : "–")) break;
      }
      if (items.empty()) para("Nie masz dokupionego sprzętu, który można oddać.");
      if ((pcSel_ < 0 || pcSel_ >= int(items.size())) && !items.empty()) pcSel_ = 0;
      if (pcSel_ >= 0 && pcSel_ < int(items.size())) {
        const ReturnItem it = items[size_t(pcSel_)];
        const DeviceDef* d = deviceDef(it.id);
        const std::string name = d ? d->name : it.id, model = d ? d->model : "";
        if (d) preview(pv, d->proto, name);
        ui_.text(vec2(body.x, dy), name, Font::Bold, 14, INK);
        dy += sc(22);
        para("Miejsce: " + it.where + ".");
        if (!it.why.empty()) para("Teraz nie można oddać: " + it.why + ".", Font::SemiBold, 12, vec4(0.7f, 0.1f, 0.1f, 1));
        para("Kurier odbiera sprzęt z placu albo z bazy, a pieniądze wracają od razu: 80% dzisiejszej ceny, 40% za modele wycofane ze sprzedaży.", Font::Medium, 12, DIM);
        std::vector<std::string> same;
        for (auto& r : items)
          if (const DeviceDef* q = deviceDef(r.id); q && q->model == model && r.why.empty()) same.push_back(r.id);
        auto give = [&](const std::vector<std::string>& ids) {
          int sum = 0;
          for (auto& id : ids) sum += returnDevice(id);
          if (sum > 0) toast("Zwrot przyjęty: " + name + (ids.size() > 1 ? " × " + std::to_string(ids.size()) : "") + ", +" + fmtMoney(sum));
          pcSel_ = -1;
        };
        Rect r1{pv.x, pv.y + pv.h + sc(8), pv.w, sc(28)};
        if (btn(r1, it.why.empty() ? "Zwróć – " + fmtMoney(it.price) : "Zwróć", it.why.empty())) give({it.id});
        else if (same.size() > 1 && it.why.empty() &&
                 btn(Rect{r1.x, r1.y + sc(34), r1.w, sc(28)}, "Zwróć wszystkie wolne (" + std::to_string(same.size()) + ") – " + fmtMoney(it.price * int(same.size()))))
          give(same);
      }
    } else {
      // wieże: wybór konstrukcji i działki – wykonawca buduje ją od razu na wskazanym miejscu
      std::vector<const TowerDef*> items;
      for (auto& t : towerCatalog())
        if (year >= t.from && year < t.to) items.push_back(&t);
      scrollList(int(items.size()));
      header("Konstrukcja", "Wysokość · czas budowy", "Cena");
      for (size_t i = 0; i < items.size(); i++) {
        const TowerDef& t = *items[i];
        char mid[80];
        std::snprintf(mid, sizeof(mid), "%.0f m · ok. %d dni", t.height, t.buildDays);
        if (!rowAt(int(i), t.roof ? Icon::Building : Icon::RadioTower, t.name, mid, fmtMoney(t.price))) break;
      }
      if ((pcSel_ < 0 || pcSel_ >= int(items.size())) && !items.empty()) pcSel_ = 0;
      if (pcSel_ >= 0 && pcSel_ < int(items.size())) {
        const TowerDef& t = *items[pcSel_];
        preview(pv, t.proto, t.name);
        ui_.text(vec2(body.x, dy), t.name, Font::Bold, 14, INK);
        dy += sc(22);
        para(t.desc);
        // działki wydzierżawione, bez wieży, pasujące (dach / grunt)
        std::vector<const Plot*> free;
        for (auto& p : plots_) {
          if (!plotLeased(p.id)) continue;
          bool used = false;
          for (auto& st : sites_) used |= st.plotId == p.id;
          if (!used && (p.kind == "dach") == t.roof) free.push_back(&p);
        }
        float by = pv.y + pv.h + sc(8);
        if (free.empty()) {
          ui_.text(vec2(pv.x, by), t.roof ? "Brak wolnego dachu – wydzierżaw dach bloku" : "Brak wolnej działki – wydzierżaw w programie Działki",
                   Font::Medium, 11, vec4(0.6f, 0.1f, 0.1f, 1));
        } else {
          if (pcSel2_ < 0 || pcSel2_ >= int(free.size())) pcSel2_ = 0;
          const Plot& p = *free[pcSel2_];
          Rect pr{pv.x, by, pv.w, sc(26)};
          if (btn(Rect{pr.x, pr.y, sc(26), pr.h}, "<")) pcSel2_ = (pcSel2_ + int(free.size()) - 1) % int(free.size());
          bevel(Rect{pr.x + sc(30), pr.y, pr.w - sc(60), pr.h}, false);
          ui_.rect(Rect{pr.x + sc(32), pr.y + sc(2), pr.w - sc(64), pr.h - sc(4)}, WHITE);
          ui_.text(vec2(pr.x + pr.w / 2, pr.y + sc(5)), clip(p.place, Font::SemiBold, 12, pr.w - sc(70)), Font::SemiBold, 12, INK, Align::Center);
          if (btn(Rect{pr.x + pr.w - sc(26), pr.y, sc(26), pr.h}, ">")) pcSel2_ = (pcSel2_ + 1) % int(free.size());
          std::string why;
          if (btn(Rect{pv.x, by + sc(32), pv.w, sc(28)}, "Zleć budowę – " + fmtMoney(t.price), money_ >= t.price)) {
            if (orderTower(t.model, p.id, &why)) pcApp_ = 7, pcSel_ = int(sites_.size()) - 1;
            else toast(why);
          }
        }
      }
    }
  } else if (pcApp_ == 2) {
    // ===== DZIAŁKI: zakładki – działki i dachy / wieże konkurencji (kolokacja)
    if (btn(Rect{body.x, y0, sc(170), sc(24)}, pcTab_ == 0 ? "[ Działki i dachy ]" : "Działki i dachy")) pcTab_ = 0, pcSel_ = -1;
    if (btn(Rect{body.x + sc(176), y0, sc(200), sc(24)}, pcTab_ == 1 ? "[ Wieże konkurencji ]" : "Wieże konkurencji")) pcTab_ = 1, pcSel_ = -1;
    y0 += sc(30);
    body.h -= sc(30);
    if (pcTab_ == 1) {
      float lw = body.w * 0.55f;
      Rect list{body.x, y0, lw, body.h};
      bevel(list, false);
      ui_.rect(list.inset(2), WHITE);
      float ry = list.y + sc(6);
      std::vector<int> idx;
      for (size_t i = 0; i < rivals_.size(); i++)
        if (rivalBuilt(rivals_[i])) idx.push_back(int(i));
      if (idx.empty()) ui_.text(vec2(list.x + sc(10), ry + sc(4)), noRivals_ ? "Grasz bez konkurencji." : "Konkurencja nie ma jeszcze wież.", Font::Medium, 12, DIM);
      for (size_t n = 0; n < idx.size(); n++) {
        const RivalTower& r = rivals_[size_t(idx[n])];
        Rect row{list.x + sc(4), ry - sc(2), list.w - sc(8), sc(40)};
        if (row.y + row.h > list.y + list.h) break;
        bool sel = pcSel_ == int(n);
        if (sel) ui_.rect(row, NAVY);
        else if (ui_.hovered(row)) ui_.rect(row, vec4(0.85f, 0.88f, 0.95f, 1));
        vec4 tc = sel ? WHITE : INK;
        const RivalOp& o = rivalOps()[size_t(r.op)];
        ui_.rect(Rect{row.x + sc(6), row.y + sc(6), sc(10), sc(10)}, o.color, sc(2));
        ui_.text(vec2(row.x + sc(22), row.y + sc(3)), o.name + " – " + map_.towns[size_t(r.town)].name, Font::SemiBold, T, tc);
        const TowerDef* td = towerFind(r.tower);
        std::string st = coloSiteOf(idx[n]) >= 0 ? "NASZA KOLOKACJA" : "";
        for (auto& q : coloReqs_)
          if (q.rival == idx[n]) st = "wniosek – odpowiedź " + dstr(q.answerAt);
        ui_.text(vec2(row.x + sc(22), row.y + sc(20)), (td ? td->name : r.tower) + " · " + fmtMoney(coloRentFor(idx[n])) + " / mies.", Font::Medium, 11,
                 sel ? vec4(0.85f, 0.88f, 1, 1) : DIM);
        if (!st.empty()) ui_.text(vec2(row.x + row.w - sc(8), row.y + sc(3)), st, Font::Bold, 11, sel ? WHITE : vec4(0, 0.45f, 0.1f, 1), Align::Right);
        if (ui_.hovered(row) && ui_.clicked) pcSel_ = int(n);
        ry += sc(42);
      }
      float dx = list.x + list.w + sc(12), dw = body.x + body.w - dx, dy = y0;
      for (auto& l : wrapText(ui_, "Kolokacja u konkurencji: wynajmujesz miejsce na cudzej wieży – stawiasz własną szafę w wolnym rogu placu i "
                                   "wieszasz anteny i RRU na drugich rurach masztów sektorowych (pierwsze zajmuje operator wieży). Bez budowy "
                                   "i pozwoleń – płacisz tylko czynsz. Sprzęt montujesz sam, jak na własnej stacji.",
                              Font::Regular, 12, dw - sc(10))) {
        ui_.text(vec2(dx, dy), l, Font::Regular, 12, DIM);
        dy += sc(16);
      }
      dy += sc(10);
      if (pcSel_ >= 0 && pcSel_ < int(idx.size())) {
        int ri = idx[size_t(pcSel_)];
        bool pending = false;
        for (auto& q : coloReqs_) pending |= q.rival == ri;
        if (coloSiteOf(ri) >= 0) ui_.text(vec2(dx, dy), "Stacja działa – zobacz program Stacje", Font::SemiBold, 12, vec4(0, 0.4f, 0.1f, 1));
        else if (pending) ui_.text(vec2(dx, dy), "Wniosek wysłany – czekasz na odpowiedź", Font::SemiBold, 12, NAVY);
        else if (btn(Rect{dx, dy, dw - sc(10), sc(28)}, "Wynajmij miejsce – " + fmtMoney(coloRentFor(ri)) + " / mies.")) requestColo(ri);
      }
    } else {
    float lw = body.w * 0.55f;
    Rect list{body.x, y0, lw, body.h};
    bevel(list, false);
    ui_.rect(list.inset(2), WHITE);
    float ry = list.y + sc(6);
    auto leased = [&](const std::string& id) {
      for (auto& l : leasedPlots_)
        if (l.id == id) return true;
      return false;
    };
    for (size_t i = 0; i < plots_.size(); i++) {
      const Plot& p = plots_[i];
      Rect row{list.x + sc(4), ry - sc(2), list.w - sc(8), sc(40)};
      if (row.y + row.h > list.y + list.h) break;
      bool sel = pcSel_ == int(i);
      if (sel) ui_.rect(row, NAVY);
      else if (ui_.hovered(row)) ui_.rect(row, vec4(0.85f, 0.88f, 0.95f, 1));
      vec4 tc = sel ? WHITE : INK;
      ui_.text(vec2(row.x + sc(8), row.y + sc(3)), p.place, Font::SemiBold, T, tc);
      char sub[128];
      std::snprintf(sub, sizeof(sub), "%s · %d m² · %.0f m n.p.m. · %s / mies.", p.kind.c_str(), int(p.area), p.elevation, fmtMoney(p.rent).c_str());
      ui_.text(vec2(row.x + sc(8), row.y + sc(20)), sub, Font::Medium, 11, sel ? vec4(0.85f, 0.88f, 1, 1) : DIM);
      if (leased(p.id)) ui_.text(vec2(row.x + row.w - sc(8), row.y + sc(3)), "WYDZIERŻAWIONA", Font::Bold, 11, sel ? WHITE : vec4(0, 0.45f, 0.1f, 1), Align::Right);
      if (ui_.hovered(row) && ui_.clicked) pcSel_ = int(i);
      ry += sc(42);
    }
    // mapa z działkami
    Rect mp{body.x + lw + sc(10), y0, body.w - lw - sc(10), body.w - lw - sc(10)};
    mp.h = std::min(mp.h, body.h * 0.62f);
    mp.w = mp.h;
    bevel(mp, false);
    Rect img = mp.inset(2);
    ui_.image(img, minimapTex_);
    auto toS = [&](vec3 p) { return vec2(img.x + (p.x + map_.size / 2) / map_.size * img.w, img.y + (p.z + map_.size / 2) / map_.size * img.h); };
    for (size_t i = 0; i < plots_.size(); i++) {
      vec2 q = toS(plots_[i].pos);
      float r = sc(pcSel_ == int(i) ? 6 : 4);
      ui_.rect(Rect{q.x - r, q.y - r, r * 2, r * 2}, leased(plots_[i].id) ? vec4(0.2f, 0.5f, 1, 1) : vec4(1, 1, 1, 0.9f), r, 1.5f, BLACK);
    }
    if (map_.base.valid) {
      vec2 q = toS(map_.base.garage);
      ui_.rect(Rect{q.x - sc(5), q.y - sc(5), sc(10), sc(10)}, theme::accent, sc(2), 1.5f, BLACK);
    }
    float dy = mp.y + mp.h + sc(10), dx = mp.x;
    if (pcSel_ >= 0 && pcSel_ < int(plots_.size())) {
      const Plot& p = plots_[pcSel_];
      float dist = map_.base.valid ? glm::length(vec2(p.pos.x - map_.base.garage.x, p.pos.z - map_.base.garage.z)) : 0;
      ui_.text(vec2(dx, dy), "Właściciel: " + p.owner, Font::SemiBold, 12, INK);
      dy += sc(18);
      char b2[96];
      std::snprintf(b2, sizeof(b2), "Odległość od bazy: %.1f km", dist / 1000.f);
      ui_.text(vec2(dx, dy), b2, Font::Medium, 12, INK);
      dy += sc(24);
      bool l = leased(p.id);
      if (!l && btn(Rect{dx, dy, mp.w, sc(26)}, "Podpisz umowę dzierżawy")) {
        leasedPlots_.push_back({p.id, p.rent, clock_.minutes});
        mail(p.owner, "Umowa dzierżawy podpisana", "Umowa dzierżawy terenu: " + p.place + " na 10 lat. Czynsz " + fmtMoney(p.rent) +
                                                      " miesięcznie (płatny z góry). Pozwolenie na budowę wieży – w przygotowaniu.");
      }
      if (l && btn(Rect{dx, dy, mp.w, sc(26)}, "Wypowiedz umowę")) {
        for (size_t k = 0; k < leasedPlots_.size(); k++)
          if (leasedPlots_[k].id == p.id) leasedPlots_.erase(leasedPlots_.begin() + k);
      }
      dy += sc(32);
      const Site* onPlot = nullptr;
      for (auto& st : sites_)
        if (st.plotId == p.id) onPlot = &st;
      if (onPlot) {
        ui_.text(vec2(dx, dy + sc(4)), onPlot->built ? "Stoi tu wieża – zobacz program Stacje" : "Wieża w budowie, odbiór " + dstr(onPlot->buildEnd),
                 Font::SemiBold, 12, vec4(0, 0.4f, 0.1f, 1));
      } else if (btn(Rect{dx, dy, mp.w, sc(26)}, "Zleć budowę wieży…", l)) {
        pcApp_ = 1;
        pcTab_ = 2;
        pcSel_ = p.kind == "dach" ? 0 : 3;
        pcSel2_ = -1;
      }
    }
    }   // zakładka działek
  } else if (pcApp_ == 3) {
    // ===== UKE
    tabs({"Moje pasma i przetargi", "Kto ma jakie bloki", "Podział 900 MHz"});
    if (pcTab_ == 1) {
      // podział pasm między operatorów: pasek = całe pasmo (łącze w dół), odcinek = blok
      struct Row { int lic; const char* name; };
      const Row ROWS[] = {{700, "700 MHz"}, {800, "800 MHz (LTE)"}, {900, "900 MHz (GSM / UMTS / LTE)"}, {1800, "1800 MHz (GSM / LTE)"}, {2100, "2100 MHz (UMTS)"},
                          {2595, "2600 MHz TDD (LTE)"}, {2600, "2600 MHz FDD (LTE)"}, {3600, "3,4–3,8 GHz (5G)"}};
      const vec4 OURS(0.05f, 0.55f, 0.2f, 1), FREE(0.86f, 0.86f, 0.86f, 1);
      auto opName = [&](int op) { return op == -2 ? opName_ : op < 0 ? std::string("wolne") : rivalOps()[size_t(op)].name; };
      auto opCol = [&](int op) { return op == -2 ? OURS : op < 0 ? FREE : rivalOps()[size_t(op)].color; };
      float lx = body.x;
      for (int op : {-2, 0, 1, 2, 3, -1}) {
        if (noRivals_ && op >= 0) continue;
        ui_.rect(Rect{lx, y0 + sc(2), sc(14), sc(14)}, opCol(op), 0, 1, DARK);
        ui_.text(vec2(lx + sc(20), y0), opName(op), Font::SemiBold, T, INK);
        lx += sc(20) + ui_.measure(opName(op), Font::SemiBold, T).x + sc(22);
      }
      std::string tip = "Najedź na blok, żeby zobaczyć dokładny zakres.";
      const float top = y0 + sc(28), rh = std::min(sc(78), (body.y + body.h - sc(26) - top) / 8.f);
      for (int i = 0; i < 8; i++) {
        const float y = top + rh * float(i), bh = std::max(sc(20), rh - sc(38));
        float lo = 0, hi = 1;
        auto segs = bandMap(ROWS[i].lic, lo, hi);
        ui_.text(vec2(body.x, y), ROWS[i].name, Font::Bold, 12.5f, INK);
        // najbliższy przetarg na to pasmo
        for (auto& d : auctionDefs())
          if (d.band == ROWS[i].lic && clock_.minutes < minutesOf(d.dy, d.dm, d.dd, 12)) {
            const double a = minutesOf(d.ay, d.am, d.ad, 9);
            ui_.text(vec2(body.x + body.w, y), clock_.minutes >= a ? "przetarg otwarty do " + dstr(minutesOf(d.dy, d.dm, d.dd, 12)) : "przetarg od " + dstr(a), Font::Medium, 11.5f,
                     NAVY, Align::Right);
            break;
          }
        Rect bar{body.x, y + sc(17), body.w, bh};
        for (auto& s : segs) {
          Rect r{bar.x + bar.w * (s.lo - lo) / (hi - lo), bar.y, bar.w * (s.hi - s.lo) / (hi - lo), bar.h};
          const bool hov = ui_.hovered(r);
          ui_.rect(r, opCol(s.op), 0, hov ? 2.f : 1.f, hov ? INK : WHITE);
          const std::string mh = mhzText(ROWS[i].lic, s.hi - s.lo);
          const vec4 tc = s.op == -1 ? DIM : WHITE;
          std::string both = opName(s.op) + " · " + mh;
          if (ui_.measure(both, Font::SemiBold, 11.5f).x > r.w - sc(6)) both = mh;
          if (ui_.measure(both, Font::SemiBold, 11.5f).x <= r.w - sc(4))
            ui_.text(vec2(r.x + r.w / 2, r.y + (r.h - sc(14)) / 2), both, Font::SemiBold, 11.5f, tc, Align::Center);
          if (hov) {
            char t[96];
            std::snprintf(t, sizeof(t), " · %.0f–%.0f MHz", s.lo, s.hi);
            tip = opName(s.op) + " · " + mh + t;
          }
        }
        char t[32];
        std::snprintf(t, sizeof(t), "%.0f", lo);
        ui_.text(vec2(bar.x, bar.y + bar.h + sc(1)), t, Font::Medium, 10, DIM);
        std::snprintf(t, sizeof(t), "%.0f", hi);
        ui_.text(vec2(bar.x + bar.w, bar.y + bar.h + sc(1)), t, Font::Medium, 10, DIM, Align::Right);
      }
      ui_.text(vec2(body.x, body.y + body.h - sc(18)), tip, Font::SemiBold, T, NAVY);
      return;
    }
    if (pcTab_ == 2) {
      // ===== podział rezerwacji 900 MHz między GSM, UMTS i LTE (refarming)
      float y = y0;
      const float all = spectrumOf(900).mhz, permit = std::min(spectrumOf(9021).mhz, all);
      const bool lteOk = year >= LTE900_FROM, pend = split900At_ >= 0;
      const vec4 COL[3] = {vec4(0.10f, 0.42f, 0.75f, 1), vec4(0.85f, 0.48f, 0.08f, 1), vec4(0.10f, 0.58f, 0.28f, 1)}, RED(0.7f, 0.1f, 0.1f, 1), GREEN(0, 0.4f, 0.1f, 1);
      const int B[3] = {900, 9021, 9004};
      auto mhz = [&](float v) { return mhzText(2595, v); };
      auto same = [&](const Split900& a, const Split900& b) { return std::abs(alloc900(9021, a) - alloc900(9021, b)) < 0.05f && std::abs(alloc900(9004, a) - alloc900(9004, b)) < 0.05f; };
      if (!split900Edit_) split900Draft_ = {alloc900(9021, pend ? split900New_ : split900_), alloc900(9004, pend ? split900New_ : split900_)}, split900Edit_ = true;
      Split900& d = split900Draft_;
      int radios[3] = {0, 0, 0};
      auto count = [&](const std::vector<SiteLayer>& v) {
        for (auto& L : v)
          for (int k = 0; k < 3; k++) radios[k] += L.band == B[k];
      };
      count(baseLayers());
      for (auto& s : sites_) count(siteLayers(s));
      ui_.text(vec2(body.x, y), "Twoja rezerwacja 900 MHz: " + mhzText(900, all), Font::Bold, 15, INK);
      y += sc(24);
      for (auto& l : wrapText(ui_, "To jedna wspólna pula: ile dostanie LTE i UMTS, tyle ubywa GSM. Szerszy kanał LTE to szybszy internet o zasięgu GSM 900, a GSM potrzebuje "
                                   "miejsca na rozmowy ze starszych telefonów – im mniej MHz, tym mniej TRX może nadawać w sektorze.", Font::Regular, 12, body.w - sc(10))) {
        ui_.text(vec2(body.x, y), l, Font::Regular, 12, DIM);
        y += sc(17);
      }
      y += sc(8);
      auto bar = [&](const std::string& name, const Split900& s, float h) {
        ui_.text(vec2(body.x, y), name, Font::SemiBold, 12, INK);
        y += sc(18);
        const Rect r{body.x, y, body.w - sc(10), h};
        bevel(r, false);
        float x = r.x + sc(2);
        const char* N[3] = {"GSM", "UMTS", "LTE"};
        for (int k = 0; k < 3; k++) {
          const float v = alloc900(B[k], s), bw = (r.w - sc(4)) * v / std::max(all, 0.1f);
          if (v < 0.05f) continue;
          ui_.rect(Rect{x, r.y + sc(2), bw, h - sc(4)}, COL[k], 0, 1, WHITE);
          ui_.text(vec2(x + bw / 2, r.y + (h - sc(16)) / 2), std::string(N[k]) + " " + mhz(v), Font::Bold, 13, WHITE, Align::Center);
          x += bw;
        }
        y += h + sc(10);
      };
      bar("Teraz", split900_, sc(34));
      bar(pend ? "Od nocy " + dstr(split900At_) : "Nowy podział", d, sc(44));
      // gotowe podziały
      ui_.text(vec2(body.x, y), "Typowe podziały:", Font::Bold, 13, INK);
      y += sc(20);
      const Split900 PRE[] = {{0, 0}, {5, 0}, {0, 5}, {4.2f, 3}, {5, 5}, {0, 10}};
      const float pw = (body.w - sc(10) - sc(6) * 2) / 3.f;
      int np = 0;
      for (auto& p : PRE) {
        if (p.umts > permit + 0.05f || (p.lte > 0 && !lteOk) || p.umts + p.lte > all + 0.05f) continue;
        std::string t;
        const char* N[3] = {"GSM ", "UMTS ", "LTE "};
        for (int k = 0; k < 3; k++)
          if (const float v = alloc900(B[k], p); v > 0.05f) t += (t.empty() ? "" : " + ") + std::string(N[k]) + mhz(v).substr(0, mhz(v).size() - 4);
        if (btn(Rect{body.x + float(np % 3) * (pw + sc(6)), y + float(np / 3) * sc(30), pw, sc(26)}, same(p, d) ? "[ " + t + " ]" : t, !pend)) d = p;
        np++;
      }
      y += float((np + 2) / 3) * sc(30) + sc(10);
      // wiersze: kanał, ile z tego wynika, liczba radii
      const std::vector<float> UM{0, 4.2f, 5, 10}, LT{0, 3, 5, 10};
      for (int k = 0; k < 3; k++) {
        const float v = alloc900(B[k], d);
        const Rect r{body.x, y, body.w - sc(10), sc(46)};
        bevel(r, false);
        ui_.rect(r.inset(2), WHITE);
        ui_.rect(Rect{r.x + sc(8), r.y + sc(8), sc(12), sc(30)}, COL[k]);
        ui_.text(vec2(r.x + sc(30), r.y + sc(6)), bandName(B[k]), Font::Bold, 13, INK);
        char b[96] = "";
        if (v < 0.05f) std::snprintf(b, sizeof(b), "%s", k == 1 && permit <= 0 ? "brak pozwolenia UMTS 900" : k == 2 && !lteOk ? "radia i zgoda od 2016 roku" : "wyłączone");
        else if (k == 0) std::snprintf(b, sizeof(b), "do %d TRX na sektor", std::max(1, gsmTrx(v)));
        else if (k == 1) std::snprintf(b, sizeof(b), v > 9.f ? "2 nośne" : v < 4.9f ? "1 nośna ściśnięta (84%% pojemności)" : "1 nośna");
        else std::snprintf(b, sizeof(b), "do %.0f Mbit/s na sektor (2T2R)", v * 7.5f);
        ui_.text(vec2(r.x + sc(30), r.y + sc(25)), b, Font::Medium, 12, DIM);
        const bool dead = v < 0.05f && radios[k] > 0;
        const std::string rt = dead ? "nadajników, które zamilkną: " + std::to_string(radios[k]) : v > 0.05f && !radios[k] ? "nie masz jeszcze takich nadajników" : "nadajników: " + std::to_string(radios[k]);
        ui_.text(vec2(r.x + r.w * 0.62f, r.y + sc(15)), rt, Font::SemiBold, 12, dead ? RED : INK, Align::Center);
        const float bx = r.x + r.w - sc(176);
        ui_.text(vec2(bx + sc(84), r.y + sc(14)), mhz(v), Font::Bold, 14, INK, Align::Center);
        if (k > 0) {
          const auto& O = k == 1 ? UM : LT;
          float& cur = k == 1 ? d.umts : d.lte;
          const float room = std::min(all - alloc900(B[3 - k], d), k == 1 ? permit : lteOk ? all : 0.f);
          float lo = -1, hi = -1;
          for (float o : O) {
            if (o < v - 0.05f) lo = o;
            if (hi < 0 && o > v + 0.05f && o <= room + 0.05f) hi = o;
          }
          if (btn(Rect{bx, r.y + sc(10), sc(34), sc(26)}, "−", !pend && lo >= 0)) cur = lo;
          if (btn(Rect{bx + sc(134), r.y + sc(10), sc(34), sc(26)}, "+", !pend && hi > 0)) cur = hi;
        }
        y += r.h + sc(5);
      }
      y += sc(8);
      if (pend) {
        ui_.text(vec2(body.x, y + sc(6)), "Przestrojenie w nocy " + dstr(split900At_) + " o 2:00", Font::SemiBold, T, NAVY);
        if (btn(Rect{body.x + sc(330), y, sc(150), sc(28)}, "Anuluj")) split900At_ = -1, split900Edit_ = false;
      } else if (btn(Rect{body.x, y, sc(300), sc(30)}, same(d, split900_) ? "Bez zmian" : "Przestrój sieć najbliższej nocy", !same(d, split900_))) {
        split900New_ = d;
        split900At_ = std::floor((clock_.minutes - 120.0) / 1440.0) * 1440.0 + 1440.0 + 120.0;
        toast("Pasmo 900 MHz: przestrojenie w nocy o 2:00");
      }
      return;
    }
    split900Edit_ = false;
    ui_.text(vec2(body.x, y0), "Twoje częstotliwości:", Font::Bold, 14, INK);
    float y = y0 + sc(22);
    const vec4 GREEN(0, 0.4f, 0.1f, 1);
    if (licences_.empty()) {
      ui_.text(vec2(body.x + sc(10), y), "brak rezerwacji", Font::SemiBold, T, DIM);
      y += sc(24);
    } else {
      const int cols = 4;
      const float gw = (body.w - sc(8) * float(cols - 1)) / float(cols), gh = sc(58);
      int k = 0;
      for (int b : licences_) {
        Spectrum q = spectrumOf(b);
        Rect c{body.x + float(k % cols) * (gw + sc(8)), y + float(k / cols) * (gh + sc(6)), gw, gh};
        bevel(c, false);
        ui_.rect(c.inset(2), WHITE);
        ui_.text(vec2(c.x + sc(8), c.y + sc(5)), (b == 900 ? std::string("Pasmo 900 MHz") : bandName(b)), Font::SemiBold, 12, INK);
        ui_.text(vec2(c.x + sc(8), c.y + sc(20)), b == 9021 && bandOff(b) ? std::string("wyłączone") : mhzText(b, b == 9021 ? alloc900(b) : q.mhz), Font::Bold, 15, b == 9021 && bandOff(b) ? DIM : GREEN);
        char t[64];
        std::snprintf(t, sizeof(t), "blok %s · pojemność ×%.2f", blockQuality(q.quality), specMul(b));
        std::string ts = t;
        if (size_t pt = ts.rfind('.'); pt != std::string::npos) ts[pt] = ',';
        if (b == 9021) ts = "z rezerwacji 900 MHz";
        if (b == 900) {
          ts.clear();
          for (int n : {900, 9021, 9004})
            if (!bandOff(n)) ts += (ts.empty() ? "" : " · ") + bandName(n).substr(0, bandName(n).find(' ')) + " " + mhzText(2595, alloc900(n)).substr(0, mhzText(2595, alloc900(n)).size() - 4);
        }
        if (b == 2595 && clock_.minutes < freeNetUntil()) ts = "20% darmowy internet do " + dstr(freeNetUntil());
        ui_.text(vec2(c.x + sc(8), c.y + sc(41)), clip(ts, Font::Medium, 10.5f, c.w - sc(12)), Font::Medium, 10.5f, DIM);
        k++;
      }
      y += float((k + cols - 1) / cols) * (gh + sc(6));
    }
    y += sc(8);
    ui_.text(vec2(body.x, y), "Przetargi i aukcje:", Font::Bold, 14, INK);
    if (noRivals_) ui_.text(vec2(body.x + body.w, y + sc(1)), "Bez konkurencji: cena wywoławcza wystarcza, wynik od razu  ·  kółko myszy – przewijanie", Font::Medium, 11.5f, DIM, Align::Right);
    y += sc(22);
    const auto& defs = auctionDefs();
    // najpierw otwarte i czekające na wpłatę, potem rozstrzygnięte od najnowszych
    std::vector<size_t> order;
    for (size_t i = 0; i < defs.size() && i < auctions_.size(); i++)
      if (auctions_[i].state == 1 || auctions_[i].state == 4) order.push_back(i);
    size_t nOpen = order.size();
    for (size_t i = 0; i < defs.size() && i < auctions_.size(); i++)
      if (auctions_[i].state == 2 || auctions_[i].state == 3) order.push_back(i);
    auto when = [&](size_t i) { return minutesOf(defs[i].dy, defs[i].dm, defs[i].dd, 12); };
    std::sort(order.begin() + long(nOpen), order.end(), [&](size_t a, size_t b) { return when(a) > when(b); });
    if (noRivals_) {   // wszystkie wolne pasma czekają naraz – lista się przewija
      if (ui_.hovered(body) && win_.scroll() != 0) pcScroll_ -= win_.scroll() > 0 ? 1.f : -1.f;
      pcScroll_ = std::clamp(pcScroll_, 0.f, std::max(0.f, float(order.size()) - 1.f));
      order.erase(order.begin(), order.begin() + std::min(long(pcScroll_), long(order.size())));
    }
    for (size_t i : order) {
      const AuctionDef& d = defs[i];
      Auction& a = auctions_[i];
      Rect box{body.x, y, body.w, a.state == 1 ? sc(152) : a.state == 4 ? sc(84) : sc(46)};
      if (box.y + box.h > body.y + body.h) break;
      bevel(box, false);
      ui_.rect(box.inset(2), WHITE);
      ui_.text(vec2(box.x + sc(10), box.y + sc(6)), d.title, Font::Bold, T, INK);
      const char* st = a.state == 1 ? "OTWARTY" : a.state == 2 ? "WYGRANY" : a.state == 4 ? "DO ZAPŁATY" : "PRZEGRANY";
      ui_.text(vec2(box.x + box.w - sc(10), box.y + sc(6)), st, Font::Bold, 12, a.state == 2 ? vec4(0, 0.5f, 0.1f, 1) : a.state == 3 ? vec4(0.6f, 0.1f, 0.1f, 1) : NAVY, Align::Right);
      std::string sub = noRivals_ && a.state == 1 ? "Czeka na Twoją ofertę, bez terminu" : (a.state == 1 ? "Im wyższa oferta, tym lepszy blok. Rozstrzygnięcie " : "Rozstrzygnięcie ") + dstr(when(i));
      if ((a.state == 2 || a.state == 4) && a.block >= 0 && a.block < int(d.blocks.size())) {
        const BlockDef& B = d.blocks[size_t(a.block)];
        sub += " · blok " + mhzText(d.band, B.mhz) + " (" + B.range + " MHz, " + blockQuality(float(B.quality)) + ")";
      }
      ui_.text(vec2(box.x + sc(10), box.y + sc(24)), sub, Font::Medium, 12, DIM);
      if (a.state == 1) {
        const float lo = float(d.minPrice) * d.blocks.front().mul;
        if (a.draft <= 0) a.draft = a.bid > 0 ? a.bid : lo;
        // bloki: klik ustawia ofertę z zapasem na przebicie; szansa zależy od nieznanej oferty konkurencji
        const int nb = int(d.blocks.size());
        const float cw = (box.w - sc(20) - sc(6) * float(nb - 1)) / float(nb), ch = sc(62), cy = box.y + sc(44);
        for (int k = 0; k < nb; k++) {
          const BlockDef& B = d.blocks[size_t(k)];
          const float start = float(d.minPrice) * B.mul;
          const float chance = noRivals_ ? float(auctionBlock(d, a.draft) == k) : std::clamp((a.draft / start - 1.05f) / 0.6f, 0.f, 1.f);
          Rect c{box.x + sc(10) + float(k) * (cw + sc(6)), cy, cw, ch};
          bool hov = ui_.hovered(c);
          ui_.rect(c, chance > 0 ? vec4(0.86f, 0.95f, 0.86f, 1) : hov ? vec4(0.93f, 0.95f, 1, 1) : vec4(0.95f, 0.95f, 0.95f, 1), 0, 1, chance > 0 ? GREEN : vec4(0.6f, 0.6f, 0.6f, 1));
          ui_.text(vec2(c.x + sc(7), c.y + sc(4)), mhzText(d.band, B.mhz), Font::Bold, 14, INK);
          ui_.text(vec2(c.x + sc(7), c.y + sc(22)), std::string("blok ") + blockQuality(float(B.quality)) + " · od " + fmtMoney(start), Font::Medium, 10.5f, DIM);
          ui_.text(vec2(c.x + sc(7), c.y + sc(41)), noRivals_ ? std::string(chance > 0 ? "dostaniesz ten blok" : a.draft < start ? "za niska oferta" : "wystarczy na lepszy") : chance > 0 ? "szansa ok. " + std::to_string(int(std::round(chance * 100))) + "%" : "za niska oferta", Font::SemiBold, 11.5f,
                   chance > 0 ? GREEN : DIM);
          if (hov && ui_.clicked) a.draft = std::ceil(start * (noRivals_ ? 1.f : 1.4f) / 10000.f) * 10000.f;
        }
        float bx = box.x + sc(10), by = box.y + sc(115);
        ui_.text(vec2(bx, by + sc(5)), "Twoja oferta:", Font::SemiBold, T, INK);
        bx += sc(110);
        if (btn(Rect{bx, by, sc(34), sc(26)}, "−")) a.draft = std::max(lo, a.draft - 50000.f);
        Rect f{bx + sc(40), by, sc(150), sc(26)};
        bevel(f, false);
        ui_.rect(f.inset(2), WHITE);
        ui_.text(vec2(f.x + f.w / 2, f.y + sc(5)), fmtMoney(a.draft), Font::SemiBold, T, INK, Align::Center);
        if (btn(Rect{f.x + f.w + sc(6), by, sc(34), sc(26)}, "+")) a.draft += 50000.f;
        // oferta blokuje kwotę na koncie (wadium); zmiana oferty zwraca poprzednią blokadę
        float avail = float(money_) + (a.paid ? a.bid : 0.f);
        if (btn(Rect{f.x + f.w + sc(48), by, sc(130), sc(26)}, a.bid > 0 ? "Zmień ofertę" : "Złóż ofertę", avail >= a.draft && a.draft != a.bid)) {
          if (a.paid) money_ += a.bid;
          a.bid = a.draft;
          money_ -= a.bid;
          a.paid = true;
          mail("UKE", "Przyjęto ofertę: " + bandName(d.band),
               "Twoja oferta " + fmtMoney(a.bid) + " została przyjęta. Kwota jest zablokowana na koncie do rozstrzygnięcia – przy przegranej wróci. "
               "Dostaniesz najlepszy blok, na jaki wystarczy oferta. Wynik zostanie ogłoszony po terminie.");
        }
        std::string info = a.bid > 0 ? std::string(a.paid ? "zablokowano: " : "złożono: ") + fmtMoney(a.bid) : avail < a.draft ? "za mało na koncie" : "";
        ui_.text(vec2(box.x + box.w - sc(10), by + sc(5)), info, Font::Medium, 12, NAVY, Align::Right);
      } else if (a.state == 4) {
        float bx = box.x + sc(10), by = box.y + sc(48);
        ui_.text(vec2(bx, by + sc(5)), "Wygrana – wpłać " + fmtMoney(a.bid) + " do " + dstr(a.payBy), Font::SemiBold, T, INK);
        if (btn(Rect{box.x + box.w - sc(150), by, sc(140), sc(26)}, "Zapłać", money_ >= a.bid)) {
          money_ -= a.bid;
          a.paid = true;
          updateMarket();
        }
      }
      y += box.h + sc(6);
    }
    if (order.empty()) ui_.text(vec2(body.x + sc(10), y), "Brak ogłoszonych przetargów. Komunikaty urzędu przyjdą pocztą.", Font::Medium, T, DIM);
  } else if (pcApp_ == 4) {
    // ===== FINANSE
    NetState ns = computeNetwork();
    float y = y0;
    auto row = [&](const std::string& k, const std::string& v, vec4 c = INK) {
      ui_.text(vec2(body.x + sc(10), y), k, Font::Medium, T, DIM);
      ui_.text(vec2(body.x + body.w * 0.48f, y), v, Font::SemiBold, T, c, Align::Right);
      y += sc(22);
    };
    ui_.text(vec2(body.x, y), "Stan firmy – " + dstr(clock_.minutes), Font::Bold, 15, INK);
    y += sc(30);
    row("Saldo konta", fmtMoney(money_), money_ < 0 ? vec4(0.7f, 0.1f, 0.1f, 1) : vec4(0, 0.35f, 0.1f, 1));
    row("Abonenci", std::to_string(clients_) + (prepaidF_ >= 1.f ? " (na kartę " + std::to_string(int(prepaidF_)) + ")" : std::string()));
    if (!ftth_.empty()) {
      const GameDate g = gameDate(clock_.minutes);
      row("Internet do domu", std::to_string(ftthSubs()) + " klientów, " + fmtMoney(float(ftthSubs()) * ftthArpu(float(g.year) + float(g.yday) / 365.f)) + "/mies.");
    }
    {
      int nb = 0;
      for (auto& L : biz_) nb += L.state == 3;
      if (nb) row("Łącza dla firm", std::to_string(nb) + " szt., " + fmtMoney(bizMonth()) + "/mies.");
    }
    if (const int hl = hurtSubs()) row("Hurt na światłowodzie", std::to_string(hl) + " linii, " + fmtMoney(hurtMonth()) + "/mies.");
    row("Pojemność sieci (abonenci)", std::to_string(capacitySubs()) + (blocked_ ? "  – przeciążenie!" : ""), blocked_ ? vec4(0.7f, 0.1f, 0.1f, 1) : INK);
    char b[96];
    std::snprintf(b, sizeof(b), "%.0f%% mapy (na zewnątrz %.0f%%)", coverage_, coverageOut_);
    row("Zasięg w budynkach", b);
    std::snprintf(b, sizeof(b), "%.0f z %.0f mieszkańców", coveredPop_, totalPop_);
    row("Ludność w zasięgu", b);
    row("Nadające sektory", std::to_string(ns.onAir) + " / 3");
    {
      double debt = 0, inst = 0;
      for (auto& l : loans_) debt += l.left, inst += l.payment;
      row("Kredyty do spłaty", loans_.empty() ? std::string("brak") : fmtMoney(debt) + " (rata " + fmtMoney(inst) + "/mies.)",
          loans_.empty() ? INK : vec4(0.6f, 0.1f, 0.1f, 1));
      std::snprintf(b, sizeof(b), "%.0f%%%s", awareness_ * 100.f, campaigns_.empty() ? "" : " – trwa kampania");
      row("Rozpoznawalność marki", b);
      float maxNow = 0, maxBusy = 0;
      for (auto& L : sectorLoads()) maxNow = std::max(maxNow, L.loadNow), maxBusy = std::max(maxBusy, L.loadBusy);
      std::snprintf(b, sizeof(b), "teraz do %.0f%%, w szczycie do %.0f%%", maxNow * 100.f, maxBusy * 100.f);
      row("Obciążenie sektorów", b, maxBusy > 1.f ? vec4(0.7f, 0.1f, 0.1f, 1) : maxBusy > 0.85f ? vec4(0.7f, 0.4f, 0.f, 1) : INK);
      int nt = 0;
      for (auto& t : tenants_) nt += t.state == 3;
      row("Czynsz za kolokację", nt ? fmtMoney(tenantRentMonth()) + "/mies. (" + std::to_string(nt) + " najemc.)" : std::string("brak najemców"),
          nt ? vec4(0, 0.35f, 0.1f, 1) : INK);
      std::snprintf(b, sizeof(b), "%s (×%.2f nowych umów)", compFactor_ >= 1.1f ? "słaba" : compFactor_ >= 0.95f ? "średnia" : "silna", compFactor_);
      if (!noRivals_) row("Konkurencja w zasięgu", b);
    }
    y += sc(8);
    row("Przychód w tym miesiącu", fmtMoney(monthIncome_), vec4(0, 0.35f, 0.1f, 1));
    row("Koszty w tym miesiącu", fmtMoney(-monthCost_), vec4(0.6f, 0.1f, 0.1f, 1));
    y += sc(8);
    ui_.text(vec2(body.x + sc(10), y), "Koszty stałe: łącze NordaNet " + fmtMoney(corePlan(corePlan_)->price) + "/mies., prąd stacji ~450 zł/mies.,",
             Font::Medium, 12, DIM);
    y += sc(18);
    ui_.text(vec2(body.x + sc(10), y), "dzierżawy działek: " + std::to_string(leasedPlots_.size()) + " umów, pensje monterów (" + std::to_string(staff_.size()) +
                 " os.): " + fmtMoney(staffWagesMonth()) + "/mies.," + (office_ > 0 ? " siedziba: " + fmtMoney(officeCostMonth()) + "/mies." : ""), Font::Medium, 12, DIM);
    // łącze główne bazy: cały ruch sieci (baza + stacje przez radiolinie) wychodzi tędy do sieci szkieletowej
    {
      y += sc(28);
      float lw = body.w * 0.48f;
      ui_.text(vec2(body.x + sc(10), y), "Łącze główne NordaNet", Font::Bold, 13, INK);
      y += sc(20);
      const CorePlan* cp = corePlan(corePlan_);
      float now = coreTraffic(false), busy = coreTraffic(true);
      std::snprintf(b, sizeof(b), "%s · ruch teraz %.2f, w szczycie %.2f Mbit/s (%.0f%%)", cp->name.c_str(), now, busy, busy / cp->mbps * 100.f);
      ui_.text(vec2(body.x + sc(10), y), clip(b, Font::SemiBold, 12, lw - sc(10)), Font::SemiBold, 12,
               busy > cp->mbps ? vec4(0.7f, 0.1f, 0.1f, 1) : busy > cp->mbps * 0.85f ? vec4(0.7f, 0.4f, 0.f, 1) : vec4(0, 0.35f, 0.1f, 1));
      y += sc(18);
      Rect bar{body.x + sc(10), y, lw - sc(20), sc(8)};
      ui_.rect(bar, vec4(0.8f, 0.8f, 0.8f, 1));
      float fr = std::clamp(busy / cp->mbps, 0.f, 1.f);
      ui_.rect(Rect{bar.x, bar.y, bar.w * fr, bar.h}, busy > cp->mbps * 0.85f ? vec4(0.8f, 0.3f, 0.1f, 1) : vec4(0.2f, 0.6f, 0.3f, 1));
      y += sc(16);
      GameDate gdc = gameDate(clock_.minutes);
      float yr = gdc.year + gdc.yday / 365.f;
      for (auto& p : corePlans()) {
        if (yr < p.from || yr >= p.to) continue;
        if (p.id != corePlan_ && p.mbps < cp->mbps * 0.4f) continue;   // dużo mniejsze pakiety tylko zasłaniałyby większe
        if (y > body.y + body.h - sc(28)) break;
        bool cur = p.id == corePlan_, ord = p.id == coreNext_ && coreSwitchAt_ > 0;
        ui_.text(vec2(body.x + sc(10), y + sc(4)), clip(p.name, Font::Medium, 12, lw * 0.55f), Font::Medium, 12, cur ? NAVY : INK);
        ui_.text(vec2(body.x + lw * 0.72f, y + sc(4)), fmtMoney(p.price) + "/mies.", Font::Medium, 12, DIM, Align::Right);
        Rect bt{body.x + lw * 0.75f, y, lw * 0.25f - sc(10), sc(22)};
        if (cur) ui_.text(vec2(bt.x + bt.w / 2, y + sc(4)), "aktualny", Font::SemiBold, 12, NAVY, Align::Center);
        else if (ord) ui_.text(vec2(bt.x + bt.w / 2, y + sc(4)), "do " + dstr(coreSwitchAt_), Font::SemiBold, 11, NAVY, Align::Center);
        else if (btn(bt, "Zamów", money_ >= 5000 && coreSwitchAt_ < 0)) orderCorePlan(p.id);
        y += sc(25);
      }
    }
    // historia miesięcy
    float hx = body.x + body.w * 0.53f, hy = y0;
    ui_.text(vec2(hx, hy), "Rozliczenia miesięczne", Font::Bold, 14, INK);
    hy += sc(26);
    Rect hist{hx, hy, body.w * 0.47f, body.h - (hy - y0)};
    bevel(hist, false);
    ui_.rect(hist.inset(2), WHITE);
    float ly = hist.y + sc(8);
    if (ledger_.empty()) ui_.text(vec2(hist.x + sc(8), ly), "Pierwsze rozliczenie 1. dnia miesiąca.", Font::Medium, 12, DIM);
    for (int i = int(ledger_.size()) - 1; i >= 0 && ly < hist.y + hist.h - sc(20); i--) {
      GameDate d = gameDate(ledger_[i].minutes - 1440);
      char m[32];
      std::snprintf(m, sizeof(m), "%02d.%d", d.month, d.year);
      ui_.text(vec2(hist.x + sc(8), ly), m, Font::SemiBold, 12, INK);
      ui_.text(vec2(hist.x + hist.w - sc(8), ly), fmtMoney(ledger_[i].amount), Font::SemiBold, 12, ledger_[i].amount >= 0 ? vec4(0, 0.4f, 0.1f, 1) : vec4(0.6f, 0.1f, 0.1f, 1), Align::Right);
      ly += sc(20);
    }
  } else if (pcApp_ == 5) {
    // ===== POCZTA
    float lw = body.w * 0.42f;
    // nad listą: liczba nieprzeczytanych i „Przeczytaj wszystkie”
    ui_.text(vec2(body.x + sc(4), y0 + sc(5)), "Nieprzeczytane: " + std::to_string(unread) + " z " + std::to_string(inbox_.size()), Font::SemiBold, 12, INK);
    if (btn(Rect{body.x + lw - sc(160), y0, sc(160), sc(24)}, "Przeczytaj wszystkie", unread > 0))
      for (auto& m : inbox_) m.read = true;
    y0 += sc(30);
    const float bh = body.h - sc(30);
    Rect list{body.x, y0, lw, bh};
    bevel(list, false);
    ui_.rect(list.inset(2), WHITE);
    // przewijanie: kółko myszy nad listą, strzałki albo klik w pasek
    const int perPage = std::max(1, int((list.h - sc(5)) / sc(40))), top = std::max(0, int(inbox_.size()) - perPage);
    const Rect listAll = list;
    if (top > 0) {
      list.w -= sc(18);
      Rect up{list.x + list.w, list.y + sc(2), sc(16), sc(18)}, dn{list.x + list.w, list.y + list.h - sc(20), sc(16), sc(18)};
      Rect tr{up.x, up.y + up.h, up.w, dn.y - up.y - up.h};
      const float th = std::max(sc(24), tr.h * float(perPage) / float(inbox_.size()));
      if (ui_.hovered(listAll) && win_.scroll() != 0) pcScroll_ -= win_.scroll() > 0 ? 2.f : -2.f;
      ui_.rect(tr, vec4(0.88f, 0.88f, 0.88f, 1));
      if (btn(up, "▲")) pcScroll_ -= 1;
      if (btn(dn, "▼")) pcScroll_ += 1;
      if (ui_.hovered(tr) && ui_.mouseDown) pcScroll_ = std::round((ui_.mouse.y - tr.y - th / 2) / std::max(1.f, tr.h - th) * float(top));
      pcScroll_ = std::clamp(pcScroll_, 0.f, float(top));
      bevel(Rect{tr.x, tr.y + (tr.h - th) * pcScroll_ / float(top), tr.w, th}, true);
    } else pcScroll_ = 0;
    float ry = list.y + sc(4);
    int shown = 0;
    for (int i = int(inbox_.size()) - 1 - int(pcScroll_); i >= 0; i--) {
      Message& m = inbox_[i];
      Rect row{list.x + sc(3), ry, list.w - sc(6), sc(38)};
      if (row.y + row.h > list.y + list.h) break;
      bool sel = pcSel_ == i;
      if (sel) ui_.rect(row, NAVY);
      else if (ui_.hovered(row)) ui_.rect(row, vec4(0.85f, 0.88f, 0.95f, 1));
      vec4 tc = sel ? WHITE : INK;
      ui_.text(vec2(row.x + sc(6), row.y + sc(3)), clip(m.title, m.read ? Font::Medium : Font::Bold, 12, row.w - sc(12)), m.read ? Font::Medium : Font::Bold, 12, tc);
      ui_.text(vec2(row.x + sc(6), row.y + sc(20)), m.from + " · " + dstr(m.t), Font::Medium, 11, sel ? vec4(0.85f, 0.88f, 1, 1) : DIM);
      if (ui_.hovered(row) && ui_.clicked) {
        pcSel_ = i;
        m.read = true;
      }
      ry += sc(40);
      shown++;
    }
    if (!shown) ui_.text(vec2(list.x + sc(10), list.y + sc(10)), "Brak wiadomości", Font::Medium, 12, DIM);
    Rect rd{body.x + lw + sc(8), y0, body.w - lw - sc(8), bh};
    bevel(rd, false);
    ui_.rect(rd.inset(2), WHITE);
    if (pcSel_ >= 0 && pcSel_ < int(inbox_.size())) {
      Message& m = inbox_[pcSel_];
      float yy = rd.y + sc(10);
      ui_.text(vec2(rd.x + sc(12), yy), "Od: " + m.from, Font::SemiBold, 12, DIM);
      yy += sc(18);
      ui_.text(vec2(rd.x + sc(12), yy), "Data: " + dstr(m.t), Font::SemiBold, 12, DIM);
      yy += sc(24);
      for (auto& l : wrapText(ui_, m.title, Font::Bold, 15, rd.w - sc(24))) {
        ui_.text(vec2(rd.x + sc(12), yy), l, Font::Bold, 15, INK);
        yy += sc(22);
      }
      yy += sc(8);
      for (auto& l : wrapText(ui_, m.body, Font::Regular, T, rd.w - sc(24))) {
        ui_.text(vec2(rd.x + sc(12), yy), l, Font::Regular, T, INK);
        yy += sc(19);
      }
    }
  } else if (pcApp_ == 6) {
    // ===== MAPA ZASIĘGU
    float side = std::min(body.h, body.w * 0.66f);
    Rect mp{body.x, y0, side, side};
    bevel(mp, false);
    Rect img = mp.inset(2);
    ui_.image(img, minimapTex_);
    if (!sig_.empty()) {
      float cw = img.w / SIG_N, ch = img.h / SIG_N;
      for (int j = 0; j < SIG_N; j++)
        for (int i = 0; i < SIG_N; i++) {
          float v = sig_[j * SIG_N + i];
          if (v < -95.f) continue;
          vec4 c = v >= -72.f ? vec4(0.1f, 0.85f, 0.25f, 0.42f) : v >= -85.f ? vec4(0.95f, 0.85f, 0.1f, 0.38f) : vec4(0.95f, 0.4f, 0.1f, 0.3f);
          ui_.rect(Rect{img.x + i * cw, img.y + j * ch, cw + 0.6f, ch + 0.6f}, c);
        }
    }
    auto toS = [&](vec3 p) { return vec2(img.x + (p.x + map_.size / 2) / map_.size * img.w, img.y + (p.z + map_.size / 2) / map_.size * img.h); };
    if (map_.base.station.valid) {
      vec2 q = toS(map_.base.station.ladderBottom);
      for (int k = 0; k < 3; k++) {
        float az = glm::radians(sectorAzimuth(k));
        vec2 dd(std::sin(az), -std::cos(az));
        for (int s2 = 1; s2 < 12; s2++) {
          vec2 p = q + dd * float(s2) * sc(4);
          ui_.rect(Rect{p.x - 1.5f, p.y - 1.5f, 3, 3}, BLACK, 1.5f);
        }
      }
      ui_.rect(Rect{q.x - sc(5), q.y - sc(5), sc(10), sc(10)}, vec4(0.9f, 0.1f, 0.1f, 1), sc(5), 1.5f, WHITE);
    }
    for (auto& n : ftth_)   // sieć do domów: cienkie linie wzdłuż ulic, mufy jako żółte kropki
      for (auto& f : n.br) {
        const bool rdy = f.done > 1e8f;
        for (size_t i = 0; i + 1 < f.path.size(); i++) {
          const vec2 a = toS(f.path[i].p), e = toS(f.path[i + 1].p);
          const int c = std::max(1, int(glm::length(e - a) / 2.f));
          for (int k = 0; k < c; k++) {
            const vec2 p = glm::mix(a, e, float(k) / float(c));
            ui_.rect(Rect{p.x - 1.f, p.y - 1.f, 2, 2}, rdy ? vec4(0.98f, 0.55f, 0.05f, 1) : vec4(1.f, 0.75f, 0.35f, 0.9f));
          }
          if (f.path[i + 1].m) ui_.rect(Rect{e.x - 1.8f, e.y - 1.8f, 3.6f, 3.6f}, vec4(1.f, 0.92f, 0.15f, 1), 1.8f);
        }
      }
    for (auto& st : sites_) {
      vec2 q = toS(st.pos);
      for (auto* f : {&st.fib, &st.fibNew}) {   // światłowód: ciągła linia po trasie kabla (jaśniejsza – dopiero układany)
        const vec4 col = f == &st.fib ? vec4(0.98f, 0.55f, 0.05f, 1) : vec4(1.f, 0.75f, 0.35f, 0.9f);
        for (size_t i = 0; i + 1 < f->path.size(); i++) {
          const vec2 a = toS(f->path[i].p), e = toS(f->path[i + 1].p);
          const int n = std::max(1, int(glm::length(e - a) / 2.f));
          for (int k = 0; k < n; k++) {
            const vec2 p = glm::mix(a, e, float(k) / float(n));
            ui_.rect(Rect{p.x - 1.5f, p.y - 1.5f, 3, 3}, col, 1.5f);
          }
        }
      }
      if (st.built && !st.link.empty()) {   // radiolinia: przerywana linia do drugiego końca
        for (auto& lref : linksOf(st)) {
          if (lref.l->ghz <= 0) continue;
          vec2 e = toS(siteTop(lref.to));
          for (int k = 0; k < 24; k += 2) {
            vec2 a = glm::mix(q, e, k / 24.f);
            ui_.rect(Rect{a.x - 1.5f, a.y - 1.5f, 3, 3}, vec4(0.1f, 0.3f, 0.9f, 1), 1.5f);
          }
        }
      }
      ui_.rect(Rect{q.x - sc(5), q.y - sc(5), sc(10), sc(10)}, st.built ? vec4(0.9f, 0.1f, 0.1f, 1) : vec4(0.6f, 0.6f, 0.6f, 1), sc(5), 1.5f, WHITE);
      // operatorzy wynajmujący miejsce na tej wieży: małe kwadraty w ich kolorach obok naszego znacznika
      int nt = 0;
      for (auto& t : tenants_)
        if (t.site == st.id && t.state == 3) {
          ui_.rect(Rect{q.x + sc(6) + nt * sc(8), q.y - sc(9), sc(7), sc(7)}, rivalOps()[size_t(t.op)].color, 0, 1.f, WHITE);
          nt++;
        }
    }
    for (auto& L : biz_) {   // łącza dla firm: przerywana linia od stacji i kwadracik firmy
      if (L.state < 1) continue;
      const vec2 e = toS(L.p), q = toS(siteTop(L.from));
      const vec4 c = L.state == 3 ? vec4(0.f, 0.85f, 0.9f, 1) : vec4(0.7f, 0.95f, 0.97f, 1);
      for (int k = 0; k < 16; k += 2) {
        const vec2 a = glm::mix(q, e, float(k) / 16.f);
        ui_.rect(Rect{a.x - 1.2f, a.y - 1.2f, 2.4f, 2.4f}, c, 1.2f);
      }
      ui_.rect(Rect{e.x - sc(4), e.y - sc(4), sc(8), sc(8)}, c, 0, 1.f, BLACK);
    }
    for (auto& r : rivals_) {   // wieże konkurencji (kwadraty w kolorze operatora)
      if (!rivalBuilt(r)) continue;
      vec2 q = toS(r.pos);
      ui_.rect(Rect{q.x - sc(4), q.y - sc(4), sc(8), sc(8)}, rivalOps()[size_t(r.op)].color, 0, 1.f, WHITE);
    }
    float lx = mp.x + mp.w + sc(16), ly = y0;
    ui_.text(vec2(lx, ly), "Legenda", Font::Bold, 14, INK);
    ly += sc(26);
    const std::pair<vec4, const char*> L[] = {{vec4(0.1f, 0.85f, 0.25f, 1), "dobry w budynkach (≥ −72 dBm)"},
                                               {vec4(0.95f, 0.85f, 0.1f, 1), "na zewnątrz i w autach"},
                                               {vec4(0.95f, 0.4f, 0.1f, 1), "słaby, na granicy"}};
    for (auto& [c, t] : L) {
      ui_.rect(Rect{lx, ly + sc(2), sc(14), sc(14)}, c);
      ui_.text(vec2(lx + sc(22), ly), t, Font::Medium, 12, INK);
      ly += sc(22);
    }
    {
      bool fo = !ftth_.empty();
      for (auto& st : sites_) fo |= !st.fib.path.empty() || !st.fibNew.path.empty();
      if (fo) {
        ui_.rect(Rect{lx, ly + sc(7), sc(14), sc(4)}, vec4(0.98f, 0.55f, 0.05f, 1));
        ui_.text(vec2(lx + sc(22), ly), "światłowód (jaśniejszy – w budowie)", Font::Medium, 12, INK);
        ly += sc(22);
      }
    }
    ly += sc(12);
    char b[96];
    std::snprintf(b, sizeof(b), "Zasięg w budynkach: %.0f%% mapy", coverage_);
    ui_.text(vec2(lx, ly), b, Font::SemiBold, T, INK);
    ly += sc(20);
    std::snprintf(b, sizeof(b), "Na zewnątrz: %.0f%% mapy", coverageOut_);
    ui_.text(vec2(lx, ly), b, Font::SemiBold, T, INK);
    ly += sc(28);
    bool anyBiz = false;
    for (auto& L : biz_) anyBiz |= L.state >= 1;
    if (anyBiz) {
      ui_.rect(Rect{lx, ly + sc(3), sc(12), sc(12)}, vec4(0.f, 0.85f, 0.9f, 1), 0, 1.f, BLACK);
      ui_.text(vec2(lx + sc(22), ly), "firma z łączem radiowym (jaśniejsza – montaż)", Font::Medium, 12, INK);
      ly += sc(26);
    }
    if (!noRivals_) {
      ui_.text(vec2(lx, ly), "Wieże konkurencji", Font::Bold, 13, INK);
      ly += sc(22);
    }
    {
      bool anyT = false;
      for (auto& t : tenants_) anyT |= t.state == 3;
      if (anyT) {
        ui_.text(vec2(lx, ly), "(małe kwadraty przy Twojej stacji – najemcy)", Font::Medium, 11, DIM);
        ly += sc(18);
      }
    }
    for (size_t o = 0; o < rivalOps().size(); o++) {
      int n = 0, nt = 0;
      for (auto& r : rivals_) n += rivalBuilt(r) && r.op == int(o);
      for (auto& t : tenants_) nt += t.state == 3 && t.op == int(o);
      if (n == 0 && nt == 0) continue;
      ui_.rect(Rect{lx, ly + sc(3), sc(12), sc(12)}, rivalOps()[o].color, 0, 1.f, WHITE);
      std::string txt = rivalOps()[o].name + " – " + std::to_string(n) + " stac.";
      if (nt) txt += " + " + std::to_string(nt) + " na Twoich wieżach";
      ui_.text(vec2(lx + sc(22), ly), clip(txt, Font::Medium, 12, body.x + body.w - lx - sc(26)), Font::Medium, 12, INK);
      ly += sc(20);
    }
    ly += sc(10);
    for (auto& l : wrapText(ui_, "Model: bilans łącza GSM/UMTS/LTE, tłumienie Okumura-Hata / COST-231 z otoczeniem (miasto, wieś, las, pola), "
                                 "dyfrakcja na wzgórzach, charakterystyki anten i tilt. Tilt zmienisz kółkiem myszy, celując w antenę na wieży.",
                            Font::Regular, 12, body.x + body.w - lx)) {
      ui_.text(vec2(lx, ly), l, Font::Regular, 12, DIM);
      ly += sc(17);
    }
  } else if (pcApp_ == 7) {
    // ===== STACJE: wyposażenie nowych stacji, radiolinie, transmisja
    float lw = body.w * 0.30f;
    Rect list{body.x, y0, lw, body.h};
    bevel(list, false);
    ui_.rect(list.inset(2), WHITE);
    float ry = list.y + sc(6);
    if (sites_.empty())
      for (auto& l : wrapText(ui_, "Brak nowych stacji. Wydzierżaw działkę (program Działki) i zleć budowę wieży (Hurtownia → Wieże i maszty).",
                              Font::Medium, 12, lw - sc(20))) {
        ui_.text(vec2(list.x + sc(10), ry), l, Font::Medium, 12, DIM);
        ry += sc(17);
      }
    for (size_t i = 0; i < sites_.size(); i++) {
      const Site& st = sites_[i];
      Rect row{list.x + sc(4), ry - sc(2), list.w - sc(8), sc(40)};
      if (row.y + row.h > list.y + list.h) break;
      bool sel = pcSel_ == int(i);
      if (sel) ui_.rect(row, NAVY);
      else if (ui_.hovered(row)) ui_.rect(row, vec4(0.85f, 0.88f, 0.95f, 1));
      vec4 tc = sel ? WHITE : INK;
      ui_.text(vec2(row.x + sc(6), row.y + sc(3)), clip(siteName(st.id), Font::SemiBold, 12, row.w - sc(12)), Font::SemiBold, 12, tc);
      std::string stt;
      if (!st.built) {
        char b[64];
        std::snprintf(b, sizeof(b), "budowa %.0f%% · odbiór %s", 100.0 * std::clamp((clock_.minutes - st.buildStart) / std::max(st.buildEnd - st.buildStart, 1.0), 0.0, 1.0),
                      dstr(st.buildEnd).c_str());
        stt = b;
      } else if (st.installEnd >= 0) stt = (st.off ? "demontaż radiolinii do " : "montaż do ") + dstr(st.installEnd);
      else if (!pemOk_.count(st.id) || pemOk_.at(st.id).empty()) stt = siteLayers(st).empty() ? "pusta wieża" : "czeka na PEM / transmisję";
      else stt = "nadaje";
      ui_.text(vec2(row.x + sc(6), row.y + sc(21)), stt, Font::Medium, 11, sel ? vec4(0.85f, 0.88f, 1, 1) : DIM);
      if (ui_.hovered(row) && ui_.clicked) pcSel_ = int(i);
      ry += sc(42);
    }
    if (pcSel_ < 0 && !sites_.empty()) pcSel_ = 0;
    if (pcSel_ >= 0 && pcSel_ < int(sites_.size())) {
      Site& st = sites_[pcSel_];
      const TowerDef* td = towerFind(st.tower);
      float dx = list.x + list.w + sc(10), dw = body.x + body.w - dx;
      float pvS = std::min(dw * 0.36f, sc(220));
      float y = y0;
      ui_.text(vec2(dx, y), clip(siteName(st.id), Font::Bold, 14, dw - pvS - sc(10)), Font::Bold, 14, INK);
      y += sc(20);
      ui_.text(vec2(dx, y), (td ? td->name : st.tower), Font::Medium, 12, DIM);
      y += sc(24);
      std::string focus = st.tower, focusCap = td ? td->name : "";
      if (!st.built) {
        ui_.text(vec2(dx, y), "Wieża w budowie – sprzęt zamówisz po odbiorze (" + dstr(st.buildEnd) + ").", Font::SemiBold, T, NAVY);
      } else {
        bool busy = st.installEnd >= 0;
        int idx = int(pcSel_);
        NetState ns = stationNet(idx);
        // stan sprzętu stacji (montujesz sam – jak w bazie)
        auto row = [&](const std::string& k, bool ok, const std::string& v) {
          ui_.rect(Rect{dx, y + sc(4), sc(9), sc(9)}, ok ? vec4(0.1f, 0.6f, 0.2f, 1) : vec4(0.75f, 0.15f, 0.1f, 1), sc(4.5f));
          ui_.text(vec2(dx + sc(16), y), k, Font::Medium, 12, INK);
          const float vx = k.rfind("Sektor", 0) == 0 ? sc(84) : (dw - pvS) * 0.62f;   // sektor: długa lista pasm, nie może wejść pod podgląd wieży
          ui_.text(vec2(dx + vx, y), clip(v, Font::SemiBold, 12, dw - pvS - vx - sc(12)), Font::SemiBold, 12, ok ? vec4(0, 0.4f, 0.1f, 1) : vec4(0.65f, 0.1f, 0.1f, 1));
          y += sc(18);
        };
        if (!st.station) {
          ui_.text(vec2(dx, y), "Ten maszt nie ma szafy na placu – sprzęt montuje ekipa.", Font::SemiBold, T, NAVY);
          y += sc(22);
        } else {
          const auto& SL = idx == activeStation_ ? map_.base.station.slots : st.store.st.slots;
          const auto& SD = idx == activeStation_ ? slotDevice_ : st.store.slotDevice;
          auto inCab = [&](const char* acc) {
            for (size_t i = 0; i < SL.size() && i < SD.size(); i++)
              if (SL[i].accepts == acc && !SL[i].tower && !SD[i].empty()) return true;
            return false;
          };
          row("BBU w szafie", inCab("bbu"), inCab("bbu") ? "zamontowane" : "brak – kup w Hurtowni");
          row("Prostownik −48 V", inCab("psu"), inCab("psu") ? "zamontowany" : "brak");
          row("Akumulatory", inCab("battery"), inCab("battery") ? (ns.battery ? "podłączone" : "zamontowane") : "brak");
          row("Moduł transmisji", inCab("tx"), inCab("tx") ? "zamontowany" : "brak");
          row("Prąd 230 V z licznika", ns.psuAC, ns.psuAC ? "jest" : "kabel z bębna do licznika");
          row("Zasilanie BBU −48 V", ns.bbuPower, ns.bbuPower ? "jest" : "brak");
          row("Transmisja (DDF → BBU)", ns.bbuTransmission, ns.bbuTransmission ? "jest" : "patchcordy DDF – moduł – BBU");
          const char* SN[9] = {"A", "B", "C", "D", "E", "F", "G", "H", "I"};
          auto loads = sectorLoads();
          for (int k = 0; k < ns.nSect; k++) {
            const auto& sc2 = ns.sec[k];
            std::string v = sc2.onAir ? bandsText(sc2.bands) : !sc2.ant ? "brak anteny" : !sc2.rru ? "brak radia" : !sc2.power ? "brak zasilania DC" : !sc2.cpri ? "brak światłowodu" : !sc2.rf ? "brak jumperów RF" : "gotowe?";
            bool over = false;
            for (auto& L : loads)
              if (L.key == k + 10 * (idx + 1)) {
                char lb[80];
                std::snprintf(lb, sizeof(lb), " · ruch %.0f%% (szczyt %.0f%%)", L.loadNow * 100.f, L.loadBusy * 100.f);
                v += lb;
                over = L.loadBusy > 1.f;
              }
            row(std::string("Sektor ") + SN[k], sc2.onAir && !over, v);
          }
          // kolokacja: inni operatorzy na tej wieży
          int slots = tenantSlots(st);
          if (slots > 0) {
            y += sc(4);
            int used = 0;
            for (auto& t : tenants_) used += t.site == st.id && t.state >= 1;
            ui_.text(vec2(dx, y), "Kolokacja (" + std::to_string(used) + "/" + std::to_string(slots) + " miejsc)", Font::Bold, 12, INK);
            y += sc(18);
            bool any = false;
            for (size_t ti = 0; ti < tenants_.size(); ti++) {
              Tenant& t = tenants_[ti];
              if (t.site != st.id) continue;
              any = true;
              const RivalOp& o = rivalOps()[size_t(t.op)];
              ui_.rect(Rect{dx, y + sc(3), sc(10), sc(10)}, o.color, sc(2));
              std::string txt = o.name + " – " + fmtMoney(t.rent) + "/mies.";
              if (t.state == 0) txt += " · oferta do " + dstr(t.until) + ", przyłączenie " + fmtMoney(t.fee);
              else if (t.state == 1) txt += " · ekipa przyjedzie " + dstr(t.arrive);
              else if (t.state == 2) txt += " · ekipa montuje";
              else txt += " · działa";
              float tw = dw - pvS - sc(26) - (t.state == 0 ? sc(170) : 0);
              ui_.text(vec2(dx + sc(16), y), clip(txt, Font::Medium, 12, tw), Font::Medium, 12, INK);
              if (t.state == 0) {
                if (btn(Rect{dx + dw - pvS - sc(178), y - sc(3), sc(84), sc(22)}, "Przyjmij")) acceptTenant(ti);
                if (btn(Rect{dx + dw - pvS - sc(90), y - sc(3), sc(80), sc(22)}, "Odrzuć")) {
                  declineTenant(ti);
                  break;
                }
              }
              y += sc(22);
            }
            if (!any) {
              ui_.text(vec2(dx + sc(16), y), "Brak najemców – oferty od innych operatorów przychodzą pocztą.", Font::Medium, 12, DIM);
              y += sc(18);
            }
          }
        }
        y += sc(6);
        // radiolinia (montuje ekipa)
        std::vector<std::string> links{""}, targets{"base"};
        for (auto& l : linkCatalog())
          if (year >= l.from && year < l.to) links.push_back(l.model);
        for (auto& o : sites_)
          if (o.built && o.id != st.id && !leadsThrough(o, st.id)) targets.push_back(o.id);   // bez pętli
        auto cycle = [&](std::string& v, const std::vector<std::string>& opts) {
          auto it = std::find(opts.begin(), opts.end(), v);
          v = it == opts.end() || it + 1 == opts.end() ? opts.front() : *(it + 1);
        };
        float cw = (dw - pvS - sc(10) - sc(70)) / 3.f;
        ui_.text(vec2(dx, y + sc(5)), "Radiolinia", Font::Bold, 12, INK);
        Rect lr{dx + sc(70), y, cw * 2 - sc(4), sc(26)};
        std::string lname = st.planLink.empty() ? std::string("— brak —") : (linkFind(st.planLink) ? linkFind(st.planLink)->name : st.planLink);
        if (btn(lr, clip(lname, Font::SemiBold, T, lr.w - sc(10)), !busy)) cycle(st.planLink, links);
        if (ui_.hovered(lr) && !st.planLink.empty())
          if (auto* l = linkFind(st.planLink)) focus = l->proto, focusCap = l->name;
        if (st.planLinkTo.empty()) st.planLinkTo = "base";
        Rect tr{dx + sc(70) + cw * 2, y, cw - sc(4), sc(26)};
        if (btn(tr, clip("do: " + siteName(st.planLinkTo), Font::SemiBold, T, tr.w - sc(10)), !busy)) cycle(st.planLinkTo, targets);
        y += sc(30);
        if (const LinkDef* l = linkFind(st.planLink)) {
          std::string why;
          bool ok = linkPath(siteTop(st.id), siteTop(st.planLinkTo), l->ghz, l->maxKm, &why);
          float d = glm::length(vec2(siteTop(st.id).x - siteTop(st.planLinkTo).x, siteTop(st.id).z - siteTop(st.planLinkTo).z));
          char b[160];
          std::snprintf(b, sizeof(b), "Przęsło %.2f km – %s", d / 1000.f, ok ? "widoczność OK" : why.c_str());
          ui_.text(vec2(dx + sc(70), y), b, Font::SemiBold, 11, ok ? vec4(0, 0.45f, 0.1f, 1) : vec4(0.7f, 0.1f, 0.1f, 1));
          y += sc(16);
          // ustawienie anten (ekipa kieruje je na siebie) i budżet łącza
          LinkAim A = linkAim(st.id, st.planLinkTo, l);
          std::string aim = "Tu: " + aimStr(A, false) + "  ·  " + siteName(st.planLinkTo) + ": " + aimStr(A, true);
          ui_.text(vec2(dx + sc(70), y), clip(aim, Font::Regular, 11, dw - pvS - sc(80)), Font::Regular, 11, DIM);
          y += sc(15);
          std::snprintf(b, sizeof(b), "Zysk anten %.1f dBi · odbiór %.0f dBm (próg %.0f dBm) · zapas na zaniki %.0f dB%s", A.gainDbi, A.rslDbm,
                        A.thrDbm, A.marginDb, A.marginDb < 20 ? " – mało przy deszczu" : "");
          std::string bs = b;
          for (size_t i = 0; i + 1 < bs.size(); i++)
            if (bs[i] == '.' && std::isdigit((unsigned char)bs[i + 1]) && i > 0 && std::isdigit((unsigned char)bs[i - 1])) bs[i] = ',';
          ui_.text(vec2(dx + sc(70), y), clip(bs, Font::Regular, 11, dw - pvS - sc(80)), Font::Regular, 11,
                   A.marginDb < 20 ? vec4(0.7f, 0.35f, 0.0f, 1) : DIM);
          y += sc(18);
        }
        // druga radiolinia: ta sama stacja docelowa – przepustowości się sumują, inna – ruch dzieli się na dwie drogi
        if (!st.planLink.empty() || !st.link.empty()) {
          ui_.text(vec2(dx, y + sc(5)), "Druga", Font::Bold, 12, INK);
          const std::string n2 = st.planLink2.empty() ? std::string("— brak, kliknij, żeby dołożyć —") : (linkFind(st.planLink2) ? linkFind(st.planLink2)->name : st.planLink2);
          Rect l2{dx + sc(70), y, cw * 2 - sc(4), sc(26)}, t2{dx + sc(70) + cw * 2, y, cw - sc(4), sc(26)};
          if (btn(l2, clip(n2, Font::SemiBold, T, l2.w - sc(10)), !busy)) {
            if (st.planLink2.empty() && std::find(links.begin(), links.end(), st.planLink) != links.end()) st.planLink2 = st.planLink;   // najpierw taka sama jak pierwsza
            else {
              if (st.planLink2 == st.planLink) st.planLink2.clear();
              cycle(st.planLink2, links);
              if (st.planLink2 == st.planLink) cycle(st.planLink2, links);
            }
            if (st.planLinkTo2.empty()) st.planLinkTo2 = st.planLinkTo;
          }
          if (ui_.hovered(l2) && !st.planLink2.empty())
            if (auto* l = linkFind(st.planLink2)) focus = l->proto, focusCap = l->name;
          if (!st.planLink2.empty()) {
            if (btn(t2, clip("do: " + siteName(st.planLinkTo2), Font::SemiBold, T, t2.w - sc(10)), !busy)) cycle(st.planLinkTo2, targets);
          }
          y += sc(30);
          if (const LinkDef* l = linkFind(st.planLink2)) {
            std::string w2;
            const vec3 p = siteTop(st.id), q = siteTop(st.planLinkTo2);
            const bool ok = linkPath(p, q, l->ghz, l->maxKm, &w2);
            const LinkDef* f = linkFind(st.planLink.empty() ? st.link : st.planLink);
            char b[200];
            std::snprintf(b, sizeof(b), "Przęsło %.2f km – %s · razem z pierwszą %.0f + %.0f = %.0f Mbit/s%s", glm::length(vec2(p.x - q.x, p.z - q.z)) / 1000.f, ok ? "widoczność OK" : w2.c_str(),
                          f ? f->capMbps : 0.f, l->capMbps, (f ? f->capMbps : 0.f) + l->capMbps, st.planLinkTo2 == st.planLinkTo ? "" : ", dwie drogi");
            std::string bs = b;
            if (size_t pt = bs.find('.'); pt != std::string::npos) bs[pt] = ',';
            ui_.text(vec2(dx + sc(70), y), clip(bs, Font::SemiBold, 11, dw - pvS - sc(80)), Font::SemiBold, 11, ok ? vec4(0, 0.45f, 0.1f, 1) : vec4(0.7f, 0.1f, 0.1f, 1));
            y += sc(18);
          }
        }
        std::string why;
        const LinkUse lu = linkUse(st);   // z tranzytem: przez stację pośrednią idzie też ruch dalszych stacji
        const float cap = backhaulMbps(st, &why), need = lu.need;
        char tb[240];
        if (cap > 0) std::snprintf(tb, sizeof(tb), "%s %.0f Mbit/s, potrzeba do %s Mbit/s%s", !st.fib.model.empty() ? (st.link.empty() ? "Światłowód:" : "Światłowód i radiolinia:") : st.link2.empty() ? "Radiolinia:" : "Dwie radiolinie:", cap, mbpsText(need).c_str(), lu.busy > lu.cap ? " – zapchane w szczycie" : cap < need ? " – za mało przy pełnym ruchu" : "");
        else std::snprintf(tb, sizeof(tb), "Dosył: %s", why.c_str());
        ui_.text(vec2(dx, y), tb, Font::SemiBold, 12, cap > 0 && cap >= need ? vec4(0, 0.4f, 0.1f, 1) : vec4(0.7f, 0.1f, 0.1f, 1));
        if (cap > 0) {
          y += sc(17);
          std::string us = "Zużycie teraz: " + mbpsText(lu.own + lu.transit) + " Mbit/s";
          if (lu.via > 0) us += " (ta stacja " + mbpsText(lu.own) + ", tranzyt z " + std::to_string(lu.via) + " stacji " + mbpsText(lu.transit) + ")";
          us += ", w szczycie " + mbpsText(lu.busy) + " Mbit/s";
          ui_.text(vec2(dx, y), clip(us, Font::Medium, 12, dw - pvS - sc(16)), Font::Medium, 12, lu.busy > lu.cap ? vec4(0.7f, 0.1f, 0.1f, 1) : INK);
          const auto jams = linkJams();
          auto jm = jams.find(st.id);
          if (jm != jams.end() && jm->second.at != st.id && jm->second.busy > 1.f) {
            y += sc(17);
            ui_.text(vec2(dx, y), clip("Stację dławi zapchane łącze dalej: " + siteName(jm->second.at), Font::SemiBold, 12, dw - pvS - sc(16)), Font::SemiBold, 12,
                     vec4(0.7f, 0.1f, 0.1f, 1));
          }
        }
        y += sc(22);
        // ekipa może też wyposażyć szafę (brakujące urządzenia) i podłączyć zasilanie
        {
          auto miss = cabinetMissing(st);
          int mc = 0;
          for (auto& m : miss)
            if (const CatalogItem* c = catalogFind(m)) mc += c->price;
          std::string lbl = std::string(st.crewFit ? "[x] " : "[ ] ") + "Ekipa wyposaży szafę i podłączy zasilanie" +
                            (miss.empty() ? std::string(" (sprzęt już jest – tylko kable)") : " – brakuje " + std::to_string(miss.size()) + " urządz., " + fmtMoney(mc));
          if (btn(Rect{dx, y, dw - pvS - sc(10), sc(24)}, clip(lbl, Font::SemiBold, T, dw - pvS - sc(24)), !busy)) st.crewFit = !st.crewFit;
          y += sc(30);
        }
        {   // światłowód układają własni monterzy – skrót do Kadr
          const LinkDef* fd = fiberFind(st.fib.model);
          const std::string ft = !st.fibNew.path.empty() ? "Światłowód: monterzy układają kabel" : fd ? "Światłowód " + fd->name + " – zmień przepustowość" : "Światłowód: zleć własnym monterom (Kadry)";
          if (btn(Rect{dx, y, dw - pvS - sc(10), sc(24)}, clip(ft, Font::SemiBold, T, dw - pvS - sc(24)))) {
            pcApp_ = 13;
            kadryMode_ = 2;
            pcJobSite_ = 0;
            for (size_t i = 0, n = 0; i < sites_.size(); i++)
              if (sites_[i].station && ++n && sites_[i].id == st.id) pcJobSite_ = int(n);
            if (fd) fibTo_ = st.fib.to;
            return;
          }
          y += sc(30);
        }
        int cost = installCost(st);
        if (busy) {
          ui_.text(vec2(dx, y + sc(4)),
                   clip(std::string(st.off ? "Ekipa TelMont zdejmuje radiolinię – teraz " : "Ekipa TelMont pracuje – teraz ") + (st.farDone ? std::string("na tej stacji") : "na stacji " + siteName(linkWorkTo(st))) +
                            ", koniec " + dstr(st.installEnd), Font::SemiBold, T, dw - pvS - sc(10)),
                   Font::SemiBold, T, NAVY);
        } else {
          std::string why2;
          const int nw = int(linkWork(st, 0)) + int(linkWork(st, 1));
          std::string what = nw == 2 ? "Zleć montaż 2 radiolinii – " : nw == 1 ? "Zleć montaż radiolinii – " : "Zleć prace w szafie – ";
          if (btn(Rect{dx, y, sc(300), sc(28)}, cost > 0 ? what + fmtMoney(cost) : st.link.empty() ? "Wybierz radiolinię" : "Wszystko zamontowane", cost > 0 && money_ >= cost))
            if (!orderInstall(st, &why2)) toast(why2);
        }
        y += sc(36);
        for (auto& l : wrapText(ui_, "Ekipa TelMont montuje radiolinię i sama podpina ją w szafie: DDF → moduł transmisji → BBU. Zaznacz wyposażenie "
                                     "szafy, a dołoży brakujące BBU, prostownik, akumulatory i moduł transmisji i podłączy zasilanie z licznika. "
                                     "Anteny i radia (RRU) na wieży montujesz sam. Po uruchomieniu zgłoś stację w SI2PEM.",
                                Font::Regular, 11, dw - pvS - sc(10))) {
          if (y > body.y + body.h - sc(14)) break;
          ui_.text(vec2(dx, y), l, Font::Regular, 11, DIM);
          y += sc(15);
        }
      }
      preview(Rect{body.x + body.w - pvS, y0, pvS, pvS}, focus, clip(focusCap, Font::SemiBold, 11, pvS - sc(12)));
      // zamontowane radiolinie: własne i te, które przychodzą z innych stacji – z demontażem
      if (st.built) {
        struct Row { size_t site; int n; bool in; };
        std::vector<Row> rows;
        for (int in = 0; in < 2; in++)
          for (size_t i = 0; i < sites_.size(); i++)
            for (int n = 0; n < 2; n++) {
              const Site& o = sites_[i];
              if (!o.built || (n ? o.link2 : o.link).empty()) continue;
              if (in ? (n ? o.linkTo2 : o.linkTo) == st.id : o.id == st.id) rows.push_back({i, n, in == 1});
            }
        const float px = body.x + body.w - pvS, bot = body.y + body.h;
        float py = y0 + pvS + sc(12);
        ui_.text(vec2(px, py), "Zamontowane radiolinie", Font::Bold, 12, INK);
        py += sc(19);
        if (rows.empty()) ui_.text(vec2(px, py), "brak", Font::Medium, 12, DIM);
        for (size_t k = 0; k < rows.size(); k++) {
          Site& o = sites_[rows[k].site];
          const int n = rows[k].n;
          const LinkDef* l = linkFind(n ? o.link2 : o.link);
          const std::string key = o.id + ":" + std::to_string(n);
          const bool ask = pcOff_ == key && o.installEnd < 0;
          std::vector<std::string> warn;
          UnlinkInfo u;
          if (ask) {
            u = unlinkInfo(o, n);
            std::string t = "Praca ekipy " + fmtMoney(u.cost) + ", zwrot za sprzęt " + fmtMoney(u.back) + ". ";
            if (u.cut.empty()) t += "Łącze: " + mbpsText(u.before) + " → " + mbpsText(u.after) + " Mbit/s.";
            else {
              t += u.cut.size() == 1 ? "Bez łącza zostanie: " : "Bez łącza zostaną: ";
              for (size_t c = 0; c < u.cut.size(); c++) t += (c ? "; " : "") + siteName(u.cut[c]);
              t += ".";
            }
            warn = wrapText(ui_, t, Font::SemiBold, 11, pvS - sc(16));
          }
          const float hh = sc(66) + sc(15) * float(warn.size());
          if (py + hh > bot) {
            ui_.text(vec2(px, std::min(py, bot - sc(14))), "… i " + std::to_string(rows.size() - k) + " więcej", Font::Medium, 11, DIM);
            break;
          }
          const Rect box{px, py, pvS, hh - sc(4)};
          bevel(box, false);
          ui_.rect(box.inset(2), WHITE);
          ui_.text(vec2(px + sc(8), py + sc(5)), clip(l ? l->name : (n ? o.link2 : o.link), Font::SemiBold, 11, pvS - sc(16)), Font::SemiBold, 11, INK);
          ui_.text(vec2(px + sc(8), py + sc(20)), clip((rows[k].in ? "ze stacji: " + siteName(o.id) : "do: " + siteName(n ? o.linkTo2 : o.linkTo)), Font::Regular, 11, pvS - sc(16)), Font::Regular, 11, DIM);
          float by = py + sc(36);
          for (auto& w : warn) ui_.text(vec2(px + sc(8), by), w, Font::SemiBold, 11, u.cut.empty() ? INK : vec4(0.7f, 0.1f, 0.1f, 1)), by += sc(15);
          const float bw = (pvS - sc(20)) / 2.f;
          if (ask) {
            if (btn(Rect{px + sc(8), by, bw, sc(22)}, "Tak, zdejmij", money_ >= u.cost)) {
              std::string w;
              if (!orderUnlink(o, n, &w)) toast(w);
              pcOff_.clear();
            }
            if (btn(Rect{px + sc(12) + bw, by, bw, sc(22)}, "Anuluj")) pcOff_.clear();
          } else {
            const bool now = o.off == n + 1;
            if (btn(Rect{px + sc(8), by, pvS - sc(16), sc(22)}, now ? "Demontaż do " + dstr(o.installEnd) : o.installEnd >= 0 ? "Ekipa pracuje na stacji" : "Demontuj", o.installEnd < 0)) pcOff_ = key;
          }
          py += hh;
        }
      }
    }
  } else if (pcApp_ == 8) {
    // ===== SI2PEM
    ui_.text(vec2(body.x, y0), "Instalacje radiokomunikacyjne operatora", Font::Bold, 14, INK);
    float y = y0 + sc(22);
    for (auto& l : wrapText(ui_, "Każdą nową lub zmienioną instalację (nowe pasmo, nowy sektor) zgłasza się w systemie SI2PEM. Akredytowane "
                                 "laboratorium przyjeżdża w ciągu 4–8 dni i mierzy gęstość mocy pola elektromagnetycznego w miejscach "
                                 "dostępnych dla ludności. Do pozytywnego wyniku nowe nadajniki nie mogą pracować. Pomiar: 3 500 zł.",
                            Font::Regular, 12, body.w)) {
      ui_.text(vec2(body.x, y), l, Font::Regular, 12, DIM);
      y += sc(17);
    }
    y += sc(8);
    std::vector<std::string> ids{"base"};
    for (auto& st : sites_)
      if (st.built) ids.push_back(st.id);
    for (auto& id : ids) {
      Rect box{body.x, y, body.w, sc(64)};
      if (box.y + box.h > body.y + body.h) break;
      bevel(box, false);
      ui_.rect(box.inset(2), WHITE);
      ui_.text(vec2(box.x + sc(10), box.y + sc(6)), clip(siteName(id), Font::Bold, T, box.w * 0.6f), Font::Bold, T, INK);
      auto layersTxt = [&](const std::set<int>& L) {
        std::string t;
        for (int k : L) t += (t.empty() ? "" : ", ") + std::string(k / 10000 == 0 ? "A " : k / 10000 == 1 ? "B " : "C ") + bandName(k % 10000);
        return t;
      };
      std::set<int> ok = pemOk_.count(id) ? pemOk_.at(id) : std::set<int>{}, pend = pendingPem(id);
      std::string st1 = ok.empty() ? "brak zatwierdzonych nadajników" : "Zatwierdzone: " + layersTxt(ok);
      ui_.text(vec2(box.x + sc(10), box.y + sc(25)), clip(st1, Font::Medium, 12, box.w * 0.62f), Font::Medium, 12, ok.empty() ? DIM : vec4(0, 0.4f, 0.1f, 1));
      if (pemCut_.count(id) && pemCut_.at(id) > 0.05f) {
        char b[64];
        std::snprintf(b, sizeof(b), "moc obniżona o %.1f dB", pemCut_.at(id));
        ui_.text(vec2(box.x + sc(10), box.y + sc(43)), b, Font::Medium, 11, vec4(0.6f, 0.35f, 0.0f, 1));
      }
      const PemCase* pc = nullptr;
      for (auto& c : pem_)
        if (c.site == id) pc = &c;
      float rx = box.x + box.w - sc(10);
      if (pc) {
        std::string t = pc->state == 1 ? "Ekipa EkoPomiar mierzy na miejscu…" : "Zgłoszenie " + pc->no + " · pomiar " + dstr(pc->visit) + (pc->visits ? " (ponowny)" : "");
        ui_.text(vec2(rx, box.y + sc(8)), t, Font::SemiBold, 12, NAVY, Align::Right);
      } else if (!pend.empty()) {
        ui_.text(vec2(rx, box.y + sc(6)), clip("Czeka: " + layersTxt(pend), Font::SemiBold, 12, box.w * 0.36f), Font::SemiBold, 12, vec4(0.7f, 0.1f, 0.1f, 1), Align::Right);
        if (btn(Rect{rx - sc(190), box.y + sc(30), sc(190), sc(26)}, "Zgłoś instalację w SI2PEM", money_ >= 3500)) pemSubmit(id);
      } else {
        std::string t = ok.empty() ? "nic do zgłoszenia" : "aktualne";
        if (const Site* sp = findSite(id)) {
          std::string why;
          if (!siteLayers(*sp).empty() && backhaulMbps(*sp, &why) <= 0) t = "brak transmisji: " + why;
          else if (siteLayers(*sp).empty()) t = "brak nadajników na wieży";
        } else if (id == "base" && baseLayers().empty() && ok.empty()) {
          t = "stacja jeszcze nie uruchomiona";
        }
        ui_.text(vec2(rx, box.y + sc(8)), clip(t, Font::Medium, 12, box.w * 0.45f), Font::Medium, 12, DIM, Align::Right);
      }
      y += box.h + sc(6);
    }
  } else if (pcApp_ == 9) {
    // ===== BANK
    GameDate gd = gameDate(clock_.minutes);
    float rate = loanRate(gd.year + gd.yday / 365.f);
    float y = y0, lx = body.x + sc(10), half = body.w * 0.5f;
    ui_.text(vec2(body.x, y), "Kredyt obrotowy na rozbudowę sieci", Font::Bold, 15, INK);
    y += sc(26);
    double lim = loanLimit();
    char b[200];
    std::snprintf(b, sizeof(b), "Oprocentowanie: %.1f%% rocznie · prowizja 1,5%% · limit: %s", rate * 100.f, fmtMoney(lim).c_str());
    ui_.text(vec2(lx, y), b, Font::Medium, T, DIM);
    y += sc(26);
    pcLoanAmt_ = int(std::clamp(double(pcLoanAmt_), 50000.0, std::max(50000.0, lim)));
    ui_.text(vec2(lx, y + sc(5)), "Kwota:", Font::SemiBold, T, INK);
    float bx = lx + sc(90);
    // krok kwoty rośnie z kwotą (do 10 mln zł)
    auto stepUp = [](int a) { return a < 500000 ? 50000 : a < 2000000 ? 250000 : 1000000; };
    auto stepDn = [](int a) { return a <= 500000 ? 50000 : a <= 2000000 ? 250000 : 1000000; };
    if (btn(Rect{bx, y, sc(34), sc(26)}, "−")) pcLoanAmt_ = std::max(50000, pcLoanAmt_ - stepDn(pcLoanAmt_));
    Rect f{bx + sc(40), y, sc(150), sc(26)};
    bevel(f, false);
    ui_.rect(f.inset(2), WHITE);
    ui_.text(vec2(f.x + f.w / 2, f.y + sc(5)), fmtMoney(pcLoanAmt_), Font::SemiBold, T, INK, Align::Center);
    if (btn(Rect{f.x + f.w + sc(6), y, sc(34), sc(26)}, "+")) pcLoanAmt_ += stepUp(pcLoanAmt_);
    if (btn(Rect{f.x + f.w + sc(46), y, sc(90), sc(26)}, "maks.", lim >= 50000)) pcLoanAmt_ = int(lim);
    y += sc(34);
    ui_.text(vec2(lx, y + sc(5)), "Okres:", Font::SemiBold, T, INK);
    const int TERMS[] = {12, 24, 36, 60};
    for (int k = 0; k < 4; k++) {
      std::string t = std::to_string(TERMS[k]) + " mies.";
      Rect tb{bx + k * sc(92), y, sc(86), sc(26)};
      if (pcLoanTerm_ == TERMS[k]) ui_.rect(tb.inset(-2), NAVY);
      if (btn(tb, t)) pcLoanTerm_ = TERMS[k];
    }
    y += sc(34);
    double pay = loanPayment(pcLoanAmt_, rate, pcLoanTerm_);
    std::snprintf(b, sizeof(b), "Rata miesięczna: %s · łącznie do spłaty: %s", fmtMoney(pay).c_str(), fmtMoney(pay * pcLoanTerm_).c_str());
    ui_.text(vec2(lx, y), b, Font::SemiBold, T, NAVY);
    y += sc(26);
    if (btn(Rect{lx, y, sc(220), sc(28)}, "Weź kredyt", pcLoanAmt_ <= lim && lim > 0)) {
      std::string why;
      if (!takeLoan(pcLoanAmt_, pcLoanTerm_, &why)) toast(why);
    }
    y += sc(44);
    ui_.text(vec2(body.x, y), "Twoje kredyty", Font::Bold, 14, INK);
    y += sc(24);
    if (loans_.empty()) ui_.text(vec2(lx, y), "Brak kredytów.", Font::Medium, T, DIM);
    for (size_t i = 0; i < loans_.size(); i++) {
      const Loan& l = loans_[i];
      if (y + sc(46) > body.y + body.h) break;   // przy wielu kredytach – tyle, ile się mieści
      Rect box{body.x, y, body.w, sc(42)};
      bevel(box, false);
      ui_.rect(box.inset(2), WHITE);
      std::snprintf(b, sizeof(b), "Kredyt %s z %s · %.1f%%", fmtMoney(l.taken).c_str(), dstr(l.start).c_str(), l.rate * 100.f);
      ui_.text(vec2(box.x + sc(10), box.y + sc(6)), b, Font::Bold, T, INK);
      std::snprintf(b, sizeof(b), "Do spłaty: %s · rata %s · zostało %d rat", fmtMoney(l.left).c_str(), fmtMoney(l.payment).c_str(), l.monthsLeft);
      ui_.text(vec2(box.x + sc(10), box.y + sc(23)), b, Font::Medium, 12, DIM);
      if (btn(Rect{box.x + box.w - sc(170), box.y + sc(8), sc(160), sc(26)}, "Spłać całość", money_ >= l.left)) {
        repayLoan(i);
        break;
      }
      y += box.h + sc(6);
    }
    (void)half;
  } else if (pcApp_ == 11) {
    // ===== WIADOMOŚCI
    float lw = body.w * 0.42f;
    Rect list{body.x, y0, lw, body.h};
    bevel(list, false);
    ui_.rect(list.inset(2), WHITE);
    float ry = list.y + sc(4);
    if (news_.empty()) ui_.text(vec2(list.x + sc(8), ry + sc(4)), "Brak wiadomości.", Font::Medium, 12, DIM);
    if (pcSel_ < 0 && !news_.empty()) pcSel_ = int(news_.size()) - 1;
    for (int i = int(news_.size()) - 1; i >= 0; i--) {
      News& n = news_[size_t(i)];
      Rect row{list.x + sc(3), ry, list.w - sc(6), sc(38)};
      if (row.y + row.h > list.y + list.h) break;
      bool sel = pcSel_ == i;
      if (sel) ui_.rect(row, NAVY);
      else if (ui_.hovered(row)) ui_.rect(row, vec4(0.85f, 0.88f, 0.95f, 1));
      vec4 tc = sel ? WHITE : INK;
      ui_.text(vec2(row.x + sc(6), row.y + sc(3)), clip(n.title, n.read ? Font::Medium : Font::Bold, 12, row.w - sc(12)), n.read ? Font::Medium : Font::Bold, 12, tc);
      ui_.text(vec2(row.x + sc(6), row.y + sc(20)), dstr(n.t), Font::Medium, 11, sel ? vec4(0.85f, 0.88f, 1, 1) : DIM);
      if (ui_.hovered(row) && ui_.clicked) pcSel_ = i;
      ry += sc(40);
    }
    if (pcSel_ >= 0 && pcSel_ < int(news_.size())) {
      News& n = news_[size_t(pcSel_)];
      n.read = true;
      float dx = list.x + list.w + sc(12), dw = body.x + body.w - dx, y = y0 + sc(4);
      ui_.text(vec2(dx, y), "TELEKOM DZIŚ · " + dstr(n.t), Font::Bold, 11, NAVY);
      y += sc(20);
      for (auto& l : wrapText(ui_, n.title, Font::Bold, 16, dw - sc(10))) {
        ui_.text(vec2(dx, y), l, Font::Bold, 16, INK);
        y += sc(22);
      }
      y += sc(8);
      for (auto& l : wrapText(ui_, n.body, Font::Regular, 13, dw - sc(10))) {
        ui_.text(vec2(dx, y), l, Font::Regular, 13, INK);
        y += sc(19);
      }
    }
  } else if (pcApp_ == 12) {
    // ===== OFERTA: abonament i karta (prepaid)
    float y = y0, lx = body.x + sc(10), w = body.w - sc(20);
    char b[200];
    auto para = [&](const std::string& t, Font f, float px, vec4 c) {
      for (auto& l : wrapText(ui_, t, f, px, w)) {
        ui_.text(vec2(lx, y), l, f, px, c);
        y += sc(px + 5);
      }
    };
    // zakładki: klienci indywidualni / hurt
    for (int t = 0; t < 3; t++) {
      int wait = 0;
      for (auto& L : biz_) wait += L.state == 0;
      const std::string TT[3] = {"Klienci indywidualni", "Hurt dla operatorów", wait ? "Łącza dla firm (" + std::to_string(wait) + ")" : "Łącza dla firm"};
      const Rect r{body.x + float(t) * sc(200), y, sc(194), sc(26)};
      if (ofertaTab_ == t) {
        ui_.rect(r, NAVY);
        ui_.text(vec2(r.x + r.w / 2, r.y + sc(6)), TT[t], Font::Bold, 12, WHITE, Align::Center);
      } else if (btn(r, TT[t])) ofertaTab_ = t;
    }
    y += sc(38);
    if (ofertaTab_ == 2) {
      // ===== łącza dla firm: z lewej zamówienia i umowy, z prawej szczegóły i wybór stacji, sprzętu, wykonawcy
      const vec4 GR(0, 0.4f, 0.1f, 1), RD(0.7f, 0.1f, 0.1f, 1), OR(0.7f, 0.4f, 0.f, 1);
      const float lw = body.w * 0.32f, bot = body.y + body.h;
      const Rect list{body.x, y, lw, bot - y};
      bevel(list, false);
      ui_.rect(list.inset(2), WHITE);
      std::vector<size_t> ord;
      for (int st : {0, 1, 3})
        for (size_t i = 0; i < biz_.size(); i++)
          if (biz_[i].state == st) ord.push_back(i);
      if (bizPick_ < 0 || bizPick_ >= int(biz_.size())) bizPick_ = ord.empty() ? -1 : int(ord[0]), bizAsk_ = false, bizErr_.clear();
      const float rh = sc(44);
      const int fit = std::max(1, int((list.h - sc(8)) / rh));
      if (ui_.hovered(list) && win_.scroll() != 0) bizScroll_ -= win_.scroll() > 0 ? 1.f : -1.f;
      bizScroll_ = std::clamp(bizScroll_, 0.f, float(std::max(0, int(ord.size()) - fit)));
      float ry = list.y + sc(4);
      if (ord.empty())
        for (auto& l : wrapText(ui_, firstOnAir_ < 0 ? "Firmy zaczną zamawiać łącza, gdy ruszy Twoja pierwsza stacja." : "Na razie brak zamówień. Firmy z okolicy piszą same – im więcej stacji i im bardziej znana marka, tym częściej.",
                                Font::Medium, 12, lw - sc(20))) {
          ui_.text(vec2(list.x + sc(10), ry + sc(4)), l, Font::Medium, 12, DIM);
          ry += sc(17);
        }
      for (size_t n = size_t(bizScroll_); n < ord.size() && n < size_t(bizScroll_) + size_t(fit); n++) {
        const BizLink& L = biz_[ord[n]];
        const Rect r{list.x + sc(4), ry, list.w - sc(8), rh - sc(3)};
        const bool sel = bizPick_ == int(ord[n]), hov = ui_.hovered(r);
        ui_.rect(r, sel ? NAVY : hov ? vec4(0.88f, 0.92f, 1, 1) : vec4(0.96f, 0.96f, 0.96f, 1));
        ui_.text(vec2(r.x + sc(8), r.y + sc(4)), clip(L.firm, Font::Bold, 12, r.w - sc(14)), Font::Bold, 12, sel ? WHITE : INK);
        const bool down = L.state == 3 && L.down > 0;
        const std::string st = L.state == 0 ? "zamówienie · " : L.state == 1 ? "montaż · " : down ? "AWARIA · " : "działa · ";
        ui_.text(vec2(r.x + sc(8), r.y + sc(22)), clip(st + bizSpeed(L.mbps) + " · " + fmtMoney(L.price) + "/mies.", Font::SemiBold, 11.5f, r.w - sc(14)), Font::SemiBold, 11.5f,
                 sel ? WHITE : L.state == 0 ? NAVY : L.state == 1 ? OR : down ? RD : GR);
        if (hov && ui_.clicked) bizPick_ = int(ord[n]), bizAsk_ = false, bizErr_.clear();
        ry += rh;
      }
      if (bizPick_ < 0) return;
      BizLink& L = biz_[size_t(bizPick_)];
      const float dx = body.x + lw + sc(14), dw = body.x + body.w - dx;
      auto line = [&](const std::string& t, Font f, float px, vec4 c) {
        for (auto& l : wrapText(ui_, t, f, px, dw)) ui_.text(vec2(dx, y), l, f, px, c), y += sc(px + 5);
      };
      ui_.text(vec2(dx, y), clip(L.firm, Font::Bold, 15, dw), Font::Bold, 15, INK);
      y += sc(23);
      line(L.town + " · " + bizSpeed(L.mbps) + " · " + fmtMoney(L.price) + " miesięcznie", Font::SemiBold, 13, INK);
      if (L.state == 0) {
        line("Instalacja: " + fmtMoney(L.fee) + " · umowa na " + std::to_string(L.months) + (L.months == 36 ? " miesięcy" : " miesiące") + " · odpowiedz do " + dstr(L.until), Font::Medium, 12, DIM);
        y += sc(6);
        bizRefresh(L);
        ui_.text(vec2(dx, y), "Z której stacji (BTS) idzie radiolinia", Font::Bold, 13, INK);
        y += sc(20);
        const int most = std::max(2, int((bot - y - sc(222)) / sc(27)));
        const int nr = int(bizRows_.size());
        const Rect rows{dx, y, dw, sc(27) * float(std::min(most, nr))};
        if (ui_.hovered(rows) && win_.scroll() != 0 && nr > most) pcScroll_ -= win_.scroll() > 0 ? 1.f : -1.f;
        pcScroll_ = std::clamp(pcScroll_, 0.f, float(std::max(0, nr - most)));
        for (int k = int(pcScroll_); k < std::min(nr, int(pcScroll_) + most); k++) {
          const BizRow& R = bizRows_[size_t(k)];
          const Rect r{dx, y, dw, sc(25)};
          const bool sel = R.from == bizFrom_, hov = ui_.hovered(r) && R.o.ok;
          ui_.rect(r, sel ? NAVY : hov ? vec4(0.88f, 0.92f, 1, 1) : WHITE, 0, 1, vec4(0.7f, 0.7f, 0.7f, 1));
          std::snprintf(b, sizeof(b), "%.1f km", R.o.km);
          for (char* c = b; *c; c++) if (*c == '.') *c = ',';
          const vec4 tc = sel ? WHITE : R.o.ok ? INK : DIM;
          ui_.text(vec2(r.x + sc(8), r.y + sc(5)), clip(siteName(R.from), Font::SemiBold, 12, dw * 0.40f), Font::SemiBold, 12, tc);
          ui_.text(vec2(r.x + dw * 0.52f, r.y + sc(5)), b, Font::Medium, 12, tc, Align::Right);
          const std::string s = R.o.ok ? "łącze stacji " + mbpsText(R.o.feed) + " Mbit/s" + (R.o.mast > 0 ? " · wyższy maszt" : "") : R.o.why;
          ui_.text(vec2(r.x + dw * 0.55f, r.y + sc(5)), clip(s, Font::Medium, 11.5f, dw * 0.44f), Font::Medium, 11.5f, sel ? WHITE : R.o.ok ? GR : RD);
          if (hov && ui_.clicked) bizFrom_ = R.from;
          y += sc(27);
        }
        if (nr > most) ui_.text(vec2(dx, y), "kółko myszy – pozostałe stacje (" + std::to_string(nr) + ")", Font::Medium, 10.5f, DIM), y += sc(14);
        y += sc(6);
        if (bizFrom_.empty()) {
          line("Z żadnej stacji nie da się teraz podłączyć tej firmy. Pomoże stacja bliżej, szybszy dosył albo nowszy sprzęt.", Font::SemiBold, 12, RD);
          if (btn(Rect{dx, bot - sc(34), sc(120), sc(28)}, "Odrzuć")) bizEnd(size_t(bizPick_), false);
          return;
        }
        ui_.text(vec2(dx, y), "Radiolinia", Font::Bold, 13, INK);
        y += sc(20);
        const LinkDef* pick = nullptr;
        int shown = 0;
        const float bw = (dw - sc(6)) / 2.f;
        for (auto& [l, o] : bizRadios_) {
          if (!o.ok || shown >= 4) continue;
          const Rect r{dx + float(shown % 2) * (bw + sc(6)), y + float(shown / 2) * sc(38), bw, sc(35)};
          const bool sel = l->model == bizModel_, hov = ui_.hovered(r);
          if (sel) pick = l;
          ui_.rect(r, sel ? NAVY : hov ? vec4(0.88f, 0.92f, 1, 1) : WHITE, 0, 1, vec4(0.7f, 0.7f, 0.7f, 1));
          ui_.text(vec2(r.x + sc(7), r.y + sc(3)), clip(l->name, Font::Bold, 11.5f, bw - sc(12)), Font::Bold, 11.5f, sel ? WHITE : INK);
          ui_.text(vec2(r.x + sc(7), r.y + sc(18)), clip(fmtMoney(l->price) + " · do " + mbpsText(l->capMbps) + " Mbit/s · UKE " + fmtMoney(l->feeMonth) + "/mies.", Font::Medium, 11, bw - sc(12)), Font::Medium, 11,
                   sel ? WHITE : DIM);
          if (hov && ui_.clicked) bizModel_ = l->model;
          shown++;
        }
        y += float((shown + 1) / 2) * sc(38) + sc(4);
        ui_.text(vec2(dx, y + sc(5)), "Kto montuje", Font::Bold, 13, INK);
        for (int k = 0; k < 2; k++) {
          const Rect r{dx + sc(100) + float(k) * sc(156), y, sc(150), sc(26)};
          if (int(bizSelf_) == k) ui_.rect(r.inset(-2), NAVY);
          if (btn(r, k ? "Ja, osobiście" : "Moi monterzy")) bizSelf_ = k == 1, bizErr_.clear();
        }
        y += sc(33);
        if (pick) {
          const float cost = float(pick->price + BIZ_KIT), net = float(L.price) - float(pick->feeMonth) - 40.f;
          std::string s = "Koszt: " + fmtMoney(cost) + " z masztem ściennym. ";
          if (net > 0) s += "Zwróci się po ok. " + std::to_string(std::max(1, int(std::ceil(std::max(0.f, cost - float(L.fee)) / net)))) + " mies.";
          line(s, Font::SemiBold, 12, INK);
        }
        if (!bizErr_.empty()) line(bizErr_, Font::SemiBold, 12, RD);
        const float by = bot - sc(34);
        if (btn(Rect{dx, by, sc(210), sc(28)}, "Przyjmij zamówienie", pick != nullptr)) {
          std::string why;
          if (bizAccept(size_t(bizPick_), bizFrom_, bizModel_, bizSelf_, &why)) bizErr_.clear();
          else bizErr_ = why;
        }
        if (btn(Rect{dx + sc(218), by, sc(110), sc(28)}, "Odrzuć")) bizEnd(size_t(bizPick_), false);
        return;
      }
      const LinkDef* l = linkFind(L.model);
      line("Ze stacji: " + siteName(L.from), Font::Medium, 12, INK);
      line("Radiolinia: " + (l ? l->name : L.model), Font::Medium, 12, INK);
      y += sc(6);
      const float by = bot - sc(34);
      if (L.state == 1) {
        const StaffJob* job = nullptr;
        for (auto& j : jobs_)
          if (j.site == "biz:" + L.id) job = &j;
        line("Zestaw: " + std::string(clock_.minutes < L.ready ? "przyjedzie " + dstr(L.ready) : "dostarczony"), Font::SemiBold, 12, clock_.minutes < L.ready ? OR : GR);
        line(std::string(L.near ? "[x]" : "[ ]") + " Antena na wieży", Font::SemiBold, 12, L.near ? GR : INK);
        line(std::string(L.far ? "[x]" : "[ ]") + " Maszt i antena na budynku firmy", Font::SemiBold, 12, L.far ? GR : INK);
        line("[ ] Ustawienie na sygnał i uruchomienie", Font::SemiBold, 12, INK);
        y += sc(6);
        if (job) line(job->state == 0 ? "Monterzy będą na miejscu " + dstr(job->arrive) + "." : "Monterzy pracują.", Font::Medium, 12, NAVY);
        else
          line("Montujesz osobiście. Wejdź na wieżę " + siteName(L.from) + ", obróć się w stronę firmy i przytrzymaj E. Potem podejdź do masztu na ścianie firmy, przytrzymaj E i ustaw antenę kółkiem myszy. "
               "Drogę pokazuje znacznik na ekranie i na minimapie.", Font::Medium, 12, NAVY);
        line((L.late ? "Termin minął " : "Termin uruchomienia: ") + dstr(L.due) + (L.late ? " – bez opłaty za instalację." : ""), Font::SemiBold, 12, L.late ? RD : INK);
        if (!bizErr_.empty()) line(bizErr_, Font::SemiBold, 12, RD);
        std::string why;
        if (!job && btn(Rect{dx, by, sc(200), sc(28)}, "Wyślij monterów")) bizErr_ = bizCrew(size_t(bizPick_), &why) ? "" : why;
        if (job && job->state == 0 && btn(Rect{dx, by, sc(200), sc(28)}, "Zrobię to osobiście")) {
          jobs_.erase(std::remove_if(jobs_.begin(), jobs_.end(), [&](const StaffJob& j) { return j.site == "biz:" + L.id; }), jobs_.end());
          L.self = true;
        }
        const bool free = !L.near && !L.far && (!job || job->state == 0);
        if (free && btn(Rect{dx + sc(208), by, sc(150), sc(28)}, "Zmień wybór")) bizErr_ = bizUndo(size_t(bizPick_), &why) ? "" : why;
        return;
      }
      const LinkAim A = bizAim(L);
      const float feed = bizFeed(L.from);
      std::snprintf(b, sizeof(b), "Odległość %.2f km · poziom odbioru %.0f dBm · zapas %.0f dB", A.km, A.rslDbm, A.marginDb);
      for (char* c = b; *c; c++) if (*c == '.') *c = ',';
      line(b, Font::Medium, 12, INK);
      line("Ruch teraz " + mbpsText(bizMbps(L, false)) + " Mbit/s, w szczycie " + mbpsText(bizMbps(L, true)) + " Mbit/s. Idzie przez łącze stacji i łącze główne bazy.", Font::Medium, 12, DIM);
      line("Działa od " + dstr(L.since) + ", umowa do " + dstr(L.until) + ". Potem firma przedłuży ją po cenie rynkowej.", Font::Medium, 12, DIM);
      y += sc(4);
      if (feed <= 0) line("Awaria: stacja " + siteName(L.from) + " nie ma połączenia z siecią. Firma nie płaci, a po trzech tygodniach rozwiąże umowę.", Font::SemiBold, 12, RD);
      else line("Łącze działa.", Font::SemiBold, 12, GR);
      if (!bizAsk_) {
        if (btn(Rect{dx, by, sc(200), sc(28)}, "Zakończ umowę")) bizAsk_ = true;
      } else {
        ui_.text(vec2(dx, by - sc(20)), "Zdjąć anteny i stracić " + fmtMoney(L.price) + " miesięcznie?", Font::SemiBold, 12, RD);
        if (btn(Rect{dx, by, sc(140), sc(28)}, "Tak, zakończ")) {
          toast("Umowa zakończona: " + L.firm);
          bizAsk_ = false;
          bizEnd(size_t(bizPick_), true);
        } else if (btn(Rect{dx + sc(148), by, sc(110), sc(28)}, "Zostaw")) bizAsk_ = false;
      }
      return;
    }
    if (ofertaTab_ == 1 && noRivals_) {
      ui_.text(vec2(body.x, y), "Hurt na światłowodzie do domów", Font::Bold, 15, INK);
      y += sc(24);
      para("Grasz bez konkurencji, więc nie ma operatorów, którzy kupowaliby od Ciebie hurt.", Font::Medium, 13, DIM);
    } else if (ofertaTab_ == 1) {
      const GameDate hd = gameDate(clock_.minutes);
      const float hy = float(hd.year) + float(hd.yday) / 365.f;
      const vec4 GR(0, 0.4f, 0.1f, 1), RD(0.7f, 0.1f, 0.1f, 1);
      ui_.text(vec2(body.x, y), "Hurt na światłowodzie do domów", Font::Bold, 15, INK);
      y += sc(24);
      para("Inni operatorzy sprzedają internet na Twojej sieci pod własną marką i płacą Ci co miesiąc za każdą linię. Przyłącza robią Twoi monterzy (150 zł za uruchomienie). "
           "Część klientów wybierze ich zamiast Ciebie, ale w sumie podłączysz więcej domów.", Font::Regular, 12, DIM);
      y += sc(8);
      int units = 0;
      float busy = 0;
      for (auto& n : ftth_) units += ftthCount(n, 2), busy += ftthMbps(n, true, true);
      if (hy < FTTH_FROM || !units) {
        para(hy < FTTH_FROM ? "Światłowód do domów wejdzie na rynek w 2006 r." : "Nie masz jeszcze gotowej sieci do domów. Zleć ją monterom, a operatorzy sami się zgłoszą.", Font::SemiBold, 13, NAVY);
        if (hy >= FTTH_FROM && btn(Rect{lx, y + sc(6), sc(330), sc(28)}, "Zbuduj sieć w miejscowości (Kadry)")) pcApp_ = 13, kadryMode_ = 3;
      } else {
        if (hurtPrice_ <= 0) hurtPrice_ = hurtRef(hy);
        ui_.text(vec2(lx, y + sc(6)), "Twoja stawka za linię:", Font::SemiBold, 12, INK);
        if (btn(Rect{lx + sc(160), y, sc(28), sc(26)}, "-", hurtPrice_ > 5)) hurtPrice_--;
        ui_.text(vec2(lx + sc(232), y + sc(5)), fmtMoney(hurtPrice_), Font::Bold, 13, INK, Align::Center);
        if (btn(Rect{lx + sc(276), y, sc(28), sc(26)}, "+", hurtPrice_ < 200)) hurtPrice_++;
        ui_.text(vec2(lx + sc(320), y + sc(6)), "rynek: ok. " + fmtMoney(hurtRef(hy)) + " miesięcznie. Im taniej, tym więcej linii sprzedadzą.", Font::Medium, 12, DIM);
        y += sc(38);
        for (int o = 0; o < 4; o++) {
          const RivalOp& R = rivalOps()[size_t(o)];
          if (hy < R.from) continue;
          Hurt& h = hurt_[o];
          const Rect box{lx, y, w, sc(50)};
          bevel(box, false);
          ui_.rect(box.inset(2), WHITE);
          ui_.rect(Rect{box.x + sc(10), box.y + sc(9), sc(12), sc(12)}, R.color);
          ui_.text(vec2(box.x + sc(30), box.y + sc(6)), R.name, Font::Bold, 13, INK);
          std::string st;
          vec4 c = DIM;
          const int lines = hurtSubs(o);
          if (h.state == 2) {
            st = std::to_string(lines) + " linii po " + fmtMoney(h.rate) + " = " + fmtMoney(float(lines * h.rate)) + "/mies. · umowa do " + dstr(h.until) + (h.ending ? " (wypowiedziana)" : "");
            if (h.at > 0) st += " · nowa stawka " + fmtMoney(h.ask) + ", odpowiedź " + dstr(h.at);
            c = GR;
          } else if (h.state == 1) st = "Oferta " + fmtMoney(h.ask) + " za linię wysłana, odpowiedź " + dstr(h.at), c = NAVY;
          else if (h.state == 3) st = "Proponuje " + fmtMoney(h.ask) + " za linię, ważne do " + dstr(h.at), c = NAVY;
          else if (units < hurtMin(o)) st = "Wejdzie od " + std::to_string(hurtMin(o)) + " lokali w zasięgu (masz " + std::to_string(units) + ")";
          else st = "Brak umowy";
          const float bw = sc(150), bx = box.x + box.w - bw - sc(8), by = box.y + sc(11);
          ui_.text(vec2(box.x + sc(30), box.y + sc(26)), clip(st, Font::SemiBold, 12, box.w - 2 * bw - sc(60)), Font::SemiBold, 12, c);
          const std::string nm = R.name + ": ";
          std::string why;
          if (h.state == 2) {
            if (h.at <= 0 && h.rate != hurtPrice_ && !h.ending && btn(Rect{bx - bw - sc(8), by, bw, sc(28)}, "Zaproponuj " + fmtMoney(hurtPrice_))) toast(offerHurt(o, &why) ? nm + "propozycja wysłana" : why);
            if (!h.ending && btn(Rect{bx, by, bw, sc(28)}, "Wypowiedz")) {
              h.ending = true, h.until = std::min(h.until, clock_.minutes + 90 * 1440.0), h.ask = 0, h.at = 0;
              toast(nm + "umowa wygaśnie " + dstr(h.until));
            } else if (h.ending && btn(Rect{bx, by, bw, sc(28)}, "Cofnij")) h.ending = false, h.until = clock_.minutes + 730 * 1440.0;
          } else if (h.state == 3) {
            if (btn(Rect{bx - bw - sc(8), by, bw, sc(28)}, "Przyjmij " + fmtMoney(h.ask))) signHurt(o);
            if (btn(Rect{bx, by, bw, sc(28)}, "Odrzuć")) h.state = 0, h.ask = 0, h.at = 0;
          } else if (h.state == 0 && btn(Rect{bx, by, bw, sc(28)}, "Wyślij ofertę", units >= hurtMin(o))) toast(offerHurt(o, &why) ? nm + "oferta wysłana" : why);
          y += box.h + sc(6);
        }
        y += sc(6);
        para("Razem: " + std::to_string(hurtSubs()) + " linii, " + fmtMoney(hurtMonth()) + "/mies. · ruch w szczycie " + mbpsText(busy) + " Mbit/s", Font::SemiBold, 13, INK);
        para("Ruch hurtowy operatorzy odbierają na styku w Twojej bazie: nie obciąża łącza głównego, tylko światłowód stacji, z której wychodzi sieć.", Font::Regular, 12, DIM);
      }
    } else {
    ui_.text(vec2(body.x, y), "Abonament", Font::Bold, 15, INK);
    y += sc(24);
    int post = std::max(0, clients_ - int(prepaidF_));
    std::snprintf(b, sizeof(b), "Klienci na abonament: %d · przychód ok. %s miesięcznie z klienta", post, fmtMoney(arpuNow()).c_str());
    para(b, Font::SemiBold, 12, INK);
    para("Umowa na 12–24 miesiące, rachunek co miesiąc. Wysoki przychód z klienta, ale nie każdy chce (lub może) podpisać umowę.", Font::Regular, 12, DIM);
    y += sc(14);
    ui_.text(vec2(body.x, y), "Na kartę (prepaid)", Font::Bold, 15, INK);
    y += sc(24);
    para("Startery w kioskach i na stacjach paliw, doładowania bez umowy. Przyciąga klientów, którzy nie podpiszą abonamentu (młodzież, "
         "osoby bez stałych dochodów, drugi telefon) – rynek rośnie, ale przychód z karty to ok. 40% abonamentu, a klienci częściej odchodzą.",
         Font::Regular, 12, DIM);
    y += sc(6);
    if (prepaidState_ == 0) {
      if (btn(Rect{lx, y, sc(330), sc(30)}, "Uruchom ofertę na kartę – 180 000 zł", money_ >= 180000)) launchPrepaid();
      y += sc(38);
      para("Wdrożenie platformy naliczania doładowań i dystrybucji starterów trwa 14 dni.", Font::Medium, 12, NAVY);
    } else if (prepaidState_ == 1) {
      para("Wdrożenie trwa – start oferty: " + dstr(prepaidAt_), Font::SemiBold, 13, NAVY);
    } else {
      float tot = std::max(1.f, float(clients_));
      std::snprintf(b, sizeof(b), "Klienci na kartę: %d (%.0f%% sieci) · przychód ok. %s miesięcznie z karty", int(prepaidF_), prepaidF_ / tot * 100.f,
                    fmtMoney(prepaidArpu()).c_str());
      para(b, Font::SemiBold, 12, vec4(0, 0.4f, 0.1f, 1));
      y += sc(4);
      ui_.text(vec2(lx, y + sc(5)), "Cennik karty:", Font::SemiBold, 12, INK);
      const char* PL[3] = {"Tani", "Standardowy", "Drogi"};
      const char* PD[3] = {"najwięcej nowych klientów, 85% przychodu z karty", "zrównoważony", "mniej klientów na kartę, 120% przychodu z karty"};
      for (int k = 0; k < 3; k++) {
        Rect r{lx + sc(110) + k * sc(130), y, sc(122), sc(26)};
        if (prepaidPrice_ == k) ui_.rect(r.inset(-2), NAVY);
        if (btn(r, PL[k])) prepaidPrice_ = k;
      }
      y += sc(34);
      para(std::string("Teraz: ") + PL[prepaidPrice_] + " – " + PD[prepaidPrice_] + ".", Font::Medium, 12, DIM);
    }
    // --- internet światłowodowy do domu
    y += sc(14);
    ui_.text(vec2(body.x, y), "Internet światłowodowy do domu", Font::Bold, 15, INK);
    y += sc(24);
    const GameDate fd = gameDate(clock_.minutes);
    const float fy = float(fd.year) + float(fd.yday) / 365.f;
    const vec4 GR(0, 0.4f, 0.1f, 1);
    if (fy < FTTH_FROM) {
      para("Technika GPON wejdzie na rynek w 2006 r. – wtedy monterzy będą mogli wieszać kabel na słupach i podłączać domy.", Font::Medium, 12, DIM);
    } else {
      ftthDefaults();
      if (ftth_.empty()) para("Monterzy wieszają kabel na słupach wzdłuż ulic, spawają włókna w mufach i ciągną przyłącza do domów. Najpierw wybierz miejscowość.", Font::Regular, 12, DIM);
      float sh[3];
      const float want = ftthShares(fy, sh);
      const int subs = ftthSubs();
      const std::vector<int> sp = ftthSpeeds(fy);
      auto spd = [](int m) { return m >= 1000 ? std::to_string(m / 1000) + " Gbit/s" : std::to_string(m) + " Mbit/s"; };
      const float c0 = lx, c1 = lx + sc(150), c2 = lx + sc(330), c3 = lx + sc(470);
      ui_.text(vec2(c0, y), "Prędkość (kliknij)", Font::SemiBold, 11, DIM);
      ui_.text(vec2(c1, y), "Cena za miesiąc", Font::SemiBold, 11, DIM);
      ui_.text(vec2(c2, y), "Na rynku", Font::SemiBold, 11, DIM);
      ui_.text(vec2(c3, y), "Klienci", Font::SemiBold, 11, DIM);
      y += sc(17);
      for (int k = 0; k < 3; k++) {
        FtthPack& p = ftthPacks_[k];
        if (btn(Rect{c0, y, sc(136), sc(25)}, p.mbps ? spd(p.mbps) : "wyłączony")) {   // kolejna prędkość z rynku, potem „wyłączony”
          int nx = 0;
          for (int s : sp)
            if (s > p.mbps && !nx) nx = s;
          p.mbps = nx, p.price = nx ? ftthRef(nx, fy) : 0;
        }
        if (p.mbps) {
          if (btn(Rect{c1, y, sc(28), sc(25)}, "-", p.price > 19)) p.price -= 5;
          ui_.text(vec2(c1 + sc(75), y + sc(5)), fmtMoney(p.price), Font::Bold, 13, INK, Align::Center);
          if (btn(Rect{c1 + sc(122), y, sc(28), sc(25)}, "+", p.price < 400)) p.price += 5;
          ui_.text(vec2(c2, y + sc(5)), fmtMoney(ftthRef(p.mbps, fy)), Font::Medium, 12, DIM);
          ui_.text(vec2(c3, y + sc(5)), std::to_string(int(std::lround(float(subs) * sh[k]))) + " (" + std::to_string(int(std::lround(sh[k] * 100.f))) + "%)", Font::SemiBold, 12, INK);
        }
        y += sc(29);
      }
      std::snprintf(b, sizeof(b), "Przy tych cenach umowę podpisze do %.0f%% domów w zasięgu sieci.", want * 100.f);
      para(b, Font::SemiBold, 12, want > 0.3f ? GR : vec4(0.7f, 0.4f, 0.f, 1));
      if (!ftth_.empty()) {
        float busy = 0;
        int wait = 0;
        for (auto& n : ftth_) busy += ftthMbps(n, true), wait += ftthCount(n, 1);
        para("Klienci: " + std::to_string(subs) + " · przychód " + fmtMoney(float(subs) * ftthArpu(fy)) + "/mies. · ruch w szczycie " + mbpsText(busy) + " Mbit/s · na przyłącze czeka " + std::to_string(wait),
             Font::SemiBold, 12, INK);
        y += sc(4);
        if (btn(Rect{lx, y, sc(330), sc(26)}, std::string(ftthAuto_ ? "[x]" : "[ ]") + " Wolni monterzy sami robią przyłącza")) ftthAuto_ = !ftthAuto_;
        y += sc(32);
        for (size_t k = 0; k < ftth_.size(); k++) {
          const FtthNet& n = ftth_[k];
          if (y + sc(30) > body.y + body.h - sc(38)) {
            ui_.text(vec2(lx, y), "… i " + std::to_string(ftth_.size() - k) + " więcej", Font::Medium, 12, DIM);
            y += sc(18);
            break;
          }
          const Rect box{lx, y, w, sc(28)};
          bevel(box, false);
          ui_.rect(box.inset(2), WHITE);
          const bool bld = n.done < n.hours, up = ftthUp(n);
          std::string t = ftthName(n) + " – " + std::to_string(ftthCount(n, 0)) + " klientów z " + std::to_string(ftthCount(n, 2)) + " lokali, czeka " + std::to_string(ftthCount(n, 1));
          if (bld) t += " · budowa " + std::to_string(int(100.f * n.done / std::max(n.hours, 1.f))) + "%";
          if (!up) t += " · nie działa (brak łącza: " + siteName(n.from) + ")";
          ui_.text(vec2(box.x + sc(8), box.y + sc(6)), clip(t, Font::SemiBold, 12, box.w - sc(200)), Font::SemiBold, 12, up ? INK : vec4(0.7f, 0.1f, 0.1f, 1));
          if (btn(Rect{box.x + box.w - sc(180), box.y + sc(3), sc(176), sc(22)}, "Wyślij na przyłącza", ftthCount(n, 1) > 0)) {
            std::string why;
            toast(orderDrops(k, &why) ? "Monterzy jadą na przyłącza: " + ftthName(n) : why);
          }
          y += box.h + sc(4);
        }
      }
      if (btn(Rect{lx, y + sc(2), sc(330), sc(28)}, ftth_.empty() ? "Zbuduj sieć w miejscowości (Kadry)" : "Kolejna miejscowość lub rozbudowa (Kadry)")) pcApp_ = 13, kadryMode_ = 3;
    }
    }
  } else if (pcApp_ == 10) {
    // ===== REKLAMA
    float y = y0, lx = body.x + sc(10);
    GameDate gdr = gameDate(clock_.minutes);
    float yr = gdr.year + gdr.yday / 365.f;
    char b[200];
    ui_.text(vec2(body.x, y), "Kampanie reklamowe", Font::Bold, 15, INK);
    std::snprintf(b, sizeof(b), "Rozpoznawalność marki: %.0f%%", awareness_ * 100.f);
    ui_.text(vec2(body.x + body.w - sc(10), y + sc(2)), b, Font::Bold, T, NAVY, Align::Right);
    y += sc(24);
    for (auto& l : wrapText(ui_, "Reklama podnosi rozpoznawalność marki: więcej mieszkańców w zasięgu Twojej sieci wybiera Twoją ofertę i klienci "
                                 "przybywają szybciej. Działa tylko tam, gdzie jest zasięg – bez stacji nikt nie podpisze umowy. Rozpoznawalność "
                                 "po kampanii powoli spada.",
                            Font::Regular, 12, body.w - sc(20))) {
      ui_.text(vec2(lx, y), l, Font::Regular, 12, DIM);
      y += sc(16);
    }
    y += sc(8);
    for (auto& d : campaignDefs()) {
      if (yr < d.from || yr >= d.to) continue;
      double end = -1;
      for (auto& c : campaigns_)
        if (c.id == d.id) end = c.end;
      Rect box{body.x, y, body.w, sc(50)};
      if (box.y + box.h > body.y + body.h) break;
      bevel(box, false);
      ui_.rect(box.inset(2), end > 0 ? vec4(0.9f, 0.96f, 0.9f, 1) : WHITE);
      ui_.text(vec2(box.x + sc(10), box.y + sc(6)), d.name, Font::Bold, T, INK);
      std::string info = clip(d.desc, Font::Medium, 12, box.w - sc(330));
      ui_.text(vec2(box.x + sc(10), box.y + sc(27)), info, Font::Medium, 12, DIM);
      std::snprintf(b, sizeof(b), "%s · %d dni", fmtMoney(d.price).c_str(), d.days);
      ui_.text(vec2(box.x + box.w - sc(180), box.y + sc(6)), b, Font::SemiBold, 12, INK, Align::Right);
      if (end > 0) ui_.text(vec2(box.x + box.w - sc(180), box.y + sc(27)), "trwa do " + dstr(end), Font::SemiBold, 12, vec4(0, 0.45f, 0.1f, 1), Align::Right);
      if (btn(Rect{box.x + box.w - sc(165), box.y + sc(12), sc(155), sc(26)}, end > 0 ? "Przedłuż" : "Zamów", money_ >= d.price)) {
        std::string why;
        if (!startCampaign(d.id, &why)) toast(why);
      }
      y += box.h + sc(6);
    }
  } else if (pcApp_ == 14) {
    // ===== SIEDZIBA: rozbudowa bazy
    const auto& D = officeDefs();
    const int top = int(map_.base.offices.size());
    if (pcSel_ < 0 || pcSel_ > top) pcSel_ = officeNext_ > 0 ? officeNext_ : std::min(office_ + 1, top);
    const float lw = body.w * 0.36f, rx = body.x + lw + sc(14), rw = body.w - lw - sc(14);
    const vec4 GREEN(0, 0.4f, 0.1f, 1);
    float y = y0;
    ui_.text(vec2(body.x, y), "Siedziba firmy", Font::Bold, 14, INK);
    y += sc(24);
    const float rowH = std::min(sc(76), (body.y + body.h - y - sc(40)) / float(top + 1) - sc(6));
    for (int k = 0; k <= top; k++) {
      Rect box{body.x, y, lw, rowH};
      const bool sel = pcSel_ == k, now = office_ == k;
      bevel(box, !sel);
      ui_.rect(box.inset(2), sel ? NAVY : WHITE);
      ui_.text(vec2(box.x + sc(10), box.y + sc(8)), D[size_t(k)].name, Font::Bold, T, sel ? WHITE : INK);
      std::string st = now ? "Twoja obecna siedziba" : officeNext_ == k && k > 0 ? "w budowie – odbiór " + dstr(officeDone_) : k < office_ ? "poprzednia siedziba"
                       : fmtMoney(D[size_t(k)].price) + " · " + std::to_string(D[size_t(k)].days) + " dni budowy";
      ui_.text(vec2(box.x + sc(10), box.y + sc(28)), clip(st, Font::Medium, 12, lw - sc(20)), Font::Medium, 12, sel ? vec4(0.85f, 0.9f, 1, 1) : now ? GREEN : DIM);
      if (ui_.hovered(box) && ui_.clicked) pcSel_ = k, audio::play("ui_click", 0.5f);
      y += rowH + sc(6);
    }
    for (auto& l : wrapText(ui_, "Szafa, kable i sprzęt zostają na swoich miejscach – sieć działa przez całą budowę. Można od razu zamówić wyższy standard.", Font::Regular, 12, lw)) {
      if (y > body.y + body.h - sc(14)) break;
      ui_.text(vec2(body.x, y), l, Font::Regular, 12, DIM);
      y += sc(16);
    }
    const OfficeDef& d = D[size_t(pcSel_)];
    const float ph = std::min(rw * 0.6f, body.h * 0.5f);
    preview(Rect{rx, y0, ph * 1.0f, ph}, pcSel_ == 0 ? "base_garage" : "siedziba_" + std::to_string(pcSel_), d.name);
    // korzyści obok podglądu
    float fx = rx + ph + sc(14), fy = y0, fw = rw - ph - sc(14);
    ui_.text(vec2(fx, fy), clip(d.name, Font::Bold, 14, fw), Font::Bold, 14, INK);
    fy += sc(24);
    auto fact = [&](const std::string& a, const std::string& b, vec4 c) {
      ui_.text(vec2(fx, fy), a, Font::Medium, 12, DIM);
      ui_.text(vec2(fx, fy + sc(16)), clip(b, Font::SemiBold, T, fw), Font::SemiBold, T, c);
      fy += sc(38);
    };
    auto pct = [](float v) { return std::to_string(int(std::lround(v * 100.f))) + "%"; };
    fact("Przyrost klientów", d.growth > 0 ? "+" + pct(d.growth) : "bez zmian", d.growth > 0 ? GREEN : INK);
    fact("Czas zleceń i dojazdu brygad", d.speed > 0 ? "−" + pct(d.speed) : "bez zmian", d.speed > 0 ? GREEN : INK);
    fact("Miejsce dla monterów", std::to_string(d.crew) + " osób (masz " + std::to_string(staff_.size()) + ")", INK);
    fact("Utrzymanie", d.upkeep ? fmtMoney(d.upkeep) + "/mies." : "brak", INK);
    float ty = y0 + ph + sc(12);
    for (auto& l : wrapText(ui_, d.desc, Font::Regular, T, rw)) {
      ui_.text(vec2(rx, ty), l, Font::Regular, T, INK);
      ty += sc(18);
    }
    ty += sc(8);
    if (officeNext_ > 0) {
      const float f = float(std::clamp((clock_.minutes - officeStart_) / std::max(1.0, officeDone_ - officeStart_), 0.0, 1.0));
      ui_.text(vec2(rx, ty), "Budowa: " + D[size_t(officeNext_)].name + " – " + std::to_string(int(f * 100.f)) + "%, odbiór " + dstr(officeDone_), Font::SemiBold, T, NAVY);
      Rect bar{rx, ty + sc(22), rw, sc(12)};
      bevel(bar, false);
      ui_.rect(Rect{bar.x + 2, bar.y + 2, (bar.w - 4) * f, bar.h - 4}, vec4(0.2f, 0.6f, 0.3f, 1));
    } else if (pcSel_ > office_) {
      ui_.text(vec2(rx, ty + sc(6)), "Koszt: " + fmtMoney(d.price) + " · " + std::to_string(d.days) + " dni", Font::Bold, 14, INK);
      if (btn(Rect{rx + rw - sc(210), ty, sc(210), sc(30)}, "Zamów budowę", money_ >= d.price)) {
        std::string why;
        if (!orderOffice(pcSel_, &why)) toast(why);
      }
      if (money_ < d.price) ui_.text(vec2(rx, ty + sc(30)), "Brakuje " + fmtMoney(d.price - money_), Font::SemiBold, 12, vec4(0.7f, 0.1f, 0.1f, 1));
    }
  } else if (pcApp_ == 13) {
    // ===== KADRY: monterzy na etacie i zlecenia montażu
    refreshCandidates();
    const char* LV[3] = {"monter", "monter wysokościowy", "brygadzista"};
    float lw = body.w * 0.46f, y = y0;
    char b[200];
    std::snprintf(b, sizeof(b), "Twoi monterzy (%zu) · pensje %s/mies. z ZUS", staff_.size(), fmtMoney(staffWagesMonth()).c_str());
    ui_.text(vec2(body.x, y), b, Font::Bold, 14, INK);
    y += sc(24);
    if (staff_.empty()) {
      for (auto& l : wrapText(ui_, "Nie masz jeszcze pracowników. Zatrudnij monterów – sami pojadą na stację, powieszą anteny i RRU, "
                                   "zamontują urządzenia w szafie i podłączą kable. Na wieżę wchodzą co najmniej we dwóch.",
                              Font::Regular, 12, lw - sc(10))) {
        ui_.text(vec2(body.x + sc(4), y), l, Font::Regular, 12, DIM);
        y += sc(16);
      }
      y += sc(6);
    }
    for (size_t i = 0; i < staff_.size(); i++) {
      if (y + sc(40) > body.y + body.h * 0.55f) {
        ui_.text(vec2(body.x + sc(4), y), "… i " + std::to_string(staff_.size() - i) + " więcej", Font::Medium, 12, DIM);
        y += sc(18);
        break;
      }
      const Worker& w = staff_[i];
      Rect box{body.x, y, lw, sc(38)};
      bevel(box, false);
      ui_.rect(box.inset(2), WHITE);
      std::string where = "w bazie";
      for (auto& jb : jobs_)
        for (int c : jb.crew)
          if (c == int(i)) where = (jb.state == 0 ? "jedzie: " : "pracuje: ") + siteName(jb.site);
      ui_.text(vec2(box.x + sc(8), box.y + sc(4)), clip(w.name + " · " + LV[std::clamp(w.level, 1, 3) - 1], Font::Bold, 12, box.w - sc(110)), Font::Bold, 12, INK);
      ui_.text(vec2(box.x + sc(8), box.y + sc(20)), clip(fmtMoney(w.wage) + " · " + where, Font::Medium, 11, box.w - sc(110)), Font::Medium, 11,
               where == "w bazie" ? DIM : vec4(0, 0.4f, 0.1f, 1));
      if (btn(Rect{box.x + box.w - sc(96), box.y + sc(7), sc(88), sc(24)}, "Zwolnij", !workerBusy(int(i)))) {
        fireWorker(i);
        break;
      }
      y += box.h + sc(4);
    }
    y += sc(10);
    ui_.text(vec2(body.x, y), "Kandydaci z ogłoszenia (nowi co miesiąc)", Font::Bold, 14, INK);
    y += sc(22);
    for (size_t i = 0; i < candidates_.size(); i++) {
      const Worker& w = candidates_[i];
      Rect box{body.x, y, lw, sc(38)};
      if (box.y + box.h > body.y + body.h) break;
      bevel(box, false);
      ui_.rect(box.inset(2), WHITE);
      ui_.text(vec2(box.x + sc(8), box.y + sc(4)), clip(w.name + " · " + LV[std::clamp(w.level, 1, 3) - 1], Font::Bold, 12, box.w - sc(110)), Font::Bold, 12, INK);
      const char* SPD[3] = {"tempo pracy 100%", "tempo pracy 120%", "tempo pracy 140%"};
      ui_.text(vec2(box.x + sc(8), box.y + sc(20)), fmtMoney(w.wage) + "/mies. · " + SPD[std::clamp(w.level, 1, 3) - 1], Font::Medium, 11, DIM);
      if (btn(Rect{box.x + box.w - sc(96), box.y + sc(7), sc(88), sc(24)}, "Zatrudnij")) {
        std::string why;
        if (!hireWorker(i, &why)) toast(why);
        break;
      }
      y += box.h + sc(4);
    }
    if (candidates_.empty()) ui_.text(vec2(body.x + sc(4), y), "Brak kandydatów – nowe zgłoszenia w przyszłym miesiącu.", Font::Medium, 12, DIM);

    // --- prawa kolumna: zlecenie montażu
    float rx = body.x + lw + sc(14), rw = body.x + body.w - rx;
    y = y0;
    {
      const char* MODES[4] = {"Sprzęt z placu", "Zakup sprzętu", "Światłowód", "Do domów"};
      for (int m = 0; m < 4; m++) {
        Rect r{rx + m * (rw / 4 + sc(0.7f)), y, rw / 4 - sc(2), sc(24)};
        if (kadryMode_ == m) {
          ui_.rect(r, WHITE);
          ui_.text(vec2(r.x + r.w / 2, r.y + sc(4)), MODES[m], Font::Bold, 12, INK, Align::Center);
        } else if (btn(r, MODES[m])) kadryMode_ = m;
      }
    }
    y += sc(30);
    std::vector<int> opts{-1};
    for (size_t i = 0; i < sites_.size(); i++)
      if (sites_[i].station) opts.push_back(int(i));
    pcJobSite_ = std::clamp(pcJobSite_, 0, int(opts.size()) - 1);
    int idx = opts[size_t(pcJobSite_)];
    std::string sid = idx < 0 ? "base" : sites_[size_t(idx)].id;
    const bool towns = kadryMode_ == 3 && !map_.towns.empty();   // światłowód do domów: zamiast stacji miejscowość
    if (towns && (ftthTown_ < 0 || ftthTown_ >= int(map_.towns.size()))) {
      ftthTown_ = 0;
      for (size_t i = 0; i < map_.towns.size(); i++)
        if (glm::length(map_.towns[i].position - map_.base.garage) < glm::length(map_.towns[size_t(ftthTown_)].position - map_.base.garage)) ftthTown_ = int(i);
    }
    int& pickN = towns ? ftthTown_ : pcJobSite_;
    if (btn(Rect{rx, y, sc(28), sc(26)}, "<", pickN > 0)) pickN--;
    Rect nf{rx + sc(32), y, rw - sc(64), sc(26)};
    bevel(nf, false);
    ui_.rect(nf.inset(2), WHITE);
    ui_.text(vec2(nf.x + nf.w / 2, nf.y + sc(5)), clip(towns ? map_.towns[size_t(ftthTown_)].name : siteName(sid), Font::SemiBold, 12, nf.w - sc(10)), Font::SemiBold, 12, INK, Align::Center);
    if (btn(Rect{rx + rw - sc(28), y, sc(28), sc(26)}, ">", pickN + 1 < (towns ? int(map_.towns.size()) : int(opts.size())))) pickN++;
    y += sc(34);
    int nsec = std::max(1, siteSectors(idx));
    int freeW = 0;
    for (int i = 0; i < int(staff_.size()); i++) freeW += !workerBusy(i);
    if (buySite_ != idx) {   // inna stacja – nowy plan
      buySite_ = idx;
      buyLayers_.clear();
    }
    if (kadryMode_ == 3) {
      // światłowód do domów: miejscowość, ile budynków; mapka z siecią i mufami
      const GameDate nd = gameDate(clock_.minutes);
      const float yr = float(nd.year) + float(nd.yday) / 365.f;
      ui_.text(vec2(rx, y + sc(4)), "Ile", Font::SemiBold, 12, INK);
      static const int LIM[4] = {30, 80, 200, 100000};
      const char* LT[4] = {"30 budynków", "80 budynków", "200 budynków", "Wszystkie"};
      const float lab = sc(38), cw = (rw - lab) / 4;
      for (int m = 0; m < 4; m++) {
        const Rect r{rx + lab + cw * float(m), y, cw - sc(3), sc(22)};
        if (ftthSize_ == m) {
          ui_.rect(r, NAVY);
          ui_.text(vec2(r.x + r.w / 2, r.y + sc(4)), LT[m], Font::Bold, 11, WHITE, Align::Center);
        } else if (btn(r, LT[m])) ftthSize_ = m;
      }
      y += sc(30);
      ui_.text(vec2(rx, y + sc(4)), "Mufy", Font::SemiBold, 12, INK);
      for (int m = 0; m < 2; m++) {
        const char* MT[2] = {"Kopułowe (czarne)", "Skrzynki (białe)"};
        const Rect r{rx + lab + cw * 2 * float(m), y, cw * 2 - sc(3), sc(22)};
        if (int(ftthBox_) == m) {
          ui_.rect(r, NAVY);
          ui_.text(vec2(r.x + r.w / 2, r.y + sc(4)), MT[m], Font::Bold, 11, WHITE, Align::Center);
        } else if (btn(r, MT[m])) ftthBox_ = m == 1;
      }
      y += sc(30);
      const Town& tw = map_.towns[size_t(ftthTown_)];
      const std::string key = tw.name + ":" + std::to_string(ftthSize_) + ":" + std::to_string(ftthRev_) + ":" + std::to_string(map_.roads.size()) + ":" + std::to_string(sites_.size()) + ":" +
                              std::to_string(fibRev_ ? int(fibers().size()) : 0) + ":" + std::to_string(grownCount_) + (ftthBox_ ? ":s:" : ":k:") + mapId_;
      if (key != ftthPlanKey_) ftthPlan_ = planFtth(ftthTown_, LIM[ftthSize_]), ftthPlanKey_ = key;
      const FtthPlan& P = ftthPlan_;
      FtthNet* busy = nullptr;
      for (auto& n : ftth_)
        if (n.town == tw.name && n.done < n.hours) busy = &n;
      std::vector<std::pair<const FtthNet*, bool>> show;   // sieci w miejscowości i (jaśniej) plan
      for (auto& n : ftth_)
        if (n.town == tw.name) show.push_back({&n, false});
      if (P.ok && !busy) show.push_back({&P.net, true});
      const float mh = std::min(sc(230), body.y + body.h - y - sc(170)), mw = rw * 0.5f;
      if (mh > sc(60)) {
        const Rect mr{rx, y, mw, mh}, im = mr.inset(2);
        const float span = tw.radius * 2.5f, sz = span * im.h / im.w, S = map_.size;
        const vec2 o(tw.position.x - span / 2, tw.position.z - sz / 2);
        bevel(mr, false);
        ui_.image(im, minimapTex_, vec4(1), vec4((o.x + S / 2) / S, (o.y + S / 2) / S, (o.x + span + S / 2) / S, (o.y + sz + S / 2) / S));
        auto m2 = [&](vec3 p) { return vec2(im.x + (p.x - o.x) / span * im.w, im.y + (p.z - o.y) / sz * im.h); };
        auto in = [&](vec2 q) { return q.x > im.x + 2 && q.y > im.y + 2 && q.x < im.x + im.w - 3 && q.y < im.y + im.h - 3; };
        for (auto& [n, plan] : show) {
          const vec4 col = plan ? vec4(0.35f, 1.f, 0.45f, 1) : vec4(0.98f, 0.55f, 0.05f, 1);
          for (auto& f : n->br)
            for (size_t i = 0; i + 1 < f.path.size(); i++) {
              const vec2 a = m2(f.path[i].p), e = m2(f.path[i + 1].p);
              if (!in(a) && !in(e)) continue;
              const int c = std::max(1, int(glm::length(e - a) / 2.5f));
              for (int k = 0; k <= c; k++)
                if (const vec2 q = glm::mix(a, e, float(k) / float(c)); in(q)) ui_.rect(Rect{q.x - 1.2f, q.y - 1.2f, 2.4f, 2.4f}, col);
            }
          for (auto& f : n->br)
            for (auto& p : f.path)
              if (const vec2 q = m2(p.p); p.m && in(q)) ui_.rect(Rect{q.x - sc(2.4f), q.y - sc(2.4f), sc(4.8f), sc(4.8f)}, vec4(1.f, 0.9f, 0.15f, 1), sc(2.4f), 1.f, BLACK);
        }
      }
      const float tx = rx + mw + sc(10), tw2 = rx + rw - tx;
      float ty = y;
      auto line = [&](const std::string& t, vec4 c, Font f = Font::Medium) {
        for (auto& l : wrapText(ui_, t, f, 12, tw2)) {
          ui_.text(vec2(tx, ty), l, f, 12, c);
          ty += sc(16);
        }
      };
      const vec4 RED(0.7f, 0.1f, 0.1f, 1), GREEN(0.05f, 0.42f, 0.1f, 1);
      int units = 0, subs = 0, wait = 0;
      for (auto& n : ftth_)
        if (n.town == tw.name) units += ftthCount(n, 2), subs += ftthCount(n, 0), wait += ftthCount(n, 1);
      if (units) line("Sieć już działa: " + std::to_string(units) + " lokali, " + std::to_string(subs) + " klientów, " + std::to_string(wait) + " czeka", GREEN, Font::SemiBold);
      if (yr < FTTH_FROM) line("Światłowód do domów wejdzie na rynek w 2006 r.", RED, Font::SemiBold);
      if (busy) line("Monterzy budują tu sieć: " + std::to_string(int(100.f * busy->done / std::max(busy->hours, 1.f))) + "%. Domy przy gotowych mufach już zamawiają internet.", NAVY, Font::SemiBold);
      else if (!P.ok) line(P.why, INK, Font::SemiBold);
      else {
        line("Budynków: " + std::to_string(P.net.homes.size()) + ", lokali: " + std::to_string(P.units), INK, Font::Bold);
        std::snprintf(b, sizeof(b), "%.1f km kabla na słupach", P.air / 1000.f);
        for (char* q = b; *q; q++) if (*q == '.') *q = ',';
        line(std::string(b) + " (" + std::to_string(P.oldPoles) + " istniejących, " + std::to_string(P.newPoles) + " nowych)", GREEN);
        line((ftthBox_ ? "Skrzynki ze spawami: " : "Mufy ze spawami: ") + std::to_string(P.net.muffs) + " (żółte kropki)", INK);
        if (ftthBox_) line("Przyłącza z gotową wtyczką – montaż szybszy o 1/3", GREEN);
        line("Skąd: " + siteName(P.net.from), INK);
        if (P.trunk > 900.f) line("Długie dojście – taniej, gdy światłowód ma już stacja w pobliżu.", vec4(0.7f, 0.4f, 0.f, 1));
        float sp = 0;
        int cn = 0;
        for (int w = 0; w < int(staff_.size()) && cn < 4; w++)
          if (!workerBusy(w)) sp += 0.8f + 0.2f * float(staff_[size_t(w)].level), cn++;
        if (cn > 1) line("ok. " + std::to_string(std::max(1, int(std::ceil(P.net.hours / (sp * 0.8f) / 10.f)))) + " dni roboczych (" + std::to_string(cn) + " monterów)", INK);
        else line("Potrzeba co najmniej 2 wolnych monterów.", RED, Font::SemiBold);
        if (yr >= FTTH_FROM) {   // prognoza przy obecnym cenniku
          FtthPack keep[3] = {ftthPacks_[0], ftthPacks_[1], ftthPacks_[2]};
          ftthDefaults();
          float sh[3];
          const float inc = float(P.units) * ftthShares(yr, sh) * ftthArpu(yr) - P.net.fee;
          std::copy(keep, keep + 3, ftthPacks_);
          line("Prognoza: do " + fmtMoney(std::max(inc, 0.f)) + "/mies.", GREEN, Font::SemiBold);
        }
      }
      y = std::max(ty, y + std::max(mh, 0.f)) + sc(8);
      if (busy)
        if (const int left = ftthSwitchBoxes(*busy, false); left && btn(Rect{rx, y, rw - sc(238), sc(28)}, "Zostało " + std::to_string(left) + " muf: daj skrzynki (" + fmtMoney(left * 60) + ")", money_ >= left * 60)) {
          ftthSwitchBoxes(*busy, true);
          toast("Kolejne mufy w " + busy->town + ": białe skrzynki");
        }
      if (P.ok && !busy) ui_.text(vec2(rx, y + sc(6)), "Koszt: " + fmtMoney(P.cost), Font::Bold, 13, money_ >= P.cost ? INK : RED);
      if (btn(Rect{rx + rw - sc(230), y, sc(230), sc(28)}, units ? "Rozbuduj sieć" : "Zleć budowę sieci", P.ok && !busy && yr >= FTTH_FROM && money_ >= P.cost && freeW >= 2)) {
        std::string why;
        if (!orderFtth(ftthTown_, LIM[ftthSize_], &why)) toast(why);
        else toast("Monterzy jadą budować sieć: " + tw.name);
      }
      y += sc(40);
    } else if (kadryMode_ == 2) {
      // światłowód: dokąd (stacja wybrana wyżej), skąd, przepustowość, sposób ułożenia; mapka z trasą
      const Site* st = idx >= 0 ? &sites_[size_t(idx)] : nullptr;
      std::vector<std::string> froms{"base"};
      for (auto& o : sites_)
        if (st && o.built && o.id != st->id && !leadsThrough(o, st->id)) froms.push_back(o.id);
      if (std::find(froms.begin(), froms.end(), fibTo_) == froms.end()) fibTo_ = "base";
      if (!st) {
        for (auto& l : wrapText(ui_, "Wybierz strzałkami stację, do której monterzy mają doprowadzić światłowód. Kabel zacznie się w bazie albo na innej Twojej stacji.",
                                Font::Regular, 12, rw - sc(10))) {
          ui_.text(vec2(rx + sc(4), y), l, Font::Regular, 12, DIM);
          y += sc(16);
        }
        y += sc(10);
      } else {
        const float lab = sc(58);
        ui_.text(vec2(rx, y + sc(4)), "Skąd", Font::SemiBold, 12, INK);
        if (btn(Rect{rx + lab, y, rw - lab, sc(24)}, clip(siteName(fibTo_) + (froms.size() > 1 ? "   (kliknij, żeby zmienić)" : ""), Font::SemiBold, 12, rw - lab - sc(12)), froms.size() > 1))
          fibTo_ = froms[size_t(std::find(froms.begin(), froms.end(), fibTo_) - froms.begin() + 1) % froms.size()];
        y += sc(29);
        const GameDate nd = gameDate(clock_.minutes);
        const float yr = float(nd.year) + float(nd.yday) / 365.f;
        std::vector<const LinkDef*> caps;
        for (auto& d : fiberCatalog())
          if (yr >= d.from && yr < d.to) caps.push_back(&d);
        const LinkDef* cap = nullptr;
        for (auto* d : caps)
          if (d->model == fibCap_) cap = d;
        if (!cap && !caps.empty()) cap = caps.front(), fibCap_ = cap->model;
        ui_.text(vec2(rx, y + sc(4)), "Ile", Font::SemiBold, 12, INK);
        auto pick = [&](Rect r, const std::string& t, bool on) {
          if (!on) return btn(r, clip(t, Font::SemiBold, 11, r.w - sc(6)));
          ui_.rect(r, NAVY);
          ui_.text(vec2(r.x + r.w / 2, r.y + sc(4)), clip(t, Font::Bold, 11, r.w - sc(6)), Font::Bold, 11, WHITE, Align::Center);
          return false;
        };
        const float cw = (rw - lab) / 2;
        for (size_t c = 0; c < caps.size(); c++) {
          const bool have = st->fib.model == caps[c]->model && st->fib.to == fibTo_;
          if (pick(Rect{rx + lab + cw * float(c % 2), y, cw - sc(3), sc(22)}, caps[c]->name + (have ? " – jest" : ""), caps[c] == cap)) fibCap_ = caps[c]->model;
          if (c % 2 || c + 1 == caps.size()) y += sc(25);
        }
        const bool swap = !st->fib.model.empty() && st->fib.to == fibTo_;
        if (!swap) {
          y += sc(3);
          ui_.text(vec2(rx, y + sc(4)), "Jak", Font::SemiBold, 12, INK);
          const char* MT[3] = {"Na słupach", "W ziemi", "Mieszana"};
          const float mw = (rw - lab) / 3;
          for (int m = 0; m < 3; m++)
            if (pick(Rect{rx + lab + mw * float(m), y, mw - sc(3), sc(22)}, MT[m], fibMethod_ == m)) fibMethod_ = m;
          y += sc(29);
        }
        const std::string key = st->id + ":" + fibTo_ + ":" + std::to_string(fibMethod_) + ":" + std::to_string(map_.roads.size()) + ":" + std::to_string(sites_.size()) + ":" + mapId_ +
                                ":" + st->fib.to + std::to_string(st->fibNew.path.size());
        if (key != fibPlanKey_) fibPlan_ = planFiber(idx, fibTo_, fibMethod_), fibPlanKey_ = key;
        const FibPlan& P = fibPlan_;
        const auto& path = !st->fibNew.path.empty() ? st->fibNew.path : swap ? st->fib.path : P.path;
        // mapka: wycinek z trasą – zielone na słupach, pomarańczowe w ziemi, niebieskie w rurze
        const float mh = std::min(sc(150), body.y + body.h - y - sc(150));
        if (path.size() > 1 && mh > sc(60)) {
          vec2 lo(1e9f), hi(-1e9f);
          for (auto& p : path) lo = glm::min(lo, vec2(p.p.x, p.p.z)), hi = glm::max(hi, vec2(p.p.x, p.p.z));
          const Rect mr{rx, y, rw * 0.46f, mh}, im = mr.inset(2);
          const float span = std::max({hi.x - lo.x, (hi.y - lo.y) * im.w / im.h, 300.f}) * 1.22f, sz = span * im.h / im.w;
          const vec2 c = (lo + hi) * 0.5f, o(c.x - span / 2, c.y - sz / 2);
          bevel(mr, false);
          const float S = map_.size;
          ui_.image(im, minimapTex_, vec4(1), vec4((o.x + S / 2) / S, (o.y + S / 2) / S, (o.x + span + S / 2) / S, (o.y + sz + S / 2) / S));
          auto m2 = [&](vec2 p) { return vec2(im.x + (p.x - o.x) / span * im.w, im.y + (p.y - o.y) / sz * im.h); };
          for (size_t i = 0; i + 1 < path.size(); i++) {
            const bool a1 = path[i].k == 1 || path[i].k == 2, b1 = path[i + 1].k == 1 || path[i + 1].k == 2;
            const vec4 col = a1 && b1 ? vec4(0.35f, 1.f, 0.45f, 1) : path[i].k == 3 && path[i + 1].k == 3 ? vec4(0.1f, 0.3f, 0.9f, 1) : vec4(0.95f, 0.45f, 0.05f, 1);
            const vec2 a = m2(vec2(path[i].p.x, path[i].p.z)), b2 = m2(vec2(path[i + 1].p.x, path[i + 1].p.z));
            const int n = std::max(1, int(glm::length(b2 - a) / 2.f));
            for (int k = 0; k <= n; k++) {
              const vec2 q = glm::mix(a, b2, float(k) / float(n));
              ui_.rect(Rect{q.x - sc(1.5f), q.y - sc(1.5f), sc(3), sc(3)}, col, sc(1.5f));
            }
          }
          for (size_t e : {size_t(0), path.size() - 1}) {
            const vec2 q = m2(vec2(path[e].p.x, path[e].p.z));
            ui_.rect(Rect{q.x - sc(4), q.y - sc(4), sc(8), sc(8)}, e ? vec4(0.9f, 0.1f, 0.1f, 1) : NAVY, sc(4), 1.5f, WHITE);
          }
        }
        const float tx = rx + rw * 0.46f + sc(10), tw = rx + rw - tx;
        float ty = y;
        auto line = [&](const std::string& t, vec4 c, Font f = Font::Medium) {
          for (auto& l : wrapText(ui_, t, f, 12, tw)) {
            ui_.text(vec2(tx, ty), l, f, 12, c);
            ty += sc(16);
          }
        };
        auto km = [&](float m) {
          std::snprintf(b, sizeof(b), m < 1000 ? "%.0f m" : "%.2f km", m < 1000 ? m : m / 1000.f);
          for (char* q = b; *q; q++) if (*q == '.') *q = ',';
          return std::string(b);
        };
        const int cost = (swap ? 0 : P.cost) + (cap ? cap->price : 0);
        if (!st->fibNew.path.empty()) line("Światłowód do tej stacji jest już układany – postęp niżej.", NAVY, Font::SemiBold);
        else if (swap) {
          const LinkDef* cur = fiberFind(st->fib.model);
          line("Kabel z: " + siteName(st->fib.to) + " już działa (" + (cur ? cur->name : "") + ").", INK, Font::SemiBold);
          line("Szybszy pakiet to tylko nowe wkładki i karty na obu końcach – bez kopania.", INK);
        } else if (P.ok) {
          line("Trasa " + km(P.air + P.ground + P.duct), INK, Font::Bold);
          if (P.air > 1) line("na słupach " + km(P.air) + " (" + std::to_string(P.oldPoles) + " istniejących, " + std::to_string(P.newPoles) + " nowych)", vec4(0.05f, 0.42f, 0.1f, 1));
          if (P.ground > 1) line("w ziemi " + km(P.ground), vec4(0.75f, 0.33f, 0.02f, 1));
          if (P.duct > 1) line("w rurze (most, ściana) " + km(P.duct), vec4(0.1f, 0.3f, 0.8f, 1));
          float sp = 0;
          int cn = 0;
          for (int w = 0; w < int(staff_.size()) && cn < 4; w++)
            if (!workerBusy(w)) sp += 0.8f + 0.2f * float(staff_[size_t(w)].level), cn++;
          if (cn > 1) sp *= 0.8f;
          if (cn > 1) line("ok. " + std::to_string(std::max(1, int(std::ceil((P.hours + 4.f) / sp / 10.f)))) + " dni roboczych (" + std::to_string(cn) + " monterów)", INK);
          else line("Potrzeba co najmniej 2 wolnych monterów.", vec4(0.7f, 0.1f, 0.1f, 1), Font::SemiBold);
          line("Utrzymanie: " + fmtMoney(P.fee) + "/mies.", INK);
        }
        if (cap) line("Osprzęt: " + cap->desc, DIM, Font::Regular);
        y = std::max(ty, y + std::max(mh, 0.f)) + sc(8);
        ui_.text(vec2(rx, y + sc(6)), "Koszt: " + fmtMoney(cost), Font::Bold, 13, money_ >= cost ? INK : vec4(0.7f, 0.1f, 0.1f, 1));
        const bool can = cap && st->fibNew.path.empty() && money_ >= cost && freeW >= (swap ? 1 : 2) && (swap ? st->fib.model != cap->model : P.ok);
        if (btn(Rect{rx + rw - sc(230), y, sc(230), sc(28)}, swap ? "Wymień wkładki" : "Zleć ułożenie światłowodu", can)) {
          std::string why;
          if (!orderFiber(idx, fibTo_, fibCap_, fibMethod_, &why)) toast(why);
          else toast("Monterzy jadą układać światłowód: " + siteName(sid));
        }
        y += sc(40);
      }
    } else if (kadryMode_ == 1) {
      // tabela: sektory × warstwy (pasma); zielone = już nadaje / wisi, kliknięcie = monterzy kupią i powieszą
      auto opts2 = layerOptions();
      ui_.text(vec2(rx, y), "Zaznacz, jakie pasma mają nadawać sektory – monterzy dobiorą i kupią RRU i anteny", Font::SemiBold, 11, DIM);
      y += sc(18);
      float c0 = sc(58), cw = opts2.empty() ? rw : (rw - c0) / float(opts2.size()), rh = sc(21);
      for (size_t o = 0; o < opts2.size(); o++) {   // nagłówek: kliknięcie zaznacza pasmo we wszystkich sektorach
        Rect h{rx + c0 + cw * float(o), y, cw - sc(2), sc(22)};
        std::string lab = opts2[o].label;   // dużo pasm = wąskie kolumny: skrót, który dalej odróżnia pasma
        if (ui_.measure(lab, Font::SemiBold, 11).x > h.w - sc(4)) {
          if (lab.rfind("GSM+LTE", 0) == 0) lab = "G+L 900";
          else if (lab.rfind("LTE 2600 ", 0) == 0) lab = lab.substr(4);
        }
        if (btn(h, clip(lab, Font::SemiBold, 11, h.w - sc(4)))) {
          bool all = true;
          for (int k = 0; k < nsec; k++) all &= buyLayers_.count({k, opts2[o].key}) > 0 || sectorHasLayer(idx, k, opts2[o].key);
          for (int k = 0; k < nsec; k++)
            if (all) buyLayers_.erase({k, opts2[o].key});
            else if (!sectorHasLayer(idx, k, opts2[o].key) && licences_.count(opts2[o].licence)) buyLayers_.insert({k, opts2[o].key});
        }
      }
      y += sc(24);
      // model radia dla każdego pasma (marka): kliknięcie przełącza – najtańszy, potem kolejne modele z hurtowni
      ui_.text(vec2(rx + sc(4), y + sc(3)), "Radio", Font::SemiBold, 11, DIM);
      for (size_t o = 0; o < opts2.size(); o++) {
        std::vector<const CatalogItem*> ms;
        for (auto& c : catalog())
          if (c.category == "rru" && itemAvailable(c) && itemLayers(c) == opts2[o].key) ms.push_back(&c);
        std::string cur = buyModel_.count(opts2[o].key) ? buyModel_[opts2[o].key] : "";
        int ci = -1;
        for (size_t q = 0; q < ms.size(); q++)
          if (ms[q]->model == cur) ci = int(q);
        if (ci < 0) cur.clear();
        Rect h{rx + c0 + cw * float(o), y, cw - sc(2), sc(20)};
        std::string lbl = ci < 0 ? "najtańszy" : ms[size_t(ci)]->name;
        if (btn(h, clip(lbl, Font::SemiBold, 10, h.w - sc(6)))) buyModel_[opts2[o].key] = ci + 1 < int(ms.size()) ? ms[size_t(ci + 1)]->model : "";
        if (ui_.hovered(h)) {
          const CatalogItem* c = ci < 0 ? catalogFind(opts2[o].model) : ms[size_t(ci)];
          if (c) {
            std::snprintf(b, sizeof(b), "%s · %s · %.0f W · %d %s", c->name.c_str(), fmtMoney(itemPrice(*c)).c_str(), c->powerW, c->trx, c->tech == "GSM" ? "TRX" : "nośne");
            ui_.text(vec2(rx, y - sc(42)), b, Font::SemiBold, 11, NAVY);
          }
        }
      }
      y += sc(22);
      for (int k = 0; k < nsec; k++) {
        ui_.text(vec2(rx + sc(4), y + sc(3)), std::string("Sektor ") + "ABCDEFGHI"[k], Font::SemiBold, 11, INK);
        for (size_t o = 0; o < opts2.size(); o++) {
          Rect c{rx + c0 + cw * float(o), y, cw - sc(2), rh - sc(2)};
          const LayerOpt& L = opts2[o];
          if (sectorHasLayer(idx, k, L.key)) {
            ui_.rect(c, vec4(0.75f, 0.9f, 0.75f, 1));
            ui_.text(vec2(c.x + c.w / 2, c.y + sc(2)), "jest", Font::SemiBold, 11, vec4(0, 0.4f, 0.1f, 1), Align::Center);
          } else if (!licences_.count(L.licence)) {
            ui_.rect(c, vec4(0.85f, 0.85f, 0.85f, 1));
            ui_.text(vec2(c.x + c.w / 2, c.y + sc(2)), "brak licencji", Font::Medium, 10, DIM, Align::Center);
          } else {
            bool on = buyLayers_.count({k, L.key}) > 0;
            if (on) ui_.rect(c.inset(-1), NAVY);
            if (btn(c, on ? "[x] kup" : "[ ]")) {
              if (on) buyLayers_.erase({k, L.key});
              else buyLayers_.insert({k, L.key});
            }
          }
        }
        y += rh;
      }
      y += sc(4);
      {   // antena (gdy trzeba dokupić): dobór automatyczny albo wybrany model
        std::vector<const CatalogItem*> as;
        for (auto& c : catalog())
          if (c.category == "antenna" && itemAvailable(c)) as.push_back(&c);
        int ai = -1;
        for (size_t q = 0; q < as.size(); q++)
          if (as[q]->model == buyAnt_) ai = int(q);
        std::string lbl = ai < 0 ? "Anteny: dobór automatyczny (najwięcej zaznaczonych pasm, najtaniej)"
                                 : "Anteny: " + as[size_t(ai)]->name + " · " + fmtMoney(itemPrice(*as[size_t(ai)]));
        if (btn(Rect{rx, y, rw, sc(22)}, clip(lbl, Font::SemiBold, 11, rw - sc(10)))) buyAnt_ = ai + 1 < int(as.size()) ? as[size_t(ai + 1)]->model : "";
        y += sc(26);
      }
      if (idx >= 0 && btn(Rect{rx, y, rw, sc(22)}, std::string(buyCab_ ? "[x] " : "[ ] ") + "Dokupią wyposażenie szafy (brakujące urządzenia, kolejne BBU i prostowniki)"))
        buyCab_ = !buyCab_;
      if (idx >= 0) y += sc(28);
      BuyPlan P = planPurchase(idx);
      std::map<std::string, int> cnt;
      for (auto& [m, sct] : P.buy)
        if (const CatalogItem* c = catalogFind(m)) cnt[c->name]++;
      std::string lst;
      for (auto& [n, c] : cnt) lst += (lst.empty() ? "" : ", ") + (c > 1 ? std::to_string(c) + " × " : "") + n;
      std::string info = P.buy.empty() ? "Nic do kupienia – zaznacz pasma w tabeli." : "Kupią: " + lst + ".";
      for (auto& n : P.notes) info += " " + n + ".";
      int lines = 0;
      for (auto& l : wrapText(ui_, info, Font::Regular, 11, rw - sc(6))) {
        if (++lines > 4) break;
        ui_.text(vec2(rx + sc(2), y), l, Font::Regular, 11, INK);
        y += sc(15);
      }
      y += sc(6);
      std::snprintf(b, sizeof(b), "Sprzęt: %s · wolni monterzy: %d", fmtMoney(P.cost).c_str(), freeW);
      ui_.text(vec2(rx, y + sc(6)), b, Font::SemiBold, 12, money_ >= P.cost ? INK : vec4(0.7f, 0.1f, 0.1f, 1));
      if (btn(Rect{rx + rw - sc(230), y, sc(230), sc(28)}, "Kup sprzęt i wyślij monterów", freeW > 0 && !P.buy.empty() && money_ >= P.cost)) {
        std::string why;
        if (!orderStaffBuy(idx, &why)) toast(why);
        else toast("Monterzy kupują sprzęt: " + siteName(sid));
      }
      y += sc(40);
    } else {
    std::vector<std::pair<std::string, bool>> items;   // urządzenie, z bazy
    for (auto& id : yardItems(idx)) items.push_back({id, false});
    if (idx >= 0)
      for (auto& id : yardItems(-1)) items.push_back({id, true});
    ui_.text(vec2(rx, y), "Sprzęt do zamontowania (plac stacji" + std::string(idx >= 0 ? " i baza)" : ")"), Font::SemiBold, 12, DIM);
    y += sc(20);
    if (items.empty()) {
      for (auto& l : wrapText(ui_, "Brak sprzętu. Kup anteny, RRU i urządzenia szafy w Hurtowni z dostawą na tę stację (albo do bazy – monterzy zabiorą je autem).",
                              Font::Regular, 12, rw - sc(10))) {
        ui_.text(vec2(rx + sc(4), y), l, Font::Regular, 12, DIM);
        y += sc(16);
      }
    }
    int shown = 0;
    for (auto& [id, fromBase] : items) {
      if (y + sc(28) > body.y + body.h - sc(170)) {
        ui_.text(vec2(rx + sc(4), y), "… i " + std::to_string(items.size() - size_t(shown)) + " więcej", Font::Medium, 12, DIM);
        y += sc(18);
        break;
      }
      const DeviceDef* d = deviceDef(id);
      if (!d) continue;
      bool tower = d->category == "antenna" || d->category == "rru";
      Rect row{rx, y, rw, sc(26)};
      ui_.rect(row, vec4(1, 1, 1, 0.75f));
      ui_.icon(Rect{row.x + sc(4), row.y + sc(4), sc(18), sc(18)}, d->category == "antenna" ? Icon::Antenna : tower ? Icon::RadioTower : Icon::Server, NAVY);
      std::string nm = d->name + (fromBase ? " (baza)" : "");
      if (idx < 0 && !tower) nm += " – szafę w bazie wyposażasz sam";
      ui_.text(vec2(row.x + sc(26), row.y + sc(5)), clip(nm, Font::Medium, 12, row.w - sc(150)), Font::Medium, 12, INK);
      if (tower) {
        auto it = jobSector_.find(id);
        int sct = it != jobSector_.end() ? it->second : -1;
        if (sct >= nsec) sct = -1;
        std::string lbl = sct < 0 ? "sektor: auto" : std::string("sektor ") + "ABCDEFGHI"[sct];
        if (btn(Rect{row.x + row.w - sc(116), row.y + sc(2), sc(112), sc(22)}, lbl)) jobSector_[id] = sct + 1 >= nsec ? -1 : sct + 1;
      } else {
        ui_.text(vec2(row.x + row.w - sc(8), row.y + sc(5)), "szafa", Font::Medium, 12, DIM, Align::Right);
      }
      y += sc(28);
      shown++;
    }
    y += sc(4);
    if (btn(Rect{rx, y, rw, sc(24)}, std::string(jobWire_ ? "[x] " : "[ ] ") + "Podłączą kable: CPRI i −48 V do RRU, jumpery do anten, szafa")) jobWire_ = !jobWire_;
    y += sc(32);
    std::snprintf(b, sizeof(b), "Wolni monterzy: %d (pojedzie do 4)", freeW);
    ui_.text(vec2(rx, y + sc(6)), b, Font::SemiBold, 12, freeW > 0 ? INK : DIM);
    if (btn(Rect{rx + rw - sc(190), y, sc(190), sc(28)}, "Wyślij monterów", freeW > 0)) {
      std::string why;
      if (!orderStaffJob(idx, &why)) toast(why);
      else toast("Monterzy jadą: " + siteName(sid));
    }
    y += sc(40);
    }
    ui_.text(vec2(rx, y), "Zlecenia w toku", Font::Bold, 14, INK);
    y += sc(22);
    if (jobs_.empty()) ui_.text(vec2(rx + sc(4), y), "Brak.", Font::Medium, 12, DIM);
    for (auto& jb : jobs_) {
      Rect box{rx, y, rw, sc(40)};
      if (box.y + box.h > body.y + body.h) break;
      bevel(box, false);
      ui_.rect(box.inset(2), WHITE);
      ui_.text(vec2(box.x + sc(8), box.y + sc(4)), clip(siteName(jb.site), Font::Bold, 12, box.w - sc(16)), Font::Bold, 12, INK);
      std::string stt;
      float frac = 0;
      if (jb.state == 0) stt = "dojazd – na miejscu " + dstr(jb.arrive);
      else {
        float tot = 0, done = jb.work;
        for (size_t k = 0; k < jb.steps.size(); k++) {
          tot += jb.steps[k].hours;
          if (k < jb.step) done += jb.steps[k].hours;
        }
        frac = tot > 0 ? std::clamp(done / tot, 0.f, 1.f) : 1.f;
        const JobStep* cs = jb.step < jb.steps.size() ? &jb.steps[jb.step] : nullptr;
        const DeviceDef* cd = cs ? deviceDef(cs->dev) : nullptr;
        stt = std::string("praca ") + std::to_string(int(frac * 100)) + "% · " +
              (!cs ? "kończą" : cs->kind == 4 ? "układają światłowód" : cs->kind == 5 ? "spawanie włókien i szafa" : cs->kind == 6 ? "wymiana wkładek" : cs->kind == 7 ? "kabel na słupach i spawanie muf" : cs->kind == 8 ? "przyłącza do domów" : cs->kind == 9 ? "antena na wieży" : cs->kind == 10 ? "maszt i antena na firmie" : cs->kind == 11 ? "ustawianie na sygnał" : cs->kind == 3 ? "kable" : cd ? (cs->kind == 0 ? "szafa: " : "na wieży: ") + cd->name : "montaż");
      }
      ui_.text(vec2(box.x + sc(8), box.y + sc(21)), clip(stt, Font::Medium, 11, box.w - sc(120)), Font::Medium, 11, DIM);
      Rect bar{box.x + box.w - sc(108), box.y + sc(24), sc(100), sc(8)};
      ui_.rect(bar, vec4(0.8f, 0.8f, 0.8f, 1));
      ui_.rect(Rect{bar.x, bar.y, bar.w * frac, bar.h}, vec4(0.1f, 0.55f, 0.2f, 1));
      y += box.h + sc(4);
    }
  }
}
