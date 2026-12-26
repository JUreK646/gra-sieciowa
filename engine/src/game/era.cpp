// Nowa gra: wybór ery startu (GSM 2000, UMTS 2006, LTE 2013) i nazwy operatora.
// Era ustawia datę, kapitał, posiadane rezerwacje częstotliwości, pakiet łącza głównego i sprzęt startowy w garażu
// (anteny i RRU z tej epoki). Przetargi, które już się odbyły, są zamknięte (bez zaległej poczty), wiadomości z przeszłości
// trafiają do archiwum jako przeczytane, a wieże konkurencji i domy w miejscowościach stoją już tak, jak w tym roku.

#include "game/game.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>

namespace {
struct EraDef {
  const char* name;
  const char* when;
  int y, m, d;
  double money;
  std::set<int> lic;
  const char* core;
  const char* ant;
  const char* rru;
  const char* tech;
  const char* desc;
};
const EraDef ERAS[3] = {
    {"GSM", "marzec 2000", 2000, 3, 1, 1000000, {900}, "e1", "k742215", "metrosite900", "GSM 900",
     "Start od zera: rezerwacja GSM 900, 1 mln zł, E1 do sieci NordaNet. Przetargi na 1800 MHz i UMTS dopiero przed Tobą."},
    {"UMTS", "styczeń 2006", 2006, 1, 2, 2500000, {900, 1800, 2100}, "e1x4", "k742215", "rbs3418_2100", "UMTS 2100",
     "Nowy gracz 3G: rezerwacje GSM 900, DCS 1800 i UMTS 2100, 2,5 mln zł, 4 × E1. W garażu radia Ericsson RBS 3418 (UMTS 2100)."},
    {"LTE", "styczeń 2013", 2013, 1, 7, 4000000, {900, 1800, 2100, 9021}, "eth100", "k80010665", "hw3971_1800", "LTE 1800",
     "Era smartfonów: rezerwacje 900, 1800, 2100 i UMTS 900, 4 mln zł, Ethernet 100 Mbit/s. W garażu Huawei RRU3971 (LTE 1800). "
     "Przetarg na LTE 2600 TDD pod koniec roku, aukcje LTE 800 / 2600 w 2015 r."},
};
std::string utf8(char32_t c) {
  std::string o;
  if (c < 0x80) o += char(c);
  else if (c < 0x800) o += char(0xC0 | (c >> 6)), o += char(0x80 | (c & 0x3F));
  else if (c < 0x10000) o += char(0xE0 | (c >> 12)), o += char(0x80 | ((c >> 6) & 0x3F)), o += char(0x80 | (c & 0x3F));
  else o += char(0xF0 | (c >> 18)), o += char(0x80 | ((c >> 12) & 0x3F)), o += char(0x80 | ((c >> 6) & 0x3F)), o += char(0x80 | (c & 0x3F));
  return o;
}
std::vector<std::string> wrapE(UI& ui, const std::string& text, Font f, float px, float width) {
  std::vector<std::string> lines;
  std::string cur, word;
  auto flush = [&]() {
    if (word.empty()) return;
    std::string t = cur.empty() ? word : cur + " " + word;
    if (!cur.empty() && ui.measure(t, f, px).x > width) {
      lines.push_back(cur);
      cur = word;
    } else cur = t;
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
size_t u8len(const std::string& s) {
  size_t n = 0;
  for (unsigned char c : s) n += (c & 0xC0) != 0x80;
  return n;
}
}  // namespace

std::string Game::eraTech() const { return ERAS[std::clamp(era_, 0, 2)].tech; }

void Game::setDeviceModel(const std::string& idRef, const std::string& model) {
  const std::string id = idRef;   // kopia – wywołujący często podaje d.id, które zaraz nadpisujemy
  const CatalogItem* c = catalogFind(model);
  if (!c) return;
  auto& S = map_.base.station;
  auto it = S.models.find(c->proto);
  if (it == S.models.end()) return;
  for (auto& d : S.devices)
    if (d.id == id) {
      if (d.model == model) return;   // już ten model (sprzęt z mapy)
      int units = d.units;
      d = it->second;
      d.id = id;
      d.units = units;
      d.model = c->model;
      d.name = c->name;
      d.category = c->category;
      d.box = c->box;
      d.proto = c->proto;
    }
}

void Game::applyEra(int era) {
  era_ = std::clamp(era, 0, 2);
  const EraDef& E = ERAS[era_];
  if (era_ > 0) clock_.minutes = minutesOf(E.y, E.m, E.d, 8);
  money_ = E.money;
  licences_ = E.lic;
  spectrum_.clear();
  split900_ = split900New_ = {};
  split900At_ = -1;
  split900Edit_ = false;
  corePlan_ = E.core;
  linkWarned_.clear();
  coreNext_.clear();
  coreSwitchAt_ = -1;
  // sprzęt startowy w garażu: trzy anteny i trzy radia z tej epoki
  for (auto& d : map_.base.station.devices) {
    if (d.category == "antenna") setDeviceModel(d.id, E.ant);
    else if (d.category == "rru") setDeviceModel(d.id, E.rru);
  }
  // przetargi, które już się odbyły: zamknięte (pasmo mamy – nie dotyczy, inaczej dostał je ktoś inny), bez zaległej poczty
  const auto& defs = auctionDefs();
  auctions_.assign(defs.size(), Auction{});
  for (size_t i = 0; i < defs.size(); i++) {
    auctions_[i].id = defs[i].id;
    if (minutesOf(defs[i].dy, defs[i].dm, defs[i].dd, 12) <= clock_.minutes) auctions_[i].state = licences_.count(defs[i].band) ? 5 : noRivals_ ? 1 : 3;   // bez konkurencji pasmo dalej czeka
  }
  staffClock_ = -1;
  candMonth_ = -1;
  lastHour_ = lastDay_ = -1;
}

void Game::drawNewGame() {
  vec2 S = ui_.size;
  ui_.rect(Rect{0, 0, S.x, S.y}, vec4(0.01f, 0.015f, 0.02f, 0.55f));
  float w = ui_.s(960), h = std::min(ui_.s(716), S.y - ui_.s(16));
  Rect p{S.x / 2 - w / 2, S.y / 2 - h / 2, w, h};
  ui_.glass(p, ui_.s(18), vec4(0.06f, 0.08f, 0.11f, 0.86f), vec4(0.03f, 0.04f, 0.06f, 0.92f));
  ui_.icon(Rect{p.x + ui_.s(28), p.y + ui_.s(28), ui_.s(22), ui_.s(22)}, Icon::Play, theme::accent);
  ui_.text(vec2(p.x + ui_.s(62), p.y + ui_.s(25)), "Nowa gra", Font::Bold, 24, theme::text);
  if (ui_.iconButton("ng_close", Rect{p.x + w - ui_.s(56), p.y + ui_.s(20), ui_.s(36), ui_.s(36)}, Icon::X, false, "Wstecz")) {
    overlay_ = Overlay::None;
    return;
  }
  float x = p.x + ui_.s(32), y = p.y + ui_.s(74);
  // --- nazwa operatora (pole tekstowe: pisanie z klawiatury, Backspace)
  ui_.text(vec2(x, y), "Nazwa Twojej sieci", Font::SemiBold, 14, theme::text);
  y += ui_.s(24);
  for (char32_t c : win_.text())
    if (c >= 32 && c != 127 && u8len(newName_) < 24) newName_ += utf8(c);
  if (win_.pressed(GLFW_KEY_BACKSPACE) && !newName_.empty()) {
    size_t cut = newName_.size() - 1;
    while (cut > 0 && (uint8_t(newName_[cut]) & 0xC0) == 0x80) cut--;
    newName_.resize(cut);
  }
  Rect f{x, y, ui_.s(420), ui_.s(44)};
  ui_.rect(f, vec4(1, 1, 1, 0.08f), ui_.s(8), 1, theme::accent);
  caretT_ += 1.f / 60.f;
  std::string shown = newName_.empty() ? "np. Wilga GSM" : newName_;
  ui_.text(vec2(f.x + ui_.s(14), f.y + ui_.s(12)), shown, Font::SemiBold, 16, newName_.empty() ? theme::textFaint : theme::text);
  if (std::fmod(caretT_, 1.f) < 0.55f) {
    float cx = f.x + ui_.s(14) + (newName_.empty() ? 0.f : ui_.measure(newName_, Font::SemiBold, 16).x) + ui_.s(2);
    ui_.rect(Rect{cx, f.y + ui_.s(10), ui_.s(2), ui_.s(24)}, theme::accent);
  }
  {   // gra bez konkurencji
    const Rect c{f.x + f.w + ui_.s(16), f.y, p.x + w - ui_.s(32) - (f.x + f.w + ui_.s(16)), f.h};
    const bool hov = ui_.hovered(c);
    ui_.rect(c, newSolo_ ? vec4(1.0f, 0.72f, 0.25f, 0.16f) : vec4(1, 1, 1, hov ? 0.08f : 0.04f), ui_.s(8), 1, newSolo_ ? theme::accent : vec4(1, 1, 1, 0.14f));
    const Rect k{c.x + ui_.s(12), c.y + ui_.s(12), ui_.s(20), ui_.s(20)};
    ui_.rect(k, newSolo_ ? theme::accent : vec4(1, 1, 1, 0.08f), ui_.s(5), 1, newSolo_ ? theme::accent : vec4(1, 1, 1, 0.35f));
    if (newSolo_) ui_.rect(k.inset(ui_.s(6)), vec4(0.12f, 0.08f, 0.02f, 1), ui_.s(2));
    ui_.text(vec2(k.x + ui_.s(32), c.y + ui_.s(5)), "Graj bez konkurencji", Font::Bold, 14, newSolo_ ? theme::accent : theme::text);
    ui_.text(vec2(k.x + ui_.s(32), c.y + ui_.s(25)), "Jesteś jedyną siecią. Pasmo dostajesz za cenę wywoławczą.", Font::Regular, 11.5f, theme::textDim);
    if (hov && ui_.clicked) newSolo_ = !newSolo_;
  }
  y += ui_.s(58);
  // --- mapa
  ui_.text(vec2(x, y), "Mapa", Font::SemiBold, 14, theme::text);
  y += ui_.s(24);
  {
    mapList();
    const int n = std::max(1, int(mapList_.size()));
    float mw = (w - ui_.s(64) - ui_.s(12) * float(n - 1)) / float(n), mh = ui_.s(196);
    for (int i = 0; i < int(mapList_.size()); i++) {
      MapInfo& m = mapList_[size_t(i)];
      if (!m.preview) m.preview = gfx::loadTexture(core::asset("maps/" + m.id + "/preview.png"), gfx::TexKind::Linear, 512, false).id;
      Rect c{x + float(i) * (mw + ui_.s(12)), y, mw, mh};
      bool sel = newMap_ == m.id, hov = ui_.hovered(c);
      ui_.rect(c, sel ? vec4(1.0f, 0.72f, 0.25f, 0.16f) : vec4(1, 1, 1, hov ? 0.08f : 0.04f), ui_.s(12), sel ? 2.f : 1.f, sel ? theme::accent : vec4(1, 1, 1, 0.14f));
      float ph = ui_.s(84), iw = mw - ui_.s(16), cut = std::clamp(ph / iw, 0.1f, 1.f) * 0.5f;
      ui_.image(Rect{c.x + ui_.s(8), c.y + ui_.s(8), iw, ph}, m.preview, vec4(1), vec4(0, 0.5f - cut, 1, 0.5f + cut), ui_.s(8));
      ui_.text(vec2(c.x + ui_.s(12), c.y + ui_.s(98)), m.title, Font::Bold, 14, sel ? theme::accent : theme::text);
      char b[96];
      std::snprintf(b, sizeof(b), "%.0f × %.0f km · %d miejscowości", m.size / 1024.f, m.size / 1024.f, m.towns);
      ui_.text(vec2(c.x + ui_.s(12), c.y + ui_.s(117)), b, Font::SemiBold, 11, theme::textDim);
      float ty = c.y + ui_.s(134);
      for (auto& l : wrapE(ui_, m.desc, Font::Regular, 11, mw - ui_.s(24))) {
        if (ty > c.y + mh - ui_.s(14)) break;
        ui_.text(vec2(c.x + ui_.s(12), ty), l, Font::Regular, 11, theme::textDim);
        ty += ui_.s(14.5f);
      }
      if (hov && ui_.clicked) newMap_ = m.id;
    }
    y += mh + ui_.s(16);
  }
  // --- era startu
  ui_.text(vec2(x, y), "Od jakiej ery zaczynasz", Font::SemiBold, 14, theme::text);
  y += ui_.s(26);
  float cw = (w - ui_.s(64) - ui_.s(24)) / 3.f, ch = ui_.s(192);
  for (int e = 0; e < 3; e++) {
    const EraDef& E = ERAS[e];
    Rect c{x + float(e) * (cw + ui_.s(12)), y, cw, ch};
    bool sel = newEra_ == e, hov = ui_.hovered(c);
    ui_.rect(c, sel ? vec4(1.0f, 0.72f, 0.25f, 0.16f) : vec4(1, 1, 1, hov ? 0.08f : 0.04f), ui_.s(12), sel ? 2.f : 1.f,
             sel ? theme::accent : vec4(1, 1, 1, 0.14f));
    ui_.text(vec2(c.x + ui_.s(18), c.y + ui_.s(12)), E.name, Font::Display, 28, sel ? theme::accent : theme::text);
    ui_.text(vec2(c.x + ui_.s(18), c.y + ui_.s(52)), E.when, Font::SemiBold, 13, theme::textDim);
    float ty = c.y + ui_.s(76);
    for (auto& l : wrapE(ui_, E.desc, Font::Regular, 12, c.w - ui_.s(36))) {
      ui_.text(vec2(c.x + ui_.s(18), ty), l, Font::Regular, 12, theme::textDim);
      ty += ui_.s(16.5f);
    }
    if (hov && ui_.clicked) newEra_ = e;
  }
  y += ch + ui_.s(14);
  float bw = ui_.s(260);
  bool go = ui_.button("ng_start", Rect{p.x + w - ui_.s(32) - bw, y, bw, ui_.s(46)}, "Rozpocznij", Icon::Play, true) || win_.pressed(GLFW_KEY_ENTER);
  if (ui_.button("ng_back", Rect{p.x + w - ui_.s(44) - bw * 2, y, bw, ui_.s(46)}, "Wstecz", Icon::X)) overlay_ = Overlay::None;
  if (go) {
    std::string n = newName_;
    while (!n.empty() && n.back() == ' ') n.pop_back();
    while (!n.empty() && n.front() == ' ') n.erase(n.begin());
    playNew(newEra_, n, newMap_, newSolo_);
  }
}
