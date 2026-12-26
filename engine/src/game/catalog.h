#pragma once
// Katalog sprzętu radiowego (prawdziwe modele, przybliżone dane) z latami dostępności w hurtowni
// oraz kalendarz decyzji UKE (przetargi / aukcje pasm).

#include <string>
#include <vector>

struct CatalogItem {
  std::string model, brand, name, category, proto, box;
  int band = 0;               // RRU: pasmo pracy (800, 900, 1800, 2100, 2600)
  std::string tech;           // GSM / UMTS / LTE
  std::string tech2;          // druga technologia z tej samej skrzynki i tego samego pasma (radio wielosystemowe: GSM + LTE 900), jedna nośna
  float lbLo = 0, lbHi = 0;   // antena: wejścia pasma niskiego (MHz)
  float hbLo = 0, hbHi = 0;   // antena: wejścia pasma wysokiego (MHz)
  float gain = 17, hbw = 65;  // antena: zysk dBi, szerokość wiązki
  float powerW = 20;          // RRU: moc na nośną / TRX
  int trx = 2;                // RRU GSM: liczba TRX; UMTS/LTE/NR: liczba nośnych
  int mimo = 2;               // RRU: liczba torów nadawczo-odbiorczych (2T2R, 4T4R, 8T8R; AAU: 32T32R / 64T64R)
  bool aau = false;           // antena aktywna (radio + antena w jednej obudowie, bez jumperów; massive MIMO)
  int price = 0;
  float from = 2000, to = 2100;   // dostępność (rok z ułamkiem)
  std::string desc;
};

const std::vector<CatalogItem>& catalog();

/** wieże i maszty (budowa przez wykonawcę na wydzierżawionej działce) */
struct TowerDef {
  std::string model, name, proto, kind;   // kind: krata / monopol / dach
  float height = 30;                      // wysokość konstrukcji (bez masztu odgromowego)
  int price = 0, buildDays = 30;          // z projektem, pozwoleniem na budowę i fundamentem
  bool roof = false;                      // tylko na dach budynku
  float from = 2000, to = 2100;
  std::string desc;
};
const std::vector<TowerDef>& towerCatalog();
const TowerDef* towerFind(const std::string& model);

/** radiolinie (para: dwie jednostki ODU + dwie anteny paraboliczne) */
struct LinkDef {
  std::string model, brand, name, proto;
  float ghz = 23, capMbps = 16, maxKm = 10;
  int price = 0, feeMonth = 300;          // opłata za rezerwację częstotliwości w UKE
  float from = 2000, to = 2100;
  std::string desc;
};
const std::vector<LinkDef>& linkCatalog();
const LinkDef* linkFind(const std::string& model);
/** światłowód do stacji: karty i wkładki na oba końce (ghz = 0) */
const std::vector<LinkDef>& fiberCatalog();
const LinkDef* fiberFind(const std::string& model);
const CatalogItem* catalogFind(const std::string& model);
/** częstotliwość środkowa pasma (MHz, łącze w dół) */
float bandFreq(int band);
std::string bandName(int band);   // np. „GSM 900”

/** blok do wzięcia w przetargu; cena wywoławcza = minPrice przetargu × mul */
struct BlockDef {
  float mhz;            // szerokość (FDD: w każdą stronę, TDD: łącznie)
  float mul;
  int quality;          // 0 zakłócany (skraj pasma), 1 zwykły, 2 czysty
  std::string range;    // łącze w dół, MHz
};
struct AuctionDef {
  std::string id;
  int band;
  std::string title, desc;
  int ay, am, ad;   // ogłoszenie
  int dy, dm, dd;   // termin rozstrzygnięcia
  int minPrice;     // cena wywoławcza bloku standardowego (mul = 1)
  std::vector<BlockDef> blocks;   // od najtańszego
  bool extra = false;             // blok dodatkowy: można licytować, mając już to pasmo
};
const std::vector<AuctionDef>& auctionDefs();
/** standardowa rezerwacja pasma (MHz) – taką mają zapisy i ery bez wylicytowanego bloku; pojemność liczy się względem niej */
float bandRefMhz(int licence);
std::string mhzText(int licence, float mhz);   // „2 × 10 MHz” albo „100 MHz” (TDD)
const char* blockQuality(float q);
/** minuty gry od 1.03.2000 00:00 dla daty */
double minutesOf(int y, int m, int d, int h = 0);
