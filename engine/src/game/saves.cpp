// Zapisy gry: każda sieć ma własny plik w ~/.config/operator (save.json, save_2.json, …). Nowa gra zawsze zakłada nowy
// plik, autozapis pisze do pliku bieżącej gry. Usunięte zapisy trafiają do podfolderu „usuniete”.
// Zmiana sieci w trakcie gry: zapis bieżącej i czyste, ponowne uruchomienie programu (kolizje, tereny i auta poprzedniego
// świata nie mają prawa zostać w pamięci).

#include "core/core.h"
#include "game/game.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <json.hpp>

namespace fs = std::filesystem;
using json = nlohmann::json;

std::string Game::saveDir() {
  return core::userDir();
}

std::vector<std::string> Game::saveFiles() {
  std::vector<std::pair<fs::file_time_type, std::string>> v;
  std::error_code ec;
  for (auto& e : fs::directory_iterator(saveDir(), ec)) {
    std::string n = e.path().filename().string();
    if (e.is_regular_file(ec) && n.rfind("save", 0) == 0 && e.path().extension() == ".json") v.push_back({e.last_write_time(ec), n});
  }
  std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first > b.first; });
  std::vector<std::string> out;
  for (auto& p : v) out.push_back(p.second);
  return out;
}

std::string Game::freeSaveFile() {
  if (!fs::exists(saveDir() + "/save.json")) return "save.json";
  for (int n = 2;; n++) {
    std::string f = "save_" + std::to_string(n) + ".json";
    if (!fs::exists(saveDir() + "/" + f)) return f;
  }
}

void Game::refreshSaves() {
  saves_.clear();
  for (auto& f : saveFiles()) {
    SaveInfo i;
    i.file = f;
    std::error_code ec;
    auto t = fs::last_write_time(saveDir() + "/" + f, ec);
    i.when = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now() +   // zegar plików ma w Windows inny początek
                                                std::chrono::duration_cast<std::chrono::system_clock::duration>(t - fs::file_time_type::clock::now()));
    std::string txt;
    if (core::readFile(saveDir() + "/" + f, txt)) try {
        json j = json::parse(txt);
        json op = j.value("operator", json::object());
        i.name = op.value("name", std::string("Twój operator"));
        i.era = op.value("era", 0);
        i.solo = op.value("solo", false);
        i.map = j.value("map", std::string("map01"));
        i.minutes = j.at("clock").value("minutes", 0.0);
        i.money = j.value("money", 0.0);
        i.clients = int(j.value("eco", json::object()).value("clients", 0.f));
        i.ok = true;
      } catch (...) {
      }
    saves_.push_back(i);
  }
}

void Game::openSaves() {
  refreshSaves();
  saveScroll_ = 0;
  saveDel_.clear();
  overlay_ = Overlay::Saves;
}

bool Game::relaunchWith(std::vector<std::string> args) {
  if (started_ && state_ != State::Intro && !saveGame(true)) {   // bieżącej gry nie wolno zgubić
    toast("Nie udało się zapisać bieżącej gry – przerywam");
    return false;
  }
  relaunch_ = std::move(args);
  quit_ = true;
  return true;
}

void Game::playSave(const std::string& file) {
  if (started_ || saveMap(file) != mapId_) {   // inna mapa: świat wczytuje się od nowa
    relaunchWith({"--slot", file});
    return;
  }
  saveFile_ = file;
  overlay_ = Overlay::None;
  loadGame();
}

void Game::playNew(int era, const std::string& name, const std::string& map, bool noRivals) {
  if (started_ || map != mapId_) {
    std::vector<std::string> a{"--new-era", std::to_string(era), "--new-name", name, "--map", map};
    if (noRivals) a.push_back("--no-rivals");
    relaunchWith(a);
    return;
  }
  newEra_ = era;
  noRivals_ = noRivals;
  opName_ = name.empty() ? "Twój operator" : name;
  saveFile_ = freeSaveFile();
  overlay_ = Overlay::None;
  startGame();
}

void Game::drawSaves() {
  vec2 S = ui_.size;
  ui_.rect(Rect{0, 0, S.x, S.y}, vec4(0.01f, 0.015f, 0.02f, 0.55f));
  float w = ui_.s(900), h = std::min(ui_.s(640), S.y - ui_.s(40));
  Rect p{S.x / 2 - w / 2, S.y / 2 - h / 2, w, h};
  ui_.glass(p, ui_.s(18), vec4(0.06f, 0.08f, 0.11f, 0.86f), vec4(0.03f, 0.04f, 0.06f, 0.92f));
  ui_.icon(Rect{p.x + ui_.s(28), p.y + ui_.s(28), ui_.s(22), ui_.s(22)}, Icon::FolderOpen, theme::accent);
  ui_.text(vec2(p.x + ui_.s(62), p.y + ui_.s(25)), "Zapisane gry", Font::Bold, 24, theme::text);
  if (ui_.iconButton("sv_close", Rect{p.x + w - ui_.s(56), p.y + ui_.s(20), ui_.s(36), ui_.s(36)}, Icon::X, false, "Zamknij (Esc)")) {
    overlay_ = Overlay::None;
    return;
  }
  float x = p.x + ui_.s(28), y = p.y + ui_.s(78), rw = w - ui_.s(56), rh = ui_.s(72), gap = ui_.s(8);
  int fit = std::max(1, int((p.y + h - ui_.s(56) - y) / (rh + gap)));
  int maxScroll = std::max(0, int(saves_.size()) - fit);
  if (win_.scroll() != 0) saveScroll_ -= win_.scroll() > 0 ? 1 : -1;
  saveScroll_ = std::clamp(saveScroll_, 0, maxScroll);
  if (saves_.empty()) ui_.text(vec2(x, y), "Nie masz jeszcze żadnych zapisów.", Font::Medium, 15, theme::textDim);
  static const char* ERA[3] = {"start GSM", "start UMTS", "start LTE"};
  for (int i = saveScroll_; i < std::min(int(saves_.size()), saveScroll_ + fit); i++) {
    const SaveInfo& s = saves_[size_t(i)];
    const bool cur = started_ && s.file == saveFile_;
    Rect r{x, y, rw, rh};
    ui_.rect(r, vec4(1, 1, 1, ui_.hovered(r) ? 0.09f : 0.05f), ui_.s(10), 1, cur ? theme::accent : vec4(1, 1, 1, 0.12f));
    char when[32], b[260];
    std::tm lt = *std::localtime(&s.when);
    std::strftime(when, sizeof(when), "%d.%m.%Y %H:%M", &lt);
    ui_.text(vec2(r.x + ui_.s(18), r.y + ui_.s(13)), s.ok ? s.name + (cur ? "  (ta gra)" : "") : "Uszkodzony zapis", Font::Bold, 17, s.ok ? theme::text : theme::textFaint);
    if (s.ok) {
      GameDate d = gameDate(s.minutes);
      std::string m = std::to_string(std::llabs(std::llround(s.money)));
      for (int k = int(m.size()) - 3; k > 0; k -= 3) m.insert(size_t(k), " ");
      std::snprintf(b, sizeof(b), "%02d.%02d.%d  ·  %s%s zł  ·  %d klientów  ·  %s%s  ·  %s  ·  zapisano %s", d.day, d.month, d.year, s.money < 0 ? "−" : "", m.c_str(), s.clients,
                    ERA[std::clamp(s.era, 0, 2)], s.solo ? ", bez konkurencji" : "", mapTitle(s.map).c_str(), when);
    } else std::snprintf(b, sizeof(b), "%s  ·  zapisano %s", s.file.c_str(), when);
    ui_.text(vec2(r.x + ui_.s(18), r.y + ui_.s(41)), b, Font::Medium, 13, theme::textDim);
    float bh = ui_.s(38), by = r.y + (rh - bh) / 2, bx = r.x + rw - ui_.s(14);
    const bool ask = saveDel_ == s.file;
    if (!cur) {   // trwającej gry nie da się usunąć
      float dw = ui_.s(ask ? 130 : 44);
      bx -= dw;
      if (ask) {
        if (ui_.button("sv_del2" + s.file, Rect{bx, by, dw, bh}, "Usunąć?", Icon::X)) {
          std::error_code ec;
          fs::create_directories(saveDir() + "/usuniete", ec);
          std::string to = saveDir() + "/usuniete/" + std::to_string(std::time(nullptr)) + "_" + s.file;
          fs::rename(saveDir() + "/" + s.file, to, ec);
          toast(ec ? "Nie udało się usunąć zapisu" : "Zapis usunięty (kopia w folderze „usuniete”)");
          saveDel_.clear();
          refreshSaves();
          return;
        }
      } else if (ui_.iconButton("sv_del" + s.file, Rect{bx, by, dw, bh}, Icon::X, false, "Usuń zapis")) saveDel_ = s.file;
      bx -= ui_.s(8);
    }
    float lw = ui_.s(130);
    bx -= lw;
    if (cur) {
      if (ui_.button("sv_load" + s.file, Rect{bx, by, lw, bh}, "Graj dalej", Icon::Play, true)) {
        overlay_ = Overlay::None;
        startGame();
        return;
      }
    } else if (ui_.button("sv_load" + s.file, Rect{bx, by, lw, bh}, "Wczytaj", Icon::FolderOpen, i == 0 && !started_, s.ok)) {
      playSave(s.file);
      return;
    }
    y += rh + gap;
  }
  std::string foot = "Gra zapisuje się sama co minutę. Każda nowa sieć ma własny zapis.";
  if (maxScroll > 0) foot += "  Kółko myszy: przewijanie (" + std::to_string(saveScroll_ + 1) + "–" + std::to_string(std::min(int(saves_.size()), saveScroll_ + fit)) + " z " + std::to_string(saves_.size()) + ").";
  ui_.text(vec2(x, p.y + h - ui_.s(36)), foot, Font::Regular, 12, theme::textFaint);
}
