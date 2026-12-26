#pragma once
// Gra: stany (ładowanie, menu, rozgrywka, pauza), ekrany UI, HUD, minimapa.

#include <ctime>
#include <future>
#include <memory>
#include <string>
#include "core/window.h"
#include "game/controllers.h"
#include "game/environment.h"
#include "game/catalog.h"
#include <map>
#include <set>
#include <unordered_map>
#include "render/renderer.h"
#include "ui/ui.h"
#include "world/map.h"

struct AppOptions {
  std::string shotPath;      // zrzut ekranu i wyjście (do testów)
  std::string shotState = "menu";
  int shotFrames = 90;
  vec2 shotPos{0};
  bool hasShotPos = false;
  float shotYaw = 0.6f, shotPitch = 0.55f, shotDist = 600;
  int width = 1600, height = 900;
  bool fullscreen = false;
  bool debugBase = false;
  float walkPitch = 0;      // test: pochylenie głowy w trybie spaceru
  int tutorial = -1;        // test: krok poradnika (-1 = brak)
  bool walkTest = false;
  bool loadSave = false;    // --load: ostatni zapis od razu
  std::string slot;         // --slot plik: wskazany zapis
  int newEra = -1;          // --new-era N --new-name nazwa: od razu nowa gra
  std::string newName;
  bool noRivals = false;    // --no-rivals: nowa gra bez konkurencji
  std::string map;          // --map map02: mapa nowej gry (zapis ma swoją)
  int pcApp = -1;           // test: otwarty komputer z programem
  int courierTest = 0;      // test: kurier z paczką (klatki jazdy)
  bool inVanTest = false;   // test: start w kabinie Iveco
  double clockMinutes = -1; // test: czas gry (minuty od 1.03.2000 00:00)
  float weather[5] = {-1, 0, 0, 0, 0};   // test: chmury, opad, temperatura, śnieg, mokro    // test: idź prosto i wypisuj pozycję
  int debugRack = 0;        // 1 = otwarta szafa z kablami, 2 = do tego ekran krosowania   // test: otwarta brama, łopata w ręku, wykopane dziury
};

struct UserSettings {
  GraphicsSettings gfx;
  ControlSettings controls;
  bool vsync = true;
  bool fullscreen = false;
  void load();
  void save() const;
};

float fenceSize(const std::string& tower);   // bok ogrodzenia placu stacji (m), 0 = bez placu
// miejsca rozszerzeń w szafie stacji (drugi i trzeci prostownik / BBU) – opcjonalne, dla dużych stacji
inline bool extSlot(const std::string& id) { return id == "slot_psu2" || id == "slot_psu3" || id == "slot_bbu2" || id == "slot_bbu3"; }
// miejsce w szafie jest obsadzone także wtedy, gdy takie samo urządzenie stoi w miejscu na rozbudowę
template <class Slots>
inline bool slotMet(const Slots& SL, const std::vector<std::string>& dev, size_t i) {
  if (i < dev.size() && !dev[i].empty()) return true;
  for (size_t k = 0; k < SL.size() && k < dev.size(); k++)
    if (extSlot(SL[k].id) && SL[k].accepts == SL[i].accepts && !dev[k].empty()) return true;
  return false;
}

/** punkt trasy światłowodu. k: 0 w ziemi, 1 nowy słup, 2 istniejący słup energetyczny, 3 rura na wierzchu (most, ściana); m: mufa na słupie */
struct FibPt { vec3 p{0}; int k = 0; int m = 0; };   // m: 0 brak, 1 mufa kopułowa, 2 biała skrzynka
namespace fib { struct FibEnd; }

class GameClock {
public:
  double minutes = 8 * 60;
  int speed = 1;
  // 1× = minuta gry na sekundę (doba = 24 min), 2× = 10 min/s, 3× = godzina na sekundę, 4× = 6 godzin na sekundę (doba w 4 s)
  void update(float dt) { minutes += dt * (speed == 0 ? 0.0 : speed == 1 ? 1.0 : speed == 2 ? 10.0 : speed == 3 ? 60.0 : 360.0); }
  std::string label() const;
  std::string timeLabel() const;
  std::string dateLabel() const;
};

class Game {
public:
  bool init(const AppOptions& opt);
  void run();
  void shutdown();

private:
  enum class State { Menu, Intro, Playing, Paused };
  enum class Mode { Operator, Walk };
  enum class Overlay { None, Settings, About, NewGame, Saves };

  void frame(float dt);
  void update(float dt);
  void drawUI(float dt);
  void drawLoading(const std::string& what, float progress);
  void drawMainMenu();
  void drawPause();
  void drawSettings();
  void drawAbout();
  void drawHud();
  void drawTownLabels();
  void drawMinimap(Rect r);
  void drawKeyHints(vec2 pos, const std::vector<std::pair<std::string, std::string>>& keys);
  void buildMinimap();
  void setMode(Mode m);
  void startGame();
  void title(vec2 pos, float px);
  void updateIntro(float dt);
  void drawIntro();
  void finishIntro();
  void goToBase(bool instant);
  // --- baza: interakcje, narzędzia, kopanie
  enum class Interact { None, Door, Shovel, Computer, Rack };
  void updateBase(float dt);
  void updateTools(float dt);
  void drawWalkHud();
  void drawToast();
  void toast(const std::string& t);
  mat4 viewModelMatrix() const;
  Interact target_ = Interact::None;
  bool doorOpen_ = false;
  float doorT_ = 0;
  float lastPitch_ = 0;
  bool hasShovel_ = false;
  int tool_ = 0;          // 0 ręce, 1 łopata
  float swing_ = -1;      // faza zamachu łopatą (-1 = brak)
  bool digApplied_ = false;
  vec3 digPoint_{0};
  std::vector<Hole> holes_;
  bool aimDig(vec3& hit, std::string& why) const;
  void applyDig(vec3 hit, bool fill);
  bool aimValid_ = false;
  vec3 aimHit_{0};
  std::string aimWhy_;
  bool swingFill_ = false;
  // --- szafa: drzwi, krosowanie, stan sieci
  struct NetState {
    bool rackInternet = false, office = false, server = false, tower = false;
    bool bbuPower = false, battery = false, bbuTransmission = false, psuAC = false;
    struct Sector {
      bool ant = false, rru = false, power = false, cpri = false, rf = false, diversity = false, wrongBand = false, onAir = false;
      bool licence = true;
      int mimo = 0, mimoMax = 2;   // podłączone tory MIMO / ile ma radio
      std::string antId, rruId, bands;
    } sec[9];
    int nSect = 3;               // ile sektorów ma stacja (wg masztów na wieży; zwykle 3, potężna wieża 9)
    struct Layer { int sector = 0, band = 900; std::string tech = "GSM"; float powerW = 20, gain = 17; int trx = 2; bool diversity = true; std::string antId; int mimo = 2; float hbw = 65; };
    std::vector<Layer> layers;   // nadające warstwy (sektor × pasmo)
    int onAir = 0;
    bool towerCables = false, towerCablesLaid = false;   // są kable na wieżę / wszystkie ułożone na drabince
  };
  struct StationState { int installed = 0, total = 0; bool power = false, battery = false, transmission = false, ac = false, ready = false; };
  void closePanel();
  NetState computeNetwork() const;
  const RackPort* findPort(const std::string& key) const;
  bool rackOpen_ = false;
  float rackT_ = 0, lastRackRot_ = 1e9f;
  bool officeWasOnline_ = false, stationWasReady_ = false;

  // --- poradnik (game/tutorial.cpp)
  bool tutorialCheck(int step) const;
  bool tutorialTarget(int step, vec3& out) const;
  /** gniazda, które trzeba podłączyć w danym kroku (podświetlane, gdy poradnik jest aktywny) */
  std::vector<std::string> tutorialPorts(int step) const;
  void updateTutorial(float dt);
  void drawTutorial();
  int tutStep_ = 0;
  bool tutOn_ = false, tutWelcome_ = false, tutHidden_ = false;
  float tutFlash_ = 0;
  bool wiringOpen_ = false;
  void drawWiring();
  bool ropeBetween(const std::string& a, const std::string& b) const;
  void toggleWiring();

  // --- kable 3D i stacja (game/station.cpp)
  struct RopeEnd { int att = 0; std::string port; };   // 0 wolny, 1 w ręce, 2 w porcie, 3 na bębnie
  struct Rope {
    std::vector<vec3> p, prev;
    int maxNodes = 10;
    RopeEnd a, b;
    int color = 0;
    bool longCable = false;
    int type = 0;        // 0 patchcord RJ45, 1 kabel ziemny z bębna, 2 przewód zasilający −48 V (para czerwony/czarny), 3 przewód 230 V z wtyczką CEE,
                         // 4 światłowód CPRI, 5 jumper RF 1/2" / kabel IF radiolinii, 6 kabel zasilający RRU (−48 V, z bębna), 7 uziemienie
    bool routed = false; // ułożony na drabince kablowej i przymocowany obejmami
    int lane = 0;        // tor w wiązce na drabince (kable leżą obok siebie)
    bool fitted = false; // długość dopasowana do odległości między gniazdami
    float seg = 0.1f;    // długość odcinka symulacji
    bool held = false;   // jumper RRU ↔ antena ułożony obok radia (sztywny kabel 1/2" trzyma kształt – bez symulacji)
    std::vector<uint8_t> buried;   // węzły zakopane w zasypanym rowie (nieruchome, pod ziemią); puste = nic nie zakopane
    bool isBuried(int i) const { return i >= 0 && i < int(buried.size()) && buried[size_t(i)]; }
    void insertNode(int at, vec3 q) {   // wstawia węzeł (zachowując znaczniki zakopania)
      p.insert(p.begin() + at, q);
      prev.insert(prev.begin() + at, q);
      if (!buried.empty()) buried.insert(buried.begin() + std::min(at, int(buried.size())), uint8_t(0));
    }
  };
  std::string portType(const std::string& key) const;
  vec3 portDir(const std::string& key) const;          // kierunek wyjścia z gniazda (na zewnątrz)
  int portArea(const std::string& key) const;          // 0 zawsze dostępne, 1 szafa w garażu, 2 szafa stacji
  bool portReachable(const std::string& key) const;    // czy szafa z tym gniazdem jest otwarta
  vec3 drumOf(const Rope& r) const {
    const auto& S = map_.base.station;
    return r.type == 3 ? S.drumAC : r.type == 4 ? S.drumFiber : r.type == 6 ? S.drumDC : S.drum;
  }
  mat4 slotMatrix(int i) const;                        // położenie urządzenia w slocie (z obrotem i pochyleniem anteny)
  int slotOf(const std::string& dev) const;
  bool onPlatform() const;
  vec3 hookPos() const;
  bool towerRope(const Rope& r) const;                 // kabel szafa stacji <-> urządzenie na wieży
  bool buildRoute(const Rope& r, std::vector<vec3>& pts) const;
  int layCables(bool quiet = false);
  void towerFixPath(const std::string& port, float seg, std::vector<vec3>& out) const;   // trasa mocowania kabla wpiętego w RRU
  float sectorAzimuth(int sector) const;
  void updateCoverage();

  void fitRope(Rope& r);
  bool routeJumper(Rope& r);
  static std::vector<vec3> smoothCable(const std::vector<vec3>& key, float step, float& seg);   // jumper: pętla pod RRU, w górę bokiem obudowy i nad nią do złącza anteny                               // patchcord dopasowuje długość po wpięciu obu końców
  void restoreRope(Rope& r, int handEnd);              // po wypięciu wraca do pełnej długości
  /** czy trzymany koniec kabla pasuje do gniazda (powód w why, gdy nie) */
  bool canPlug(const std::string& key, std::string* why = nullptr) const;
  void drawPortHighlights();
  vec3 rackFront() const { return vec3(std::sin(map_.base.rotation), 0, std::cos(map_.base.rotation)); }
  enum class SAim { None, Port, FreeEnd, Drum, PatchBox, Item, Slot, Installed, CabDoor, LadderUp, LadderDown, Hoist, Winch, JumperBag, Tray };
  void initStation();
  void updateStation(float dt);
  void updateRopes(float dt);
  void settleRopes(std::vector<Rope>& rs) const;
  void revalidateRoutes();
  int acTestRope_ = -1;           // test AC_TEST
  std::string acTestPort_;
  void testAcCable();
  void testBury();
  std::string testPlugKey_;
  bool testClimbUp_ = false;   // test: wymuszone wpięcie (FIBER_TEST)
  std::string fiberRru_, fiberBbu_;
  void testFiber();
  void trimLongRope(Rope& r);                          // kabel z bębna po wpięciu obu końców sam dobiera długość
  void cabinetConstrain(Rope& r, bool fa, bool fb);    // kable nie przechodzą przez ścianki szafy stacji (tylko przez drzwi)
  int buryRopes(const Hole& h, bool bury);             // zasypany rów zakopuje leżące w nim kable, wykop je odsłania
  bool bench();   // test BENCH=1
  void autoResolution();
  double arLast_ = 0, arSum_ = 0, arWarm_ = 2, arBadUntil_ = 0, arNoDown_ = 0;
  int arN_ = 0;
  float arBefore_ = 0, arBad_ = 9;
  double arHold_ = 60;
  int arHigh_ = 0, arLow_ = 0;
  void buildRopeMesh();                                                     // siatka kabli (z pamięcią: przebudowa tylko po zmianie)
  void buildRopeGeo(const Rope& r, std::vector<float>& out) const;           // siatka jednego kabla (z wtykami i obejmami)
  void buildHoistGeo(std::vector<float>& out) const;                         // lina i hak wciągarki
  struct RopeGeo {
    std::vector<vec3> at;        // położenia węzłów, dla których zbudowano siatkę
    uint64_t sig = 0;            // rodzaj i końce kabla
    int calm = 0;                // ile klatek kabel się nie ruszył
    int need = 20;               // ile ma leżeć spokojnie, by trafić do wspólnej siatki (rośnie, gdy się wierci)
    bool still = false;          // leży we wspólnej siatce (od pozycji off)
    size_t off = 0;
    std::vector<float> v;
  };
  std::vector<std::pair<size_t, size_t>> ropeWipe_;   // fragmenty wspólnej siatki do wymazania w GPU (kabel się obudził)
  int ropeBuilt_ = -1000;                              // klatka ostatniego składania wspólnej siatki
  std::vector<std::vector<RopeGeo>> ropeGeo_;   // [stacja + 1][kabel]
  std::vector<float> ropeMesh_, ropeLive_;      // spokojne kable (w GPU na stałe) / ruszające się, hak, koleiny
  uint64_t ropeSetKey_ = 0, ropeRev_ = 0;
  void stationModels(std::vector<std::pair<std::string, mat4>>& out) const;
  bool portWorld(const std::string& key, vec3& pos) const;
  bool portBusy(const std::string& key) const;
  std::vector<std::pair<std::string, std::string>> allPorts() const;
  const DeviceDef* deviceDef(const std::string& id) const;
  vec3 handPos() const;
  StationState stationState() const;
  void drawStatusCard();
  std::vector<Rope> ropes_;
  std::vector<std::pair<std::string, vec3>> floorItems_;
  std::vector<std::string> slotDevice_;
  std::string carrying_;
  int holdRope_ = -1, holdEnd_ = 0;
  int nextPatchColor_ = 0;
  bool cabOpen_ = false;
  float cabT_ = 0, lastCabRot_ = 1e9f;
  // wciągarka na wieży: hak 0 = na dole, 1 = przy bloczku
  float hoistT_ = 0, hoistTarget_ = 0;
  std::string hoistItem_;
  std::vector<float> slotTilt_;            // pochylenie mechaniczne anten (stopnie)
  float coverage_ = 0;                     // % powierzchni mapy w zasięgu
  int coverageKey_ = -1;
  double money_ = 1000000;
  struct Delivery { std::string model; double t; std::string site; };   // site: pusty = baza (kurier), inaczej plac stacji
  std::vector<Delivery> deliveries_;
  int nextDeviceNo_ = 4;
  int towerWasOnAir_ = 0;
  void updateAudio(float dt);
  int lastStep_ = 0, lastRung_ = 0;
  std::string lastToast_;
  Environment env_;
  // --- zapis gry (game/savegame.cpp)
  // --- zapisy: każda sieć w osobnym pliku (game/saves.cpp)
  struct SaveInfo { std::string file, name, map = "map01"; int era = 0; double minutes = 0, money = 0; int clients = 0; std::time_t when = 0; bool ok = false, solo = false; };
  static std::string saveDir();
  static std::vector<std::string> saveFiles();        // od ostatnio używanego
  static std::string freeSaveFile();                  // nazwa pliku na nowy zapis
  std::string savePath() const { return saveDir() + "/" + saveFile_; }
  static bool hasSave() { return !saveFiles().empty(); }
  std::string saveFile_ = "save.json";                // plik bieżącej gry
  std::vector<SaveInfo> saves_;
  std::vector<std::string> menuSaves_;                // pliki zapisów (odświeżane w menu co sekundę)
  int saveScroll_ = 0;
  std::string saveDel_;                               // zapis czekający na potwierdzenie usunięcia
  void refreshSaves();
  void openSaves();
  void drawSaves();
  void playSave(const std::string& file);             // wczytanie zapisu (z trwającej gry: przez ponowne uruchomienie)
  void playNew(int era, const std::string& name, const std::string& map, bool noRivals);     // nowa sieć w nowym pliku
  bool relaunchWith(std::vector<std::string> args);
  std::vector<std::string> relaunch_;
public:
  const std::vector<std::string>& relaunch() const { return relaunch_; }   // argumenty ponownego uruchomienia (puste = koniec)
private:
  bool saveGame(bool silent);
  bool loadGame();
  size_t baseDeviceCount_ = 0;   // urządzenia z mapy (reszta to dokupione)
  float autosaveT_ = 0;
  int clients_ = 0;
  // --- sieć radiowa i ekonomia (game/network.cpp)
  struct SectorRadio { int sector = 0, band = 900; std::string tech = "GSM"; vec3 pos{0}; float azimuth = 0, tilt = 2, hbw = 65, eirp = 59, freq = 942; int trx = 2; float capMul = 1; int mimo = 2; };
  static float mimoGain(const std::string& tech, int mimo);   // przyrost pojemności z MIMO (LTE / NR) względem 2×2
  std::vector<SectorRadio> radios_;
  std::set<int> licences_{900};
  // posiadane częstotliwości w paśmie (klucz jak w licences_); brak wpisu = standardowa rezerwacja (bandRefMhz)
  struct Spectrum { float mhz = 0, quality = 1; std::string range; };
  std::map<int, Spectrum> spectrum_;
  Spectrum spectrumOf(int licence) const;
  void addSpectrum(int licence, const BlockDef& b);
  double freeNetUntil() const;   // do kiedy część pasma TDD idzie na bezpłatny internet (−1: brak)
  float specMul(int band, int trx = 0) const;   // pojemność względem standardowej rezerwacji: MHz i czystość bloku (band = kod warstwy; GSM 900: trx radia)
  // podział rezerwacji 900 MHz (refarming): kanał UMTS i LTE, reszta zostaje dla GSM; umts −1 = domyślny (5 MHz, gdy jest pozwolenie)
  struct Split900 { float umts = -1, lte = 0; };
  Split900 split900_, split900New_, split900Draft_;
  double split900At_ = -1;                       // nocne przestrojenie sieci na split900New_
  bool split900Edit_ = false;
  static constexpr float LTE900_FROM = 2016.f;
  float alloc900(int band) const { return alloc900(band, split900_); }   // MHz dla warstwy: 900 GSM, 9021 UMTS, 9004 LTE
  float alloc900(int band, const Split900& s) const;
  bool bandOff(int band) const { return (band == 900 || band == 9021 || band == 9004) && alloc900(band) < 0.05f; }
  std::string bandsText(std::string bands) const;   // dopisuje, że warstwa nie ma przydzielonego pasma
  static int gsmTrx(float mhz) { return int(mhz * 0.8f + 0.01f); }      // ile TRX na sektor mieści się w paśmie (hopping, reuse ok. 6)
  static int layerCode(const std::string& tech, int band) {
    return tech == "UMTS" && band == 900 ? 9021 : tech == "LTE" && band == 900 ? 9004 : tech == "LTE" && band == 1800 ? 1804 : band;
  }
  // 0 przyszła, 1 otwarta, 2 wygrana, 3 przegrana, 4 wygrana – czeka na wpłatę (do payBy)
  struct Auction {
    std::string id;
    float bid = 0;
    int state = 0;
    bool paid = false;      // kwota oferty zablokowana na koncie (wadium) przy składaniu
    double payBy = 0;       // termin wpłaty po wygranej bez pokrycia
    int block = -1;         // wygrany blok (indeks w AuctionDef::blocks), −1 = standardowy
    float draft = 0;        // kwota ustawiana w oknie, jeszcze niezłożona
    bool reviewed = false;  // stary zapis: oferta najwyższa, przegrana tylko przez brak środków – rozpatrzona ponownie
  };
  float auctionRival(const std::string& id, int minPrice) const;
  int auctionBlock(const AuctionDef& d, float bid) const;   // najlepszy blok, na jaki wystarcza oferta (−1 = żaden)
  std::vector<Auction> auctions_;
  struct Message { double t; std::string from, title, body; bool read = false; };
  std::vector<Message> inbox_;
  std::set<std::string> announcedModels_;
  void updateMarket();
  bool itemAvailable(const CatalogItem& c) const;
  int itemPrice(const CatalogItem& c) const;
  static int licenceOf(const CatalogItem& c) { return c.tech == "UMTS" && c.band == 900 ? 9021 : c.band; }   // rezerwacja potrzebna radiu
  // --- zwroty: hurtownia odkupuje dokupiony sprzęt, który nie jest zamontowany
  struct ReturnItem { std::string id, where, why; int price = 0; };   // why puste = można oddać
  std::vector<ReturnItem> returnItems() const;
  int returnDevice(const std::string& id);   // zwrócona kwota (0 = nie przyjęto)
  // --- kto ma jakie częstotliwości (MHz, łącze w dół); op: -2 my, -1 wolne, 0… konkurencja
  struct BandSeg { float lo = 0, hi = 0; int op = -1; };
  std::vector<BandSeg> bandMap(int licence, float& lo, float& hi) const;
  std::string createDevice(const std::string& model);
  void orderModel(const std::string& model, const std::string& site = "");
  int pcDest_ = 0;   // hurtownia: 0 = dostawa do bazy, i = stacja sites_[i-1]
  void processDeliveries();
  // --- pojazdy (game/van.cpp)
  struct Vehicle {
    bool active = false, courier = false, engineOn = false, pem = false, crew = false, tenant = false, staff = false;
    vec3 pos{0};
    float yaw = 0, speed = 0, steer = 0, spin = 0;
    float doorL = 0, doorR = 0, slide = 0, rearL = 0, rearR = 0;
    float tDoorL = 0, tDoorR = 0, tSlide = 0, tRear = 0;
    std::vector<vec3> path, rev, out;   // trasa przodem, cofanie, dalsza jazda przodem
    int pathIdx = 0, phase = 0;
    float timer = 0;
    mat4 M{1};
  };
  Vehicle ourVan_, courier_;
  std::vector<std::string> courierCargo_;
  bool inVan_ = false;
  // paka naszego Iveco: wejście przez otwarte tylne / boczne drzwi, kartony jadą razem z autem
  bool inCargo_ = false;
  int cargoFloor_ = -1;
  std::map<std::string, vec3> vanCargo_;     // id urządzenia -> położenie w układzie auta
  void updateCargo();
  bool cargoLocal(vec3 world, vec3& local) const;   // czy punkt świata leży na pace (i jego położenie lokalne)
  int vanPhase_ = 0, vanAim_ = 0;
  float vanT_ = 0, vanLookYaw_ = 0, vanLookPitch_ = 0;
  // trasa do bazy: dojazd drogą i łukiem w bramę, wyjazd tyłem na drogę i dalej przodem (bez zawracania na placu)
  struct BaseRoute { std::vector<vec3> in, rev, out, roadside, roadsideOut; };
  BaseRoute baseRoute() const;
  std::vector<vec3> basePath(float side) const;
  void driveReverse(Vehicle& v, float dt);
  void initVehicles();
  void updateVehicleMatrix(Vehicle& v);
  void startCourier();
  void driveAlong(Vehicle& v, float dt, float cruise, bool stopAtEnd = true);
  void updateVehicles(float dt);
  void vanCamera();
  void pushOutOfVehicles();
  void vehicleModels(std::vector<std::pair<std::string, mat4>>& out) const;
  bool vanCam3_ = false;      // C – kamera zza auta
  float chaseYaw_ = 0, chaseDist_ = 7.5f;
  // --- błoto (game/mud.cpp)
  std::unordered_map<int64_t, float> mud_;        // głębokość kolein w komórkach 0.5 m
  std::vector<std::vector<vec4>> ruts_;            // koleiny: x, z, głębokość, szerokość
  int rutOf_[4] = {-1, -1, -1, -1};
  bool stuck_ = false;
  float mudSoft_ = 0, mudDepth_ = 0, rockT_ = 0;
  int rockDir_ = 0, rocks_ = 0;
  double lastMudHour_ = -1;
  float mudAt(vec2 p) const;
  float softness(vec2 p) const;
  void updateMud(Vehicle& v, float dt, float throttle);
  void dryMud(float hours);
  void towVan();
  void buildRutMesh(std::vector<float>& out) const;
  DeformField deform_;   // odkształcona gleba: koleiny, ślady stóp
  void stampRut(vec2 c, float depth, float hw);
  void stampFoot(vec2 c, float yaw, float depth);
  void easeRut(vec2 c, float k);
  int footSide_ = 0;
  float vanGrip_ = 1, mudSprayT_ = 0;
  struct MudBit { vec3 p, v; float life, size; bool landed = false; };
  std::vector<MudBit> mudBits_;   // grudki błota spod buksujących kół
  // --- rozwój miejscowości: nowe domy wg daty (game/network.cpp)
  struct GrowthState { int blocked = -1;   /* 1 = w tym miejscu jest działka pod stację albo wieża konkurenta */ float y = 0, rot = 0, scale = 1; bool shown = true, collider = false; };
  std::vector<GrowthState> growth_;
  std::vector<int> townBasePop_;
  int grownCount_ = -1;
  int growthMonth_ = -1;
  void updateGrowth();
  // --- stacje na działkach, radiolinie, pomiary PEM (game/sites.cpp)
  struct Plot;
  struct SiteSector { std::string ant, rru, rru2; float tilt = 4; };
  // stacja „jak w bazie”: geometria i stan, gdy nie jest aktywna (aktywna siedzi w map_.base.station i polach gry)
  struct StationStore {
    StationData st;
    std::vector<Rope> ropes;
    std::vector<std::string> slotDevice;
    std::vector<float> slotTilt;
    bool cabOpen = false, rails = false;
    float cabT = 0, hoistT = 0;
    std::string hoistItem;
    int wasOnAir = 0;
    NetState net;
    std::vector<SectorRadio> radios;   // warstwy technicznie gotowe (bez filtra PEM)
  };
  // światłowód do stacji (game/fiber.cpp): kabel wzdłuż dróg, na słupach albo w ziemi
  struct Fiber {
    std::string model, to;                           // przepustowość (fiberCatalog) i drugi koniec: „base” albo stacja
    std::vector<FibPt> path;                         // od drugiego końca do tej stacji
    float done = 0;                                  // przepracowane godziny (postęp układania)
    double since = 0;
  };
  struct Site {
    std::string id, plotId, tower;
    vec3 pos{0};
    float rot = 0;
    double buildStart = 0, buildEnd = 0;
    bool built = false;
    SiteSector sec[3], plan[3];      // zamontowane / zlecone ekipie
    double installEnd = -1;          // montaż w toku (minuty gry), -1 = brak
    double installStart = -1;        // początek montażu radiolinii (najpierw drugi koniec przęsła, potem ta stacja)
    bool farDone = false;            // zamontowany koniec po stronie stacji docelowej
    std::string link, linkTo;        // radiolinia do „base” albo innej stacji
    std::string planLink, planLinkTo;
    std::string link2, linkTo2, planLink2, planLinkTo2;   // druga radiolinia (ta sama stacja docelowa: suma przepustowości; inna: ruch na dwie drogi)
    int off = 0;                     // zlecony demontaż radiolinii: 1 pierwsza, 2 druga (0 = brak); łącze działa do zdjęcia dalszego końca
    Fiber fib, fibNew;               // działający światłowód i ten, który monterzy właśnie układają
    bool hasLink() const { return !link.empty() || !fib.model.empty(); }
    bool gateOpen = false;           // brama placu (E)
    float gateT = 0;
    bool station = false;            // wzorzec stacji zbudowany (szafa, drabina, pomost, sloty)
    StationStore store;
    bool crewFit = false;            // zlecenie: ekipa montuje brakujące urządzenia w szafie i podłącza zasilanie
    bool crewWire = false;           // montaż skończony – ekipa podłącza szafę (czeka, aż będzie można przełączyć stację)
    int rival = -1;                  // kolokacja: nasza stacja na wieży konkurencji (indeks w rivals_), -1 = nasza wieża
    float coloRent = 0;              // czynsz dla operatora wieży (zł/mies.)
  };
  vec3 siteCabLocal(const Site& s) const;          // położenie naszej szafy na placu (przy kolokacji – drugi róg placu)
  struct ColoReq { int rival = 0; double answerAt = 0; float rent = 0; };
  std::vector<ColoReq> coloReqs_;                  // wnioski o miejsce na wieżach konkurencji
  float coloRentFor(int rival) const;
  int coloSiteOf(int rival) const;                 // nasza stacja na tej wieży konkurencji albo −1
  void requestColo(int rival);
  std::vector<std::string> cabinetMissing(const Site& s) const;   // modele brakujących urządzeń szafy (BBU, prostownik, …)
  void crewWireSite(int idx);                                      // ekipa: urządzenia w szafie + kable DDF → transmisja → BBU
  bool crewCable(const std::string& a, const std::string& b);     // kabel ułożony przez ekipę między dwoma gniazdami
  int activeStation_ = -1;           // -1 = baza, inaczej indeks w sites_
  StationStore baseStore_;
  vec3 baseTowerPos_{0}, cabDoorLocal_{0};
  float cabFrontAng_ = 0;   // kierunek frontu szafy w jej własnym układzie
  void buildSiteStation(Site& s);
  bool activateStation(int to, bool force = false);
  void autoSelectStation();
  StationStore& storeOf(int idx) { return idx < 0 ? baseStore_ : sites_[size_t(idx)].store; }
  NetState stationNet(int idx) const;
  std::vector<SectorRadio> activeRadios() const;
  int siteIndex(const std::string& id) const;
  mat4 cabinetFrame(int idx) const;   // układ szafy stacji (baza / działka)
  int gateAim_ = -1;                 // stacja, w której bramę celuje gracz
  void pushOutOfGates();
  void keepOnRoof();
  std::vector<Site> sites_;
  struct SiteLayer { int sector = 0, band = 0; std::string tech; float powerW = 20, gain = 17; int trx = 1; float az = 0, tilt = 4; int mimo = 2; };
  struct PemCase { std::string site; int state = 0; double visit = 0, arrived = 0; float realT = 0; int visits = 0; std::string no; };
  std::vector<PemCase> pem_;                       // state 0: czeka na ekipę, 1: ekipa mierzy
  std::map<std::string, std::set<int>> pemOk_;     // zatwierdzone warstwy stacji (sektor * 10000 + pasmo)
  std::map<std::string, float> pemCut_;            // obniżenie mocy po poprawkach ekipy (dB)
  int pemSeq_ = 1;
  Vehicle pemVan_, crewVan_;   // ekipa pomiarowa PEM, ekipa montażowa radiolinii
  bool pemTripod_ = false;
  vec3 pemTripodPos_{0};
  std::string pcPreview_;                          // podgląd 3D w komputerze (prototyp)
  float pcPreviewYaw_ = 0.6f;
  int pcTab_ = 0, pcSel2_ = -1;
  Site* findSite(const std::string& id);
  const Site* findSite(const std::string& id) const;
  const Plot* findPlot(const std::string& id) const;
  bool plotLeased(const std::string& id) const;
  bool roofSpot(vec3 near, vec3& out, float& rot) const;
  bool orderTower(const std::string& model, const std::string& plotId, std::string* why = nullptr);
  bool orderInstall(Site& s, std::string* why = nullptr);
  int installCost(const Site& s) const;
  std::vector<SiteLayer> siteLayers(const Site& s, bool plan = false) const;
  float siteAzimuth(const Site& s, int k) const;
  vec3 sitePipe(const Site& s, int k) const;       // świat: rura pod antenę sektora k (wysokość montażu)
  vec3 siteTop(const std::string& id) const;       // świat: punkt montażu radiolinii („base” = nasza wieża)
  struct LinkMount { vec3 pipe{0}, lo{0}, hi{0}; bool leg = false; };   // rura uchwytu i zaczepy ramion na wieży
  LinkMount linkMount(const std::string& id, vec3 n, float y, float side = 1.f) const;   // side −1: rura po drugiej stronie masztu
  struct LinkRef { const LinkDef* l = nullptr; std::string to; };          // l->ghz == 0: światłowód
  std::vector<LinkRef> linksOf(const Site& s) const;                       // zamontowane radiolinie stacji (0–2)
  static bool linkWork(const Site& s, int k);                              // zlecony / zaplanowany montaż radiolinii nr k (0, 1)
  static const std::string& linkWorkTo(const Site& s) { return s.off ? (s.off == 2 ? s.linkTo2 : s.linkTo) : !linkWork(s, 0) && linkWork(s, 1) ? s.planLinkTo2 : s.planLinkTo; }
  float linkFrac(const Site& from, const std::string& id, int hop = 0) const;   // jaka część ruchu stacji idzie przez stację id
  bool leadsThrough(const Site& from, const std::string& id, int hop = 0) const;
  // demontaż radiolinii nr n (0, 1): koszt pracy ekipy, zwrot za sprzęt, przepustowość po demontażu i stacje, które stracą łącze
  struct UnlinkInfo { int cost = 0, back = 0; float before = 0, after = 0; std::vector<std::string> cut; };
  UnlinkInfo unlinkInfo(Site& s, int n);
  bool orderUnlink(Site& s, int n, std::string* why);
  static void dropLink(Site& s, int n);
  std::string pcOff_;                                                      // Stacje: radiolinia czekająca na potwierdzenie demontażu
  struct LinkAim { LinkMount ma, mb;
    vec3 pa, pb;            // punkty montażu (rura uchwytu) na obu końcach
    float azA = 0, elA = 0;  // kierunek anteny na końcu A (stopnie; azymut od północy, elewacja z krzywizną Ziemi k=4/3)
    float azB = 0, elB = 0;
    float km = 0, gainDbi = 0, rslDbm = 0, thrDbm = 0, marginDb = 0;
  };
  LinkAim linkAim(const std::string& a, const std::string& b, const LinkDef* l, bool second = false) const;
  float linkDrop(const std::string& tower, const std::string& owner, bool second = false) const;
  float yardTop(vec3 pos, float rot, const std::string& tower, float* drop = nullptr) const;   // plac na zboczu: wysokość nasypu i jego spadek   // obniżenie uchwytu kolejnej radiolinii na wieży
  std::string aimStr(const LinkAim& a, bool farEnd) const;   // „azymut …, elewacja …” (farEnd: koniec B)
  float siteNeedMbps(const Site& s) const;
  // zajętość radiolinii stacji [Mbit/s]: ruch własny i tranzyt teraz, razem w szczycie, suma pojemności nadajników, przepustowość
  struct LinkUse { float own = 0, transit = 0, busy = 0, need = 0, cap = 0; int via = 0; };
  LinkUse linkUse(const Site& s) const;
  static std::string mbpsText(float v);
  float backhaulMbps(const Site& s, std::string* why = nullptr, int depth = 0) const;
  bool linkPath(vec3 a, vec3 b, float ghz, float maxKm, std::string* why) const;
  std::vector<SiteLayer> baseLayers() const;
  std::set<int> readyLayers(const std::string& site) const;
  std::set<int> pendingPem(const std::string& site) const;
  bool pemOpen(const std::string& site) const;
  void pemSubmit(const std::string& site);
  float pemExposure(const std::string& site, float* limit = nullptr) const;
  void pemFinish(PemCase& c);
  void updateSites(float dt);
  std::set<std::string> siteColliders_;   // stacje, których nogi wieży już blokują przejście
  void appendSiteRadios(int& key);
  void siteModels(std::vector<std::pair<std::string, mat4>>& out) const;
  std::string siteName(const std::string& id) const;
  // --- komputer w biurze (game/computer.cpp)
  void drawComputer();
  void drawComputerCursor();
  struct Plot { std::string id, place, owner, kind; vec3 pos{0}; float area = 0, rent = 0, elevation = 0, roofRot = 0; };
  std::vector<Plot> plots_;
  void initPlots();
  int pcApp_ = 0;            // 0 pulpit, 1 sklep, 2 działki, 3 UKE, 4 finanse, 5 poczta, 6 mapa zasięgu
  float pcScroll_ = 0;
  int pcFilter_ = 0;         // hurtownia: filtr listy sprzętu
  std::string pcModel_;      // hurtownia: wybrany model (lista zmienia się z czasem gry)
  int pcSel_ = -1;
  void mail(const std::string& from, const std::string& title, const std::string& body);
  static constexpr int CLUTTER_N = 64, SIG_N = 96;
  std::vector<float> forest_, sig_;
  float coverageOut_ = 0, coveredPop_ = 0, totalPop_ = 0, clientsF_ = 0;
  double firstOnAir_ = -1;
  long lastDay_ = -1, lastHour_ = -1;
  bool blocked_ = false;
  float monthIncome_ = 0, monthCost_ = 0;
  // --- kredyty (Bank Wilga S.A.) i reklama (Agencja Kreator)
  struct Loan { double left = 0, payment = 0; float rate = 0.1f; int monthsLeft = 0; double taken = 0; double start = 0; };
  std::vector<Loan> loans_;
  struct Campaign { std::string id; double end = 0; };
  std::vector<Campaign> campaigns_;
  // --- siedziba firmy: rozbudowa bazy (game/office.cpp)
  struct OfficeDef { std::string name, desc; double price; int upkeep, days; float growth, speed; int crew; };
  static const std::vector<OfficeDef>& officeDefs();
  int office_ = 0;        // 0 blaszak, 1 pawilon, 2 biuro murowane, 3 siedziba główna
  int officeNext_ = 0;    // poziom w budowie (0 = nic)
  double officeStart_ = 0, officeDone_ = 0;
  float officeDoorT_ = 0;
  vec3 baseComputer_{0};  // komputer w blaszaku
  std::vector<float> signMesh_;
  uint64_t signRev_ = 0;
  std::string signName_;
  std::vector<vec3> glands_;   // przepusty kablowe w ścianie (układ garażu)
  uint64_t glandRev_ = ~0ull;
  int glandLevel_ = -1;
  float officeGrowth() const;     // mnożnik przyrostu klientów
  float officeTime() const;       // mnożnik czasu pracy i dojazdu brygad
  size_t officeCrew() const;      // ilu monterów pomieści firma
  float officeCostMonth() const;
  vec2 toYard(vec3 p) const;      // świat → układ garażu (x, w głąb)
  vec3 fromYard(vec3 l) const;
  vec4 officeRect(int level) const;
  bool insideOffice(vec3 p) const;
  void applyOffice();
  vec3 officeSpot(vec2 at, float z) const;
  vec3 computerSpot(size_t i) const;
  bool orderOffice(int level, std::string* why);
  void clearOfficeSite(vec4 r);
  void finishOffice();
  void updateOffice(float dt);
  void officeModels(std::vector<std::pair<std::string, mat4>>& out);
  void officeLight(RenderParams& p) const;
  void buildOfficeSign();
  float awareness_ = 0;   // rozpoznawalność marki 0..1 (rośnie w kampaniach, powoli wygasa)
  int pcLoanAmt_ = 200000, pcLoanTerm_ = 24;
  float loanRate(float year) const;                       // oprocentowanie roczne kredytu obrotowego
  double loanLimit() const;                               // ile jeszcze bank pożyczy
  double loanPayment(double amount, float rate, int months) const;
  bool takeLoan(double amount, int months, std::string* why);
  void repayLoan(size_t i);
  void payLoanInstallments();                             // 1. dnia miesiąca
  struct CampaignDef { std::string id, name, desc; int price, days; float strength, from, to; };
  const std::vector<CampaignDef>& campaignDefs() const;
  bool startCampaign(const std::string& id, std::string* why);
  void updateAwareness(float hours);
  // --- konkurencja: inni operatorzy i ich wieże na mapie
  struct RivalOp { std::string name, ant; float from; vec4 color; };
  const std::vector<RivalOp>& rivalOps() const;
  struct RivalTower { int op = 0; int town = 0; vec3 pos{0}; float rot = 0; std::string tower; float year = 2000; bool placed = false; };
  std::vector<RivalTower> rivals_;
  std::set<int> rivalColl_, rivalNews_;
  void initRivals();
  bool rivalBuilt(const RivalTower& r) const;
  void updateRivals();
  void rivalModels(std::vector<std::pair<std::string, mat4>>& out) const;
  void addYardColliders(vec3 pos, float rot, const std::string& tower, bool gateClosed);
  int townOf(vec2 p) const;                          // indeks miejscowości (najbliższej w promieniu ×1,6) albo −1
  std::vector<int> rivalsInTowns() const;            // liczba operatorów konkurencji obecnych w każdej miejscowości
  float compFactor_ = 1.f;
  // --- oferta na kartę (prepaid): więcej nowych klientów (rynek bez umów), niższy przychód na klienta, większa rotacja
  int prepaidState_ = 0;            // 0 brak, 1 wdrażanie platformy, 2 działa
  double prepaidAt_ = 0;            // koniec wdrażania
  float prepaidF_ = 0;              // klienci na kartę (część clientsF_)
  int prepaidPrice_ = 1;            // 0 tania, 1 standardowa, 2 droga
  float arpuNow() const;            // przychód z abonenta (abonament) zł/mies.
  float prepaidArpu() const;        // przychód z klienta na kartę zł/mies.
  void launchPrepaid();                           // konkurencja w zasięgu: mnożnik udziału w nowych umowach
  // --- wiadomości (program „Wiadomości”)
  struct News { double t; std::string title, body; bool read = false; };
  std::vector<News> news_;
  std::set<std::string> newsSeen_;
  void addNews(const std::string& title, const std::string& body);
  void updateNews();
  // --- kolokacja: inni operatorzy wynajmują miejsce na naszych wieżach (własna szafa, anteny niżej, czynsz)
  struct Tenant { std::string site; int op = 0, slot = 0, state = 0; double until = 0, arrive = 0, done = 0; float rent = 0, fee = 0; };
  std::vector<Tenant> tenants_;                      // state: 0 oferta, 1 przyjęta – czeka na ekipę, 2 ekipa montuje, 3 działa
  double nextOffer_ = -1;
  Vehicle tenantVan_;
  std::set<std::string> tenantColl_;   // szafy najemców z kolizją (runtime)
  int tenantVanOp_ = 0;
  int tenantSlots(const Site& s) const;              // ile operatorów zmieści wieża
  void updateTenants();
  void acceptTenant(size_t i);
  void declineTenant(size_t i);
  void tenantModels(std::vector<std::pair<std::string, mat4>>& out) const;
  struct TenantRig {
    struct Sector { vec3 pipe{0}, lo{0}, hi{0}; float az = 0; } sec[3];   // dół rury, mocowania wysięgników na nodze, azymut
    vec3 cab{0}, trayLo{0}, trayHi{0};
    float z = 0;
  };
  static vec3 tenantCab(const TowerType& T, int slot);
  float tenantProgress(const Tenant& t) const;
  TenantRig tenantRig(const Tenant& t, const Site& s, const TowerType& T) const;
  struct TenantGear { std::string ant, rru; };
  TenantGear tenantGear(const Tenant& t) const;                                    // modele anteny i radia najemcy (z roku montażu)
  static mat4 tenantAnt(const TenantRig& R, int k), tenantRru(const TenantRig& R, int k);   // ich położenie na rurze sektora k
  void updateTenantRopes();
  // koniec radiolinii na wieży: model, ustawienie, punkt uchwytu i oś konstrukcji (station −1 = baza)
  struct LinkEnd { int station = -1; std::string proto; mat4 m{1}; vec3 p{0}, top{0}, hi{0}; bool leg = false; int wires = -1; };   // top / hi: zaczep dolnego / górnego ramienia
  std::vector<LinkEnd> linkEnds() const;
  void updateLinkRopes();
  // --- łącza biznesowe po radiolinii (game/bizlink.cpp): firmy zamawiają, gracz wybiera BTS, sprzęt i kto montuje
  struct BizLink {
    std::string id, firm, town, from, model;           // from: „base” albo stacja; model: radiolinia z linkCatalog()
    vec3 p{0}, out{0, 0, 1};                           // stopa masztu przy ścianie i normalna ściany
    float wall = 0, roof = 0, mast = 0, drop = 0;      // wysokość ściany i dachu (świat), wydłużenie masztu, zejście pod szczyt wieży BTS-a
    int mbps = 2, price = 0, fee = 0, months = 24;
    int state = 0;                                     // 0 zamówienie, 1 przyjęte – montaż, 3 działa
    double until = 0, due = 0, ready = 0, since = 0;   // koniec oferty / umowy, termin uruchomienia, dostawa zestawu
    bool self = false, late = false, near = false, far = false;   // montuje gracz; spóźnione; antena na wieży / na firmie gotowa i podpięta
    int ns = 0, np = 0;                                // montaż własny na wieży: krok 0–4 (NS_*), wpięte kable (bit i: przy radiu, bit 8 + i: w szafie)
    int fs = 0, fp = 0;                                // montaż własny u firmy: krok 0–8 (FS_*), wpięte kable (bit i: przy radiu, 8 + i: w skrzynce, 16 zasilanie modemu, 17 sieć firmy)
    float door = 0;                                    // drzwi skrzynki (tylko obraz)
    float off = 0, down = 0;                           // odchyłka anteny od kierunku na BTS (°), godziny awarii
  };
  struct BizOption { bool ok = false; std::string why; float km = 0, feed = 0, mast = 0, drop = 0; };
  static constexpr int BIZ_KIT = 2500;                 // maszt ścienny, skrzynka, kable
  static constexpr float BIZ_BOX = 0.52f;              // skrzynka na prawo od masztu (narożnik budynku jest 0,75 m od masztu)
  std::vector<BizLink> biz_;
  int bizSeq_ = 0, bizPick_ = -1, bizDo_ = 0, bizIdx_ = -1;   // bizDo_ (w co celuje gracz): 1 praca z E, 2 wpięcie kabla, 3 ustawianie na sygnał, 4 wejście na drabinę
  enum { NS_KIT, NS_ARM, NS_ANT, NS_PLUG, NS_CAB, NS_DONE };          // wieża: zestaw, wysięgnik, antena, kable przy radiu, kable w szafie
  enum { FS_LADDER, FS_LOW, FS_HIGH, FS_MAST, FS_ANT, FS_PLUG, FS_BOX, FS_WIRE, FS_DONE };   // firma: drabina, dwa uchwyty, maszt, antena, kable, skrzynka, kable w skrzynce
  static int nsOf(const BizLink& L) { return L.state == 3 || L.near ? int(NS_DONE) : L.ns; }
  static int fsOf(const BizLink& L) { return L.state == 3 || L.far ? int(FS_DONE) : L.fs; }
  float bizWork_ = 0, bizLadY_ = 0, bizShow_ = 0;
  int bizLadder_ = -1, bizPort_ = -1, bizTool_ = 0;    // na drabinie której firmy stoi gracz; który kabel; 1 wiertarka, 2 klucz
  bool bizCable_ = false, bizTowerSide_ = true, bizGoalOn_ = false;
  vec3 bizGoal_{0};                                    // co teraz zrobić (znacznik)
  std::string bizText_;
  bool bizAuto_ = false, bizAutoE_ = false;            // test: montaż przechodzi się sam
  std::string bizHint_;
  std::string bizFrom_, bizModel_, bizKey_, bizErr_;   // wybór w programie Oferta
  bool bizSelf_ = false, bizAsk_ = false;
  float bizScroll_ = 0;
  struct BizRow { std::string from; BizOption o; const LinkDef* l = nullptr; };
  std::vector<BizRow> bizRows_;
  std::vector<std::pair<const LinkDef*, BizOption>> bizRadios_;
  std::vector<Rope> bizRopes_;                         // kable przy firmach (runtime)
  static std::vector<int> bizSpeeds(float y);
  static int bizRef(int mbps, float y);
  static std::string bizSpeed(int m);
  BizLink* bizFind(const std::string& site);           // „biz:<id>”
  const BizLink* bizFind(const std::string& site) const { return const_cast<Game*>(this)->bizFind(site); }
  const LinkDef* bizRadio(int mbps, const std::string& from, const BizLink& L) const;
  std::vector<std::string> bizStations() const;
  float bizFeed(const std::string& from) const;
  bool bizPath(vec3 a, vec3 b, float ghz, std::string* why) const;
  vec3 bizTop(const BizLink& L) const;
  BizOption bizOption(const BizLink& L, const std::string& from, const LinkDef* l) const;
  LinkAim bizAim(const BizLink& L) const;
  float bizBeam(const BizLink& L) const;
  float bizRsl(const BizLink& L) const;
  bool bizNewOrder();
  bool bizAccept(size_t i, const std::string& from, const std::string& model, bool self, std::string* why);
  bool bizCrew(size_t i, std::string* why);
  bool bizUndo(size_t i, std::string* why);
  void bizEnd(size_t i, bool sell);
  void bizOn(BizLink& L);
  float bizMbps(const BizLink& L, bool busy) const;
  float bizMonth() const;
  float bizFees() const;
  void bizHours(float hours);
  void bizStep(const std::string& site, int kind);
  void updateBiz(float dt);
  void drawBizHud();
  void bizEnds(std::vector<LinkEnd>& out) const;
  mat4 bizWall(const BizLink& L, float y, float side = 0) const;
  void bizRopes(std::vector<Rope>& out) const;
  static std::vector<vec3> smoothBiz(const std::vector<vec3>& key);
  bool bizVan(const BizLink& L, vec3& pos, float& yaw) const;
  void bizModels(std::vector<std::pair<std::string, mat4>>& out) const;
  void bizRefresh(const BizLink& L);                   // Oferta: stacje i radiolinie do wyboru
  vec3 bizLadderFoot(const BizLink& L) const;
  float bizLadderTop(const BizLink& L) const;
  vec3 bizKitTower(const BizLink& L) const;
  vec3 bizKitFirm(const BizLink& L) const;
  vec3 bizBoxPt(const BizLink& L, float x, float z, float depth) const;
  mat4 bizFarMat(const BizLink& L, std::string* proto = nullptr) const;
  const DeviceDef* bizDev(const std::string& proto) const;
  bool bizLadderStep(float dt);                        // chodzenie po drabinie przy firmie
  void bizAutopilot();
  bool bizToolModel(std::string& proto, mat4& m) const;
  std::vector<std::pair<std::string, int>> bizSteps(const BizLink& L, bool tower) const;   // lista kroków: 0 przed, 1 teraz, 2 zrobione
  void bizTest();
  std::vector<std::vector<Rope>> linkRopes_;         // [stacja + 1] kable radiolinii do szafy (runtime)
  std::vector<uint64_t> linkRopeKey_;
  std::vector<std::vector<Rope>> tenantRopes_;       // [stacja] kable najemców (runtime, liczone z tenants_)
  std::vector<uint64_t> tenantRopeKey_;
  float tenantRentMonth() const;
  // --- nowa gra: era startu i nazwa operatora
  int era_ = 0;                          // 0 GSM (marzec 2000), 1 UMTS (styczeń 2006), 2 LTE (styczeń 2013)
  std::string opName_ = "Twój operator";
  int newEra_ = 0;
  bool noRivals_ = false, newSolo_ = false;   // gra bez konkurencji: żadnych innych operatorów, wież, najemców ani ofert w przetargach
  // mapa: wybierana przy nowej grze, zapisana w pliku zapisu
  struct MapInfo { std::string id, title, desc; int no = 1, towns = 0, population = 0, future = 0; float size = 4096; GLuint preview = 0; };
  std::string mapId_ = "map01", newMap_ = "map01";
  std::vector<MapInfo> mapList_;
  const std::vector<MapInfo>& mapList();
  std::string mapTitle(const std::string& id);
  static std::string saveMap(const std::string& file);   // mapa zapisana w pliku
  void pickMap();
  static std::string upperPl(const std::string& s);
  // drogi, które powstają z biegiem lat
  std::vector<uint8_t> miniPx_;
  std::vector<int> roadStage_;   // 0 jeszcze nie ma, 1 budowa, 2 otwarta
  bool roadsInit_ = false;
  void minimapRoad(const Road& r);
  void updateRoads();
  bool nearFuture(vec2 q, float r) const;   // przyszła droga albo dom bliżej niż r
  std::string newName_;
  float caretT_ = 0;
  void drawNewGame();
  void applyEra(int era);                                         // stan startowy wybranej ery (data, licencje, sprzęt, łącze)
  void setDeviceModel(const std::string& id, const std::string& model);   // podmiana modelu urządzenia startowego
  std::string eraTech() const;                                    // warstwa startowego sprzętu („GSM 900”, „UMTS 2100”, „LTE 1800”)
  // --- pracownicy: monterzy na etacie jeżdżą na stacje i montują sprzęt (anteny, RRU, urządzenia szafy) i kable (game/staff.cpp)
  struct Worker { std::string name; int level = 1; float wage = 0; double hired = 0; };   // level: 1 monter, 2 monter wysokościowy, 3 brygadzista
  std::vector<Worker> staff_;
  std::vector<Worker> candidates_;                   // kandydaci z ogłoszenia (odświeżani co miesiąc)
  int candMonth_ = -1;
  struct JobStep { int kind = 0; std::string dev; int sector = -1; float hours = 1; };   // 0 szafa, 1 antena, 2 RRU, 3 kable
  struct StaffJob {
    std::string site;                                // „base” albo id stacji
    std::vector<JobStep> steps;
    std::vector<std::string> cargo;                  // sprzęt zabrany z bazy (jedzie autem monterów)
    std::vector<int> crew;                           // indeksy w staff_
    size_t step = 0;
    float work = 0;                                  // przepracowane godziny bieżącego kroku
    int state = 0;                                   // 0 dojazd, 1 praca
    double arrive = 0;
    int mounted = 0, cables = 0;
    std::string notes;
  };
  std::vector<StaffJob> jobs_;
  std::map<std::string, int> jobSector_;             // plan montażu w programie Kadry: urządzenie -> sektor (−1 = automatycznie)
  bool jobWire_ = true;                              // zlecenie obejmuje kable (CPRI, −48 V, jumpery, szafa)
  int pcJobSite_ = 0;                                // Kadry: wybrana stacja (0 = baza, i = sites_[i-1])
  double staffClock_ = -1;
  Vehicle staffVan_;
  void refreshCandidates();
  bool hireWorker(size_t i, std::string* why);
  void fireWorker(size_t i);
  float staffWagesMonth() const;
  bool workerBusy(int w) const;
  std::vector<std::string> yardItems(int idx) const;      // sprzęt leżący na placu stacji (idx −1 = baza)
  int siteSectors(int idx) const;                          // liczba sektorów wieży stacji
  bool orderStaffJob(int idx, std::string* why);
  bool staffStep(StaffJob& j, const JobStep& st);         // wykonanie kroku (stacja aktywna)
  int staffWire(StaffJob& j);                              // kable w szafie i RRU ↔ BBU / prostownik / antena
  bool staffCable(const std::string& a, const std::string& b);
  void updateStaff();
  static double nextWorkTime(double t);                    // najbliższa chwila w godzinach pracy (dni robocze 7–17)
  bool staffAtWork() const;
  // światłowód układany przez monterów (JobStep: 4 układanie kabla, 5 spawanie i szafa, 6 wymiana wkładek)
  struct FibPlan { bool ok = false; std::vector<FibPt> path; float air = 0, ground = 0, duct = 0, hours = 0, fee = 0; int newPoles = 0, oldPoles = 0, cost = 0; };
  fib::FibEnd fiberEnd(int si) const;
  FibPlan planFiber(int idx, const std::string& to, int method) const;   // method: 0 słupy, 1 ziemia, 2 mieszana
  bool orderFiber(int idx, const std::string& to, const std::string& cap, int method, std::string* why);
  void fiberStep(StaffJob& j, const JobStep& st);
  std::string fiberWire(int idx);
  float fiberFee(const Fiber& f) const;
  static bool fiberHead(const Fiber& f, float h, size_t& seg, float& t);
  bool fiberVan(const StaffJob& j, vec3& pos, float& yaw) const;
  static std::string linkWord(const Site& s, bool acc = false);   // „radiolinia” / „światłowód” / „łącza”
  // sieć światłowodowa do domów (game/ftth.cpp): kabel na słupach wzdłuż ulic, mufy, przyłącza, oferta dla mieszkańców
  struct FtthHome {
    vec3 p{0}, out{0, 0, 1};                         // punkt na ścianie, do którego idzie przyłącze, i normalna ściany
    int br = 0, pt = 0;                              // słup: odnoga i punkt trasy
    int units = 1, subs = 0, wait = 0;               // lokale, klienci, zamówienia czekające na przyłącze
    float at = 0;                                    // po ilu godzinach budowy gotowa jest mufa tego domu
    bool drop = false;                               // przyłącze wisi
    double asked = 0;
    int ws[4] = {0, 0, 0, 0}, ww[4] = {0, 0, 0, 0};  // hurt: linie sprzedane przez innych operatorów (indeks w rivalOps) i czekające na przyłącze
    int others() const { return ws[0] + ws[1] + ws[2] + ws[3] + ww[0] + ww[1] + ww[2] + ww[3]; }
    int waiting() const { return wait + ww[0] + ww[1] + ww[2] + ww[3]; }
  };
  struct FtthNet {
    std::string id, town, from;                      // from: „base” albo stacja ze światłowodem
    std::vector<Fiber> br;                           // odnogi (Fiber::done: −1 nieruszona, 1e9 gotowa)
    std::vector<FtthHome> homes;
    float hours = 0, done = 0, fee = 0, acc = 0;
    int muffs = 0, grown = -1;
    float wacc[4] = {0, 0, 0, 0};
    double since = 0;
  };
  struct FtthPlan { bool ok = false; std::string why; FtthNet net; float air = 0, ground = 0, trunk = 0; int cost = 0, newPoles = 0, oldPoles = 0, units = 0, left = 0; };
  struct FtthPack { int mbps = 0, price = 0; };      // pakiet w ofercie (0 = wyłączony)
  struct FibRef { const Fiber* f; bool work; std::string id; };
  std::vector<FibRef> fibers() const;                // wszystkie kable na mapie: do stacji i do domów
  std::vector<FtthNet> ftth_;
  FtthPack ftthPacks_[3];
  bool ftthBox_ = false;                             // nowe sieci: białe skrzynki zamiast muf kopułowych
  // hurt: inni operatorzy sprzedają internet na naszym światłowodzie i płacą za każdą linię
  struct Hurt { int state = 0, rate = 0, ask = 0; double at = 0, until = 0; bool asked = false, ending = false; };   // state: 0 brak, 1 czekamy na odpowiedź, 2 umowa, 3 ich propozycja
  Hurt hurt_[4];
  int hurtPrice_ = 0, ofertaTab_ = 0;
  static int hurtRef(float year);                    // stawka rynkowa za linię
  static int hurtLimit(int op, float year);          // najwyższa stawka, na jaką się zgodzi
  static int hurtMin(int op);                        // od ilu lokali w zasięgu opłaca mu się wejść
  float hurtShare(int op, float year) const;         // jaką część lokali chce podłączyć
  int hurtSubs(int op = -1) const;
  float hurtMonth() const;
  bool offerHurt(int op, std::string* why);
  void signHurt(int op);
  void hurtHours(float hours, float year);
  int ftthSwitchBoxes(FtthNet& n, bool pay);         // niezrobione jeszcze mufy zamienia na skrzynki; zwraca ich liczbę
  bool ftthAuto_ = true;                             // wolni monterzy sami jeżdżą na przyłącza
  uint64_t ftthRev_ = 1;
  int ftthTown_ = -1, ftthSize_ = 1;
  int ftthLost_ = 0;                                 // zamówienia odwołane, bo nikt nie przyjechał
  FtthPlan ftthPlan_;
  std::string ftthPlanKey_;
  static constexpr float FTTH_FROM = 2006.f;
  static std::vector<int> ftthSpeeds(float year);
  static int ftthRef(int mbps, float year);          // cena rynkowa pakietu
  void ftthDefaults();
  FtthNet* ftthNet(const std::string& site);         // „ftth:<id>”
  const FtthNet* ftthNet(const std::string& site) const { return const_cast<Game*>(this)->ftthNet(site); }
  FtthPlan planFtth(int town, int limit) const;      // limit: liczba budynków
  bool orderFtth(int town, int limit, std::string* why);
  bool orderDrops(size_t net, std::string* why);
  void ftthSync(FtthNet& n);
  void ftthStep(StaffJob& j, const JobStep& st);
  void ftthDone(const StaffJob& j);
  void ftthHours(float hours, float year);
  void ftthNewHomes(FtthNet& n);
  void ftthMergeHomes();
  std::string ftthName(const FtthNet& n) const;
  bool ftthUp(const FtthNet& n) const;
  float ftthShares(float year, float share[3]) const;   // udziały pakietów; zwraca docelową część lokali z umową
  float ftthArpu(float year) const;
  float ftthMbps(const FtthNet& n, bool busyHour, bool hurt = false) const;   // hurt: linie innych operatorów
  int ftthSubs() const;
  int ftthCount(const FtthNet& n, int what) const;      // 0 klienci, 1 wszyscy czekający, 2 lokale w zasięgu gotowych muf, 3 linie hurtowe, 4 nasi czekający
  bool jobFiber(const StaffJob& j, const Fiber*& f, float& h) const;
  const FtthHome* jobHome(const StaffJob& j, const FtthNet*& n) const;
  void ftthTest();
  float mobileTraffic(bool busyHour) const;
  void updateFiber();
  const std::vector<Hole>* fiberHoles();
  void fiberLive(std::vector<float>& out) const;
  void fiberModels(std::vector<std::pair<std::string, mat4>>& out) const;
  void fiberTest();
  std::vector<float> fibMesh_;
  std::map<std::pair<const Fiber*, size_t>, float> fibMuffY_;   // wysokość muf (kilka na słupie wisi jedna pod drugą)
  float muffY(const Fiber* f, size_t i, float def) const {
    const auto it = fibMuffY_.find({f, i});
    return it == fibMuffY_.end() ? def : it->second;
  }
  std::vector<std::pair<std::string, mat4>> fibProps_;     // słupy, uchwyty, mufy, słupki w pobliżu
  std::vector<Hole> fibHoles_;
  std::map<std::string, size_t> fibCleared_;               // ile odcinków trasy ma już zdjętą trawę
  uint64_t fibRev_ = 1, fibKey_ = 0;
  vec2 fibEye_{1e9f};
  double fibBuilt_ = 0;
  std::string fibTo_ = "base", fibCap_;                    // Kadry: wybór w zakładce Światłowód
  int fibMethod_ = 2;
  FibPlan fibPlan_;
  std::string fibPlanKey_;
  // zakupy monterów: gracz wybiera warstwy (pasma) w sektorach, monterzy sami kupują RRU, anteny i brakujące urządzenia szafy
  struct LayerOpt { std::string key, label, model, tech; int band = 0, licence = 0, price = 0; };
  std::vector<LayerOpt> layerOptions() const;                    // warstwy, na które jest teraz RRU w hurtowni
  struct BuyPlan { std::vector<std::pair<std::string, int>> buy; int cost = 0; std::vector<std::string> notes; };   // model, sektor (−1 = szafa)
  BuyPlan planPurchase(int idx) const;
  bool sectorHasLayer(int idx, int sector, const std::string& key) const;
  static std::string itemLayers(const CatalogItem& c);   // klucz warstwy radia: „LTE:900”, wielosystemowe „GSM+LTE:900”
  static std::string itemBands(const CatalogItem& c);    // „GSM 900 + LTE 900”
  int swapSlot(int idx, int sector, const CatalogItem& c) const;   // miejsce zwykłego radia, które radio wielosystemowe zastąpi (−1: brak)
  bool orderStaffBuy(int idx, std::string* why);
  std::set<std::pair<int, std::string>> buyLayers_;               // zaznaczone w Kadrach: (sektor, warstwa)
  bool buyCab_ = true;
  std::map<std::string, std::string> buyModel_;                  // warstwa -> wybrany model radia (puste = najtańszy)
  std::string buyAnt_;                                            // wybrany model anteny (puste = dobór automatyczny)
  int kadryMode_ = 0, buySite_ = -99;                             // 0 sprzęt z placu, 1 monterzy kupują, 2 światłowód
  void staffModels(std::vector<std::pair<std::string, mat4>>& out) const;
  // --- obciążenie sieci (ruch w erlangach na sektor, profil dobowy)
  std::vector<std::vector<std::pair<int, float>>> townServe_;   // miejscowość -> (sektor sieci, część mieszkańców)
  std::vector<float> townCov_;                                  // mieszkańcy w zasięgu na miejscowość
  struct SectorLoad { int key = 0; std::string site; int sector = 0; float subs = 0, busyErl = 0, capErl = 0, loadNow = 0, loadBusy = 0, block = 0; int ch = 0; std::string jam; };   // jam: stacja, której radiolinia dławi ten sektor
  std::vector<SectorLoad> sectorLoads() const;       // razem z zapchanymi radioliniami po drodze do bazy
  std::vector<SectorLoad> radioLoads() const;        // same sektory
  struct LinkJam { float busy = 0; std::string at; };   // najgorsze zajęcie radiolinii na drodze stacji do bazy (ruch w szczycie / przepustowość) i gdzie
  std::map<std::string, LinkJam> linkJams() const;
  float trafficProfile(float hour) const;            // ruch o danej godzinie względem godziny szczytu
  std::set<int> overloadWarned_;
  // --- łącze główne bazy (NordaNet): pakiety przepływności, obciążenie całym ruchem sieci
  struct CorePlan { std::string id, name; float mbps; int price; float from, to; };
  const std::vector<CorePlan>& corePlans() const;
  const CorePlan* corePlan(const std::string& id) const;
  std::string corePlan_ = "e1", coreNext_;
  double coreSwitchAt_ = -1;
  bool coreWarned_ = false;
  std::set<std::string> linkWarned_;   // radiolinie, o których zapchaniu poszła już poczta
  float coreTraffic(bool busyHour) const;   // ruch przez łącze główne (Mbit/s): rozmowy + dane
  std::map<std::string, float> siteTraffic(bool busyHour) const;   // ruch sieci w podziale na stacje [Mbit/s]
  void orderCorePlan(const std::string& id);
  struct LedgerEntry { double minutes; std::string text; double amount; };
  std::vector<LedgerEntry> ledger_;
  struct LeasedPlot { std::string id; float rent = 0; double since = 0; };
  std::vector<LeasedPlot> leasedPlots_;
  void buildClutter();
  float signalAt(vec2 p, int* bestSector = nullptr) const;
  float signalFrom(const std::vector<SectorRadio>& radios, vec2 p, int* bestSector = nullptr) const;
  void finishCoverage(bool wait);
  uint64_t sigKey_ = 0;
  std::future<std::vector<float>> sigJob_;   // mapa sygnału liczona w tle
  int capacitySubs() const;
  void dailyEconomy();
  bool climbing_ = false;
  float climbS_ = 0;
  bool stationUsedE_ = false;
  SAim saim_ = SAim::None;
  std::string saimKey_;
  int saimIdx_ = -1;
  std::string toast_;
  float toastT_ = 0;
  Interact panel_ = Interact::None;
  float introT_ = 0;
  float introFade_ = 0;  // przejście po intro

  AppOptions opt_;
  UserSettings us_;
  Window win_;
  MapData map_;
  WorldQuery wq_;
  Renderer renderer_;
  UI ui_;
  Camera cam_;
  OperatorCamera op_;
  WalkController walk_;
  MenuFlyover fly_;
  GameClock clock_;
  State state_ = State::Menu;
  Mode mode_ = Mode::Operator;
  Overlay overlay_ = Overlay::None;
  bool started_ = false;
  int settingsTab_ = 0;
  GLuint minimapTex_ = 0;
  vec3 cursorHit_{0};
  bool cursorValid_ = false;
  double fpsAcc_ = 0;
  int fpsFrames_ = 0;
  float fps_ = 0;
  int frameNo_ = 0;
  float lastSpeed_ = 1;
  bool showFps_ = true;
  bool quit_ = false;
};
