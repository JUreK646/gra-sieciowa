// Operator – gra o budowaniu własnej sieci. Punkt wejścia.
//
// Opcje (do testów):  --shot plik.png  --state menu|operator|walk  --frames N
//                      --pos X,Z  --view yaw,pitch,dist  --size WxH  --fullscreen

#include <cstdio>
#include <cstring>
#include <string>
#include "core/core.h"
#include "game/game.h"

#ifdef _WIN32   // laptopy z dwiema kartami: gra ma iść na tej szybszej
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

int main(int argc, char** argv) {
  core::startLog();
  AppOptions opt;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--shot") opt.shotPath = next();
    else if (a == "--state") opt.shotState = next();
    else if (a == "--frames") opt.shotFrames = std::stoi(next());
    else if (a == "--pos") {
      std::string v = next();
      std::sscanf(v.c_str(), "%f,%f", &opt.shotPos.x, &opt.shotPos.y);
      opt.hasShotPos = true;
    } else if (a == "--view") {
      std::string v = next();
      std::sscanf(v.c_str(), "%f,%f,%f", &opt.shotYaw, &opt.shotPitch, &opt.shotDist);
    } else if (a == "--size") {
      std::string v = next();
      std::sscanf(v.c_str(), "%dx%d", &opt.width, &opt.height);
    } else if (a == "--fullscreen") opt.fullscreen = true;
    else if (a == "--debug-base") opt.debugBase = true;
    else if (a == "--pitch") opt.walkPitch = std::stof(next());
    else if (a == "--tutorial") opt.tutorial = std::stoi(next());
    else if (a == "--debug-rack") opt.debugRack = std::stoi(next());
    else if (a == "--walk-test") opt.walkTest = true;
    else if (a == "--load") opt.loadSave = true;
    else if (a == "--slot") { opt.slot = next(); opt.loadSave = true; }
    else if (a == "--new-era") opt.newEra = std::stoi(next());
    else if (a == "--no-rivals") opt.noRivals = true;
    else if (a == "--new-name") opt.newName = next();
    else if (a == "--map") opt.map = next();
    else if (a == "--pc") opt.pcApp = std::stoi(next());
    else if (a == "--invan") opt.inVanTest = true;
    else if (a == "--courier") opt.courierTest = std::stoi(next());
    else if (a == "--clock") opt.clockMinutes = std::stod(next());
    else if (a == "--weather") {
      std::string v = next();
      std::sscanf(v.c_str(), "%f,%f,%f,%f,%f", &opt.weather[0], &opt.weather[1], &opt.weather[2], &opt.weather[3], &opt.weather[4]);
    }
  }
  Game game;
  if (!game.init(opt)) return 1;
  game.run();
  game.shutdown();
  if (!game.relaunch().empty())   // inny zapis / nowa gra: czysty start programu, bez resztek poprzedniego świata
    return core::restart(game.relaunch()) ? 0 : 1;
  return 0;
}
