# Operator (gra-sieciowa)

Gra na PC o budowaniu własnego operatora na dużej, otwartej mapie, z widokiem strategicznym
(jak w city-builderach) i trybem spaceru po mapie w pierwszej osobie.
Własny silnik w **C++20 / OpenGL 4.6**.

## Wymagania

- Linux (X11), karta z OpenGL 4.6 (działa na zintegrowanym Intel UHD)
- `g++` ≥ 12, `make`, `python3`
- Blender 5.x – tylko do edycji/generowania mapy

## Pierwsze uruchomienie

```bash
python3 tools/fetch_assets.py   # tekstury PBR i niebo HDRI z Poly Haven (CC0), ~190 MB
make -j8                        # buduje build/operator (GLFW, glad, stb, glm są w engine/third_party)
./build/operator
```

Ustawienia zapisują się w `~/.config/operator/settings.json`.

## Wersja na Windows

Buduje ją GitHub (`.github/workflows/windows.yml`): kompilacja clang-cl (`CMakeLists.txt`), próbne uruchomienie, skan Windows
Defendera i paczka `Operator-Windows.zip`. Wydanie powstaje po wypchnięciu znacznika, np. `git tag v0.2.1 && git push origin v0.2.1`;
gałąź `windows` tylko buduje i sprawdza. Dane programu, ikona i manifest: `windows/`. Zapisy na Windows: `%APPDATA%\Operator`.

## Sterowanie

| Widok operatora | | Spacer | |
|---|---|---|---|
| WASD / strzałki | przesuwanie | WASD | ruch |
| Q / E | obrót | Shift | bieg |
| R / F | nachylenie | Spacja | skok |
| kółko | przybliżenie | mysz | rozglądanie |
| | | **Ctrl** | kucanie |
| PPM (przytrzymaj) | przeciąganie mapy | | |
| ŚPM (przytrzymaj) | obrót kamery | | |
| Spacja / 1 2 3 4 | pauza / prędkość czasu (4 = 6 h/s) | | |
| **V** | zmiana trybu (operator ↔ spacer) | **Esc** | pauza |
| **H** | powrót do bazy | **E** | użyj (brama, łopata, komputer, szafa) |
| | | **1 / 2** | ręce / łopata |
| | | **LPM** (z łopatą) | kopanie dziury |
| | | **Z** / **PPM** (bez łopaty) | przybliżenie (lornetka) |
| | | **G** / **R** | upuść koniec kabla lub karton / zwiń kabel |
| | | **kółko** (celując w antenę) | tilt elektryczny 0–10° |
| **T** | pokaż / ukryj poradnik | | |

## Silnik (engine/src)

- `core/` – okno i wejście (GLFW), pliki, logowanie
- `gfx/` – shadery z `#include`, tekstury (sRGB, tablice, HDR), bufory ramki
- `render/` – renderer HDR:
  - teren: kafle 64×64 z 5 poziomami LOD, mieszanie 7 materiałów PBR (mapy splat) + mapa koloru makro
  - obiekty: instancjonowanie z pobieraniem wierzchołków z SSBO, culling komórkami 128 m,
    drzewa z kart gałązek + impostory wypalane przy starcie (8 widoków)
  - kaskadowe cienie (4 kaskady, PCF), niebo HDRI z irradiancją SH, mgła wysokościowa,
    woda z głębią i odbiciami, SSAO, bloom, tonemapping AgX, FXAA
- `world/` – dane mapy, wysokość terenu, raycast, kolizje (budynki, pnie, mosty)
- `ui/` – własne UI: czcionka Inter (stb_truetype), ikony Lucide (nanosvg), panele ze szkłem
- `game/` – stany gry, kamera operatora, spacer, menu, ustawienia, HUD, minimapa

## Mapy (Blender)

| Mapa | Wymiary | Co na niej jest |
|---|---|---|
| `map01` Dolina Wilgi | 4 × 4 km | Radomierz i 7 wsi, rzeka, jezioro; 95 przyszłych dróg |
| `map02` Pojezierze Sarnie | 6 × 6 km | Sarnowiec, Olszanica Jezierna i 10 wsi, cztery jeziora; 163 przyszłe drogi |
| `map03` Kamienne Pogórze | 6 × 6 km | dolina między pasmami gór, Wapiennik, Turnica i 9 wsi; 147 przyszłych dróg |
| `map04` Aglomeracja Wielogród | 6 × 6 km | Wielogród (72 tys. mieszkańców), Fabryczna, Zdrojewo i 8 wsi; 203 przyszłe drogi |

Mapę generuje skrypt w Blenderze bez okna. Ustawienia map są w `tools/blender/maps.py`, przyszłe drogi układa
`tools/blender/future_roads.py`:

```bash
flatpak run org.blender.Blender -b --factory-startup --python "$PWD/tools/blender/build_all.py" -- map=map02
```

- Buduj **jedną mapę naraz** (30–90 s, do ok. 5 GB pamięci ponad to, co już zajęte).
- Modele wspólne (budynki, sprzęt, wieże) leżą tylko w `map01`, pozostałe mapy biorą je stamtąd (`protoFrom`).
  Po dodaniu nowego modelu wystarczy przebudować `map01`; po **zmianie** budynku lub drzewa – najpierw `map01`, potem resztę.
- `info.json` i `preview.png` w folderze mapy to opis i miniatura na ekranie nowej gry.

### Drogi, które przybywają z czasem

- Nowe ulice, obwodnice i połączenia między wsiami są w mapie od początku, każda z datą otwarcia (`futureRoads`).
  Ok. dwa miesiące wcześniej pojawia się plac budowy (żwir), potem asfalt, a w kolejnych latach domy przy drodze.
- Gra pokazuje komunikat, dorysowuje drogę na minimapie, a o obwodnicach i drogach między wsiami piszą wiadomości w komputerze.
- Drogi omijają działki pod stacje i wieże konkurencji; dom nie wyrośnie na placu stacji. Kod: `engine/src/game/roads.cpp`.
- Test: `--map map02`, `ROAD_LOG=1`, `--clock <minuty od 1.03.2000>`.

## Testy wizualne

```bash
./build/operator --shot zrzut.png --state menu|operator|walk --frames 60 --pos X,Z --view yaw,pitch,dist
SHADER_DEFINES=DEBUG_SHADOW ./build/operator ...   # podgląd cieni (też DEBUG_ALBEDO, DEBUG_NORMAL)
PREVIEW_DUMP=tower_lattice62,rl_minilink_e ./build/operator --shot x.png ...   # podglądy modeli z katalogu do x_pv*.png
SITE_TEST=3 SITE_STAY=cab ./build/operator --shot x.png --state walk --debug-rack 1 ...   # stacja na działce wyposażona i okablowana (SITE_STAY=top – pomost)
PEM_TEST=1500 ./build/operator --shot x.png --state walk ...   # ekipa PEM przy bazie (PEM_FINISH=1 – wynik)
SHOT_SEQ=8 ./build/operator --shot s.png ...         # seria ostatnich klatek (migotanie w ruchu)
```

## Licencje zasobów

Tekstury i HDRI: Poly Haven (CC0). Czcionka Inter (SIL OFL, `assets/fonts/Inter-LICENSE.txt`).
Ikony Lucide (ISC, `assets/icons/LICENSE`).

## Wieża: RRU i anteny

- Na start przy wieży stoją 3 kartony z RRU 900 i 3 z antenami sektorowymi (dwupasmowe X-pol: 790–960 i 1710–2690 MHz,
  4 złącza 7/16 DIN – pasma wysokie zostają na późniejsze UMTS/LTE). Kolejne zamawia się z komputera w biurze.
- Kartonów nie da się wnieść po drabinie – zaczepia się je na haku wciągarki pod wieżą i wciąga korbą z podestu.
- RRU montuje się na dolnej części masztu sektora, antenę nad nim. Sektory A/B/C mają różne azymuty.
- Okablowanie: światłowód CPRI (BBU ↔ RRU), kabel DC −48 V (prostownik „RRU 1–3” ↔ RRU), jumpery RF 1/2"
  (RRU ANT 0/1 ↔ antena 790–960 MHz ±45°). Kable z bębnów można wnieść po drabinie, a potem ułożyć na moście
  i drabince kablowej (E przy dole drabinki) – zostają przymocowane obejmami.
- Zasięg liczony jest z azymutu, tiltu i profilu terenu; klienci z miejscowości w zasięgu.

## Nowe stacje: wieże, radiolinie, pomiary PEM

- **Hurtownia** (komputer) ma trzy zakładki: anteny i moduły radiowe, radiolinie, wieże i maszty. Wybrany model obraca się
  w podglądzie 3D.
- **Wieże**: maszt dachowy 6 m (tylko na dach bloku), monopol 30 m, kratowe 30 m (ocynk), 40 m i czteronożna 62 m
  z pasami czerwono-białymi (spoczniki, drabina z koszem, koryto kablowe, lampy przeszkodowe, maszt odgromowy).
  Wieżę zamawia się na wydzierżawionej działce (Działki → „Zleć budowę wieży…”) – wykonawca buduje ją 2–9 tygodni.
  Do tego typy wzorowane na zdjęciach prawdziwych stacji: rurowa 36 m, betonowa 42 m oraz smukłe kratowe 45 i 54 m.
- **Obcy operator na Twojej wieży** stawia obok własną szafę, prowadzi kable na górę i wiesza swoje anteny i RRU.
- **Stacje** (komputer): na gotowej wieży wybiera się dla sektorów A/B/C antenę, jedno lub dwa radia i tilt, oraz
  radiolinię do bazy albo innej stacji. Montaż robi ekipa (3–6 dni). Przęsło radiolinii sprawdza widoczność
  (60% I strefy Fresnela nad terenem i drzewami) i zasięg; za wąska radiolinia ogranicza ruch stacji.
- **Radiolinie** (realne modele): Ericsson MINI-LINK E 23 GHz (8×2 Mbit/s), Nokia FlexiHopper 18 GHz (16×2 Mbit/s),
  Ericsson MINI-LINK TN 15 GHz (STM-1, 155 Mbit/s), Huawei RTN 950 (450 Mbit/s), Ericsson MINI-LINK 6352 80 GHz
  (10 Gbit/s do ~3 km), Nokia Wavence UBT 23 GHz (1 Gbit/s); z anteną 1,2 m MINI-LINK TN 7 GHz (do 50 km)
  i RTN 950A 13 GHz, z anteną 0,6 m RTN 380 80 GHz – w sprzedaży w swoich latach.
- **PEM (SI2PEM)**: każdą nową konfigurację nadawczą (także w bazie) zgłasza się w programie SI2PEM (3 500 zł).
  Laboratorium przyjeżdża po 4–8 dniach białym Iveco „POMIARY PEM” (maszt teleskopowy, kogut), stawia statyw z sondą
  i mierzy gęstość mocy w miejscach dostępnych dla ludzi. Limit: do 2019 r. 0,1 W/m², od 2020 r. f/200 W/m².
  Wynik negatywny = ekipa obniża moc i przyjeżdża ponownie. Nadaje dopiero warstwa z pozytywnym wynikiem.
  (Zapisy sprzed tej wersji: działające sektory bazy są uznane za zatwierdzone.)

## Nowe stacje działają jak baza

- Każda wieża z katalogu (oprócz masztu dachowego) ma na placu tę samą szafę zewnętrzną co baza (otwierana E), drabinę
  na pomost, maszty sektorów A/B/C nad pomostem, wciągarkę z hakiem, torbę z jumperami, bębny ze światłowodem, kablem DC
  i przewodem 230 V oraz koryto kablowe od szafy na szczyt.
- Sprzęt kupujesz w Hurtowni (zakładka „Anteny i moduły radiowe”): **BBU, prostownik −48 V, akumulatory, moduł
  transmisji**, anteny i radia – z wyborem miejsca dostawy (baza albo plac stacji) i montujesz sam, tak jak w bazie.
- Różnice: prąd z **licznika przy bramie** (gniazdo „Licznik – 230 V”), transmisja z **radiolinii** – kabel IF
  dochodzi do przełącznicy DDF (gniazdo „Radiolinia”), radiolinię montuje ekipa (program Stacje).
- Aktywna jest stacja, przy której stoisz; pozostałe pamiętają kable i urządzenia i dalej nadają.
  Program Stacje pokazuje stan szafy, prądu, transmisji i sektorów każdej stacji.
- Montaż radiolinii ma dwa etapy: ekipa TelMont (pomarańczowe Iveco) najpierw montuje koniec przęsła na stacji docelowej
  (baza albo inna stacja), potem na nowej stacji. Pracuje w dni robocze 7–17 – wtedy jej auto stoi przy stacji.
- Anteny radiolinii same ustawiają się na drugi koniec: azymut i elewacja liczone z punktów montażu (z krzywizną
  Ziemi, k = 4/3), talerz obraca się wokół rury uchwytu, a dwa ramiona łączą rurę z konstrukcją wieży. Program Stacje
  pokazuje azymut i elewację obu końców oraz budżet łącza: zysk anten, poziom odbioru, próg i zapas na zaniki.
- Żwirowy plac stacji to płaska posadzka w fizyce (teren pod nim bywa pochyły), a wysokość gruntu w fizyce liczona jest
  z tych samych trójkątów co widoczny teren (oczko 4 m), więc kable i gracz nie zapadają się pod plac ani pod trawę.
  Kable z zapisu, które leżały poniżej, po wczytaniu wracają na powierzchnię (test: `ROPE_CHECK=1`).
- Kable z bębna (230 V, światłowód, DC, kabel ziemny) same dobierają długość: po odcięciu przy bębnie kabel dowija się
  z zapasu, gdy idziesz dalej (do pełnej długości z bębna), a po wpięciu obu końców zostaje ok. 15% zapasu ponad trasę.
- Kable można zakopać: wykop rów łopatą (LPM), połóż w nim kabel i zasyp (PPM). Przysypany odcinek zostaje w ziemi
  i nie rusza się; ponowne kopanie w tym miejscu go odsłania. Zakopanego kabla nie da się zwinąć (R). Na placu stacji
  (utwardzony żwir) się nie kopie. Test: `BURY_TEST=1` z `--load` (rów pod przewodem 230 V w bazie).
- Ścianki szafy stacji są dla kabli szczelne: kable z urządzeń wychodzą tylko przez otwór drzwi (test: `ROPE_CHECK=1`
  zgłasza kable przechodzące przez ściankę; `SITE_TEST=3 SITE_STAY=cab AC_TEST=1` – przewód 230 V licznik → szafa).
- Kabel z bębna po wpięciu pierwszego końca sam się odcina i drugi koniec zostaje w ręce (nie trzeba wracać do bębna
  ani szukać końcówki). Test: `SITE_TEST=3 SITE_STAY=top FIBER_TEST=1` (światłowód RRU → BBU).
- Jumper RF (torba na podeście) i patchcord bierzesz za oba końce: po wpięciu pierwszego drugi zostaje w ręce, więc nie
  spada z podestu. G upuszcza oba. Test: `SITE_TEST=3 SITE_STAY=top FIBER_TEST=1 JUMPER_TEST=1`.
- Kabel wpięty dotąd tylko w RRU (światłowód, DC) po zejściu z podestu jest mocowany na trasie kablowej (pod podestem,
  drabinka kablowa) do wysokości montera – nie wisi luzem wzdłuż wieży i nie plącze się o podest.
- Kable wysoko nad ziemią (szczyt wieży) nie kolidują ze słupkami kolizji nóg wieży (były „nieskończenie wysokie” i
  rozciągały jumpery przy masztach). Jumper / patchcord za krótki między gniazdami sam się wydłuża (jumper do 3 m);
  po wczytaniu zapisu kable wszystkich stacji układają się od nowa. Test: `JUMPER_LOG=1` z `CLIMB_TEST=<n> --load`.
- Uchwyty radiolinii: na kratownicy rura stoi 36 cm od nogi najbliższej kierunkowi łącza i trzyma się jej dwoma krótkimi
  ramionami; na słupie i maszcie dachowym ramiona idą do trzonu. Kolejne radiolinie wiszą co 1,4 m w dół, z pominięciem
  wysokości zajętych przez najemców.
- Zużycie radiolinii: karta stanu przy stacji i program Stacje pokazują, ile Mbit/s idzie teraz przez radiolinię stacji i jaki to
  procent przepustowości; na stacji pośredniej osobno ruch własny i tranzyt ze stacji, których droga do bazy prowadzi przez nią
  (`linkUse`, `siteTraffic` – suma po stacjach równa się ruchowi łącza głównego). Test: `LINKUSE_TEST=<nr stacji>`.
- Zapchana radiolinia: ruch stacji obciąża wszystkie radiolinie na jej drodze do bazy. Gdy w szczycie któraś przekroczy
  przepustowość, sektory wszystkich stacji idących przez nią są przeciążone (blokady, odpływ klientów), a CZS wysyła pocztę
  od 85% zajętości (`linkJams`, `sectorLoads`).
- Kable radiolinii: od jednostki przy antenie po ramieniu uchwytu na drabinkę kablową (na słupie po obwodzie, na dachu w dół
  masztu), wieżą i mostkiem do szafy, na wolną część panelu DDF – na obu końcach łącza (stacja i baza). Zwykłe modele mają jeden
  kabel IF i uziemienie, modele w całości zewnętrzne (Wavence, 80 GHz) światłowód i osobne zasilanie. Układa je ekipa razem z
  radiolinią, gracz nic nie wpina; nie są zapisywane (liczone z listy łączy). Test: `LINK_CAM=<stacja, −1 baza>,<ujęcie 0–3>,<nr>`
  z `--slot`.
- Anteny wiszą 1,40 m nad podestem (wcześniej 1,05 m), więc między RRU a złączami anteny jest miejsce na kable. Jumper RRU ↔ antena
  układa się sam: pętla pod radiem, w górę bokiem obudowy i dopiero nad nią do złącza; kable jednego radia idą obok siebie.
  Wpięty obu końcami trzyma kształt (bez symulacji), po przełożeniu sprzętu i po wczytaniu starszego zapisu układa się od nowa.
  Test: `JUMPER_LOG=1` liczy też próbki kabla wewnątrz obudów („jumper kolizja”, ma być 0).
- Złącze jumpera siedzi na gnieździe: nakrętka zachodzi 26 mm na gwint (`RF_SEAT` w `station.cpp`), tak samo przy antenie, RRU i na
  sprzęcie najemców (ich jumpery i kable idą do prawdziwych portów modelu). W `build_antenna` rozstaw złączy omija napęd tiltu (RET)
  i siebie nawzajem. Test: `PORT_CAM=<stacja>,<urządzenie.port|tenantN>,<odległość>,<kąt>,<wysokość>` – zbliżenie na gniazdo.
- Pozwolenie na UMTS w paśmie 900 MHz (przetarg 2002 r., 2 × 5 MHz od 180 tys. zł) i radia UMTS 900 w Hurtowni (Ericsson RBS 3418
  UMTS 900 od 2002 r., Nokia Flexi FXDA od 2008 r.). UMTS 900 wymaga tego pozwolenia, GSM 900 – tylko licencji 900.
  UMTS 900 to osobna warstwa (kod pasma 9021): własna nazwa na karcie stacji, własny pomiar PEM, pojemność jak UMTS.
- Kable szafa ↔ RRU same się wydłużają (także przy wchodzeniu po drabinie) i po wpięciu obu końców same układają się
  na moście, drabince kablowej i pod podestem (do 80 m trasy).
- Ekipa TelMont po montażu radiolinii sama podpina ją w szafie: DDF → moduł transmisji → BBU. W programie Stacje można
  zaznaczyć „Ekipa wyposaży szafę i podłączy zasilanie” – dokłada brakujące BBU, prostownik, akumulatory i moduł transmisji
  (cena sprzętu + 2 800 zł robocizny) i układa kable zasilające (licznik → prostownik → BBU, akumulatory). Bez zmiany
  radiolinii to osobne zlecenie „prace w szafie” (1–2 dni). Zajęte gniazda ekipa zostawia. Test: `SITE_TEST=1 CREW_TEST=3`.
- **Siedziba firmy** (program Siedziba na komputerze, `game/office.cpp`): bazę można rozbudować. Każdy poziom można zamówić
  od razu, budowa trwa kilkanaście–kilkadziesiąt dni gry, a sieć w tym czasie działa (szafa i kable zostają na miejscu).

  | Poziom | Cena | Budowa | Utrzymanie | Przyrost klientów | Zlecenia i dojazd brygad | Monterzy |
  |---|---|---|---|---|---|---|
  | Blaszak | – | – | – | – | – | do 12 |
  | Pawilon biurowy | 85 000 zł | 12 dni | 1 500 zł/mies. | +5% | −5% czasu | do 16 |
  | Biuro murowane | 290 000 zł | 30 dni | 4 000 zł/mies. | +12% | −10% czasu | do 22 |
  | Siedziba główna (piętro) | 1 400 000 zł | 75 dni | 12 000 zł/mies. | +20% | −15% czasu | do 32 |

  Do środka wchodzi się przez rozsuwane drzwi albo bramę segmentową (E). Na elewacji jest podświetlany szyld z nazwą operatora,
  w ścianie – przepusty tam, gdzie wchodzą kable. Modele: `tools/blender/office_lib.py` (materiały, meble) i `office.py` (budynki,
  kolizje, podłogi → `office_meta.json`), scena w `blender/biuro.blend`. Światło lamp i nieba wypala do wierzchołków
  `office_export.py -- 1 2 3 czesci probki=256` (Cycles, ok. 6 min) i zapisuje `assets/office/`. Tekstury i grafiki: `tools/office_textures.py`.
  Test przejścia: `OFFICE_WALK="x,y;x,y"` (układ garażu).
- **Pracownicy (program Kadry)**: zatrudniasz monterów z ogłoszenia (3 kandydatów co miesiąc: monter, monter
  wysokościowy, brygadzista – tempo pracy 100/120/140%, pensja od ok. 2 100 zł w 2000 r., +4,5% rocznie; w kosztach
  pensja + 20% ZUS; zwolnienie = odprawa miesięczna). Zlecenie montażu: wybierasz stację, dla anten i RRU sektor
  (albo „auto”), opcjonalnie kable. Monterzy (do 4 wolnych) jadą niebieskim autem firmowym, zabierają sprzęt z placu
  stacji i z bazy, wieszają anteny (najpierw w sektorach bez anteny) i RRU (w sektorze z anteną, która ma wolną parę
  wejść na pasmo radia), montują urządzenia szafy i podłączają: CPRI do wolnego portu BBU, −48 V do wolnego wyjścia
  prostownika (kable układają na drabince), jumpery do anteny w tym samym sektorze (najpierw na tym samym maszcie),
  a w szafie DDF → transmisja → BBU, zasilanie i licznik. Na wieżę wchodzą co najmniej we dwóch (BHP), pracują
  w dni robocze 7–17; na stacji widać auto i monterów (na pomoście przy maszcie sektora, na dole przy szafie / drabinie).
  Po pracy raport w Poczcie (co zamontowali, ile kabli, czego zabrakło). Test: `STAFF_TEST=n` (z `--load`, n = stacja,
  0 = baza), `STAFF_SHOT=1` – praca w toku, `STAFF_SECTOR=k`.
- **Monterzy kupują sprzęt** (Kadry → „Monterzy kupią sprzęt”): tabela sektory × warstwy (GSM 900, GSM 1800,
  UMTS 2100, UMTS 900, później LTE – te, na które hurtownia ma teraz radio). Zielone „jest” = sektor już ma tę warstwę,
  „brak licencji” = nie da się zaznaczyć; kliknięcie nagłówka zaznacza pasmo we wszystkich sektorach. Monterzy biorą
  najtańsze dostępne RRU na każdą warstwę, liczą wolne pary wejść anten w sektorze (niskie / wysokie pasmo, najpierw
  dla radiów, które już wiszą) i w razie potrzeby dokupują antenę na wolny maszt (taką, która obejmie najwięcej
  zaznaczonych pasm, przy remisie najtańszą); opcjonalnie brakujące urządzenia szafy. Pokazują listę zakupów, koszt
  i uwagi (brak miejsca na RRU / antenę, więcej niż 9 RRU na prostownik). Sprzęt odbierają w hurtowni następnego dnia
  roboczego i wieszają w wybranych sektorach, potem kable. Test: `STAFF_TEST=n STAFF_BUY="UMTS:900,GSM:1800"`
  (`STAFF_MONEY=` – saldo, `PC_SHOT=1` – sam podgląd w Kadrach).
  Pod nagłówkami pasm wiersz „Radio” – kliknięcie zmienia model (marka) radia dla tego pasma: najtańszy albo kolejne
  modele z hurtowni (Nokia, Ericsson, Huawei…; podpowiedź z mocą i ceną po najechaniu). Przycisk „Anteny” – dobór
  automatyczny albo wybrany model (jeśli nie obsługuje któregoś pasma, monterzy dobierają inną i piszą o tym).
- **Światłowód układany przez monterów** (Kadry → „Światłowód”, skrót w programie Stacje): wybierasz stację, skąd idzie
  kabel (baza albo inna stacja), przepustowość (155 Mbit/s, 622 Mbit/s i 2,5 Gbit/s od początku; 1 Gbit/s od 2004,
  10 od 2008, 25 od 2017, 100 od 2018, 400 od 2023) i sposób: na słupach, w ziemi albo mieszany (przy ulicach w ziemi).
  Przed zleceniem widać trasę na mapce, długości, koszt, czas i opłatę miesięczną. Trasa idzie wzdłuż dróg: na istniejących
  słupach energetycznych, na nowych co ok. 47 m, w rowie, w rurze na boku mostu albo po ścianie bloku na dach. Trzeba
  2 wolnych monterów; pracują 7–17 w dni robocze i widać ich na trasie (minikoparka, otwarty rów, bęben, drabina, auto).
  Na końcu spawają włókna i podłączają szafę. Pojemności światłowodu i radiolinii sumują się; szybsze wkładki na tym samym
  kablu nie wymagają kopania. Kod: `engine/src/game/fiber.cpp`, modele `fib_*` w `tools/blender/towers.py`.
  Test: `FIB_TEST=stacja:skąd:model:sposób[:postęp]` (np. `2:base:fo_10g:2:0.5`; sposób 0 słupy, 1 ziemia, 2 mieszany;
  postęp 2 = gotowe), `FIB_CAM=ułamek trasy (−1 = miejsce pracy),odległość,kąt,wysokość`, `FIB_UI=1`, `FIB_SAVE=1`, `FIB_LOG=1`.
- **Internet światłowodowy do domów** (od 2006 r.; Kadry → „Do domów”, cennik w programie Oferta): wybierasz miejscowość
  i liczbę budynków (30 / 80 / 200 / wszystkie). Sieć wychodzi z bazy albo z najbliższej stacji ze światłowodem i idzie
  po słupach wzdłuż ulic; co kilka lokali, na skrzyżowaniach i na końcach odnóg na słupie wisi mufa. Monterzy (co najmniej
  2 wolnych) rozwieszają kabel i spawają włókna przy stoliku ze spawarką pod słupem. Domy przy gotowych mufach zamawiają
  internet jeszcze w trakcie budowy; wolni monterzy sami robią przyłącza (przełącznik w Ofercie) albo wysyłasz ich
  przyciskiem. Zamówienie bez przyłącza przepada po 45 dniach. Oferta: 3 pakiety z prędkością i ceną; im drożej względem
  rynku, tym mniej klientów. Ruch z domów obciąża światłowód stacji, z której wychodzi sieć, i łącze główne. Sieci widać
  na mapie zasięgu, przychód w Finansach. Kod: `engine/src/game/ftth.cpp`, wspólne z trasami do stacji `fiber_util.h`,
  model stolika `fib_spaw` w `tools/blender/towers.py`. Test: `FTTH_TEST=nr miejscowości:budynki[:postęp[:część klientów]]`
  (postęp 0–1, 2 = gotowe, −k,x = spawanie k-tej mufy), `FTTH_CAM=odległość,kąt,wysokość[,nr domu]`, `FTTH_DROPS=ułamek`,
  `FTTH_PC=13|12|6|4` (razem z `FTTH_TEST`), `FTTH_SAVE=1`.
  Dwa typy muf (Kadry → „Mufy”): czarne kopułowe albo białe skrzynki z drzwiczkami i zamkiem (`fib_skrzynka`), oba w środku kółka
  z zapasem kabla. Skrzynka kosztuje 60 zł więcej, ale przyłącza są w niej o 1/3 szybsze; w trakcie budowy można zamienić
  jeszcze niezrobione mufy na skrzynki. Test: `FTTH_BOX=1`, `FTTH_CAM=2,25,5.6,-2` (−2, −3… = kolejna mufa z bliska).
  Przyłącza wychodzą z mufy (pętla od spodu), idą po słupach pod głównym kablem i na słupie najbliżej domu skręcają do ściany
  (`muffOf`, `dropHook`, `dropSpan` w `fiber.cpp`). `FTTH_CAM=…,1000` + k = k-ty dom przy słupie bez mufy.
- **Łącza dla firm** (`engine/src/game/bizlink.cpp`; Oferta → „Łącza dla firm”): gdy działa pierwsza stacja, firmy z okolicy
  (sklepy, biura, przychodnie, spółdzielnie) same piszą z zamówieniem na łącze radiowe – z prędkością, ceną i opłatą za
  instalację z danego roku. Najwyżej 3 otwarte zamówienia naraz, na odpowiedź jest 45 dni. Wybierasz **stację (BTS)**, z której
  pójdzie radiolinia (lista pokazuje odległość, łącze stacji albo powód, dlaczego się nie da: wzniesienie, drzewo, budynek,
  brak miejsca), **model radiolinii** i **kto montuje**:
  - *monterzy* – dwie osoby: antena na wieży, maszt i antena na firmie, ustawienie na sygnał;
  - *osobiście* – krok po kroku (`engine/src/game/bizwork.cpp`; na miejscu widać listę kroków i znacznik następnego):
    1. **wieża**: weź zestaw spod drabiny, przykręć wysięgnik (2 m i więcej pod pomostem, pracuje się z drabiny), powieś antenę,
       podłącz kable do radia, zejdź z nimi na dół i wepnij je w otwartej szafie;
    2. **firma**: postaw drabinę (W/S – góra, dół), przywierć dwa uchwyty, wsuń maszt, powieś antenę, podłącz kable, na dole
       przywierć skrzynkę i podłącz w niej kabel radia, zasilanie i sieć (do budynku kabel wchodzi już sam);
    3. znów na drabinie ustaw antenę kółkiem myszy na najsilniejszy sygnał i zatwierdź E.
    Praca wiertarką i kluczem: przytrzymaj E, patrząc na element; kable: samo E. Kolejność końców jest dowolna, ale na sygnał ustawia
    się dopiero, gdy wieża jest gotowa. Postęp jest w zapisie (`step`), a niedokończony montaż można oddać monterom.
  Firma płaci co miesiąc, jej ruch idzie przez łącze stacji i łącze główne. Montaż po 45 dniach: bez opłaty za instalację,
  po 75 firma rezygnuje. Awaria: nie płaci, po 3 tygodniach rozwiązuje umowę. Po końcu umowy przedłuża ją po cenie rynkowej.
  Modele masztu, drabiny, skrzynki (z otwieranymi drzwiami) i narzędzi: `rl_firma_*`, `rl_wiertarka`, `rl_klucz` w `tools/blender/radiolinie.py`. Test: `BIZ_TEST=<stacja, −1 baza>:<0
  zamówienie, 1 ja, 2 monterzy, 3 działa>[:etap]`, `BIZ_CAM=<0–5>[:nr[:kąt[:odległość]]]`, `BIZ_AUTO=1` (montaż przechodzi się
  sam), `BIZ_STOP=n<krok>|f<krok>` (zatrzymanie na kroku wieży / firmy), `BIZ_HALF=1` (w połowie pracy), `BIZ_STEP=ns:np:fs:fp`.
- **Hurt dla operatorów** (Oferta → „Hurt dla operatorów”): konkurenci sprzedają internet na naszym światłowodzie i płacą
  miesięcznie za linię. Ustawiasz stawkę i wysyłasz ofertę albo czekasz, aż sami zapytają. Każdy operator ma swój próg
  wielkości sieci (30 / 80 / 120 / 250 lokali) i najwyższą stawkę; za drogą ofertę odrzuca i proponuje swoją (ważna 30 dni).
  Umowa na 2 lata, potem przedłużenie albo koniec, jeśli stawka jest już za wysoka; wypowiedzenie 90 dni. Przyłącza robią nasi
  monterzy (operator płaci 150 zł za uruchomienie). Ruch hurtowy nie obciąża łącza głównego, tylko światłowód stacji.
  Test: `FTTH_HURT=stawka` (ujemna: od razu z klientami), `FTTH_TAB=1` (zakładka hurtu), `PC_CLICK="napis|napis"` (naciska
  kolejne przyciski na ekranie komputera).
- **Duże stacje – szafa z miejscami rozszerzeń**: nad modułem transmisji są miejsca na drugi i trzeci prostownik
  i drugą i trzecią BBU. Prostownik ma 12 wyjść −48 V (RRU 1–12), BBU 12 portów CPRI – razem do 36 RRU (np. wieża
  80 m: 9 sektorów × 3 pasma = 27 RRU). Każda BBU dostaje E1 z modułu transmisji (wyjścia E1 1–3) i zasilanie
  z prostownika; prostowniki 2 i 3 biorą 230 V z dodatkowych gniazd licznika (`meter.ac2`, `meter.ac3`) albo
  rozdzielnicy w garażu (`panel.ac2`, `panel.ac3`). RRU nadaje, gdy jego prostownik ma prąd, a jego BBU zasilanie
  i transmisję. Monterzy przy zakupach liczą, ile BBU i prostowników potrzeba, i dokupują je; puste miejsca
  rozszerzeń nie liczą się jako braki w karcie stacji.
- **LTE 2600 TDD** (2570–2620 MHz, kod pasma 2595): osobna rezerwacja, przetargi 21.05–15.10.2009 (jak w rzeczywistości) i drugi, wymyślony,
  4.11.2013–28.02.2014. Bloki 20 / 30 / 50 MHz to jeden kanał na oba kierunki (25 MHz TDD ≈ 2 × 20 MHz FDD). Zwycięzca przez 3 lata oddaje
  20% pojemności na bezpłatny internet (`freeNetUntil`). Radia: Huawei RRU3256 (4T4R), Alcatel-Lucent RRH8x20 (8T8R), Huawei AAU5639w (64T64R, 2019);
  antena musi sięgać 2690 MHz.
- **Podział 900 MHz** (UKE, trzecia zakładka; refarming): rezerwacja 900 MHz to jedna pula dla GSM, UMTS (tylko z pozwoleniem UMTS 900) i LTE
  (od 2016 r.). Kanał UMTS 0 / 4,2 / 5 / 10 MHz, LTE 0 / 3 / 5 / 10 MHz, reszta dla GSM. Domyślnie UMTS 5 MHz, gdy jest pozwolenie, LTE 0. Zmiana
  wchodzi najbliższej nocy o 2:00 (`split900New_`, `split900At_`, zapis `market.split900`). GSM: na sektor nadaje najwyżej 0,8 TRX na MHz
  (`gsmTrx`), UMTS i LTE skalują się szerokością kanału (`specMul`). Warstwa bez pasma milczy (`bandOff`). LTE 900 to osobna warstwa
  (kod 9004, własny PEM), radia: RRU3936, RRUS 12 B8, FXDB (2016), Radio 2217 B8 (2017), RRU5905 (2019).
  Test: `SPLIT900=<umts>,<lte>` z `--slot`, `SPLIT900_SAVE=1` – zapis po zmianie.
- **Radia GSM + LTE 900 w jednej skrzynce** (`tech2` w katalogu, druga warstwa liczona w `computeNetwork`): Huawei RRU3936 i Ericsson RRUS 12 B8
  (2016), Nokia Flexi FXDB (2016), Huawei RRU5905 (2019). W Kadrach to kolumna „GSM+LTE 900” (skrót „G+L 900”): gdy w sektorze wisi stare radio
  GSM 900, monterzy zdejmują je na plac stacji i w to samo miejsce, na tych samych wejściach anteny, wieszają nowe (`swapSlot`). Stare radio
  odkupuje Hurtownia (Zwroty). LTE 900 wymaga podziału 900 MHz i osobnego zgłoszenia PEM. Test: `STAFF_TEST=<stacja> STAFF_BUY=GSM+LTE:900`.
- **Dokładne modele radii** (`tools/blender/radia.py`, scena `blender/radia.blend`, paczka `assets/radia/` wspólna dla wszystkich map): RRU3936,
  RRU5905, RRUS 12 i Flexi 3TX w prawdziwych wymiarach (4,8–12,6 tys. trójkątów). RRUS 12, RRU5905 i Flexi według zdjęć, RRU3936 według wymiarów
  z dokumentacji. Od 12 m rysuje się wersja uproszczona `_l` (ok. 800 trójkątów). Eksport: polecenie w nagłówku skryptu, map nie trzeba generować
  od nowa. Test: `RADIO_LOD=<m>` zmienia odległość podmiany.
- **Dokładne modele anten** (`tools/blender/anteny.py`, scena `blender/anteny.blend`, paczka `assets/anteny/` wspólna dla wszystkich map): 41 modeli – 30 anten
  biernych i 11 aktywnych, 3,8–16,6 tys. trójkątów, od 12 m uproszczona wersja `_l`. Rozkład gniazd z rysunków i zdjęć producentów (Kathrein 800 10692, Huawei
  ATR4518R11, NNHH-65C-R4, APXVBL26B2), pozostałe według tej samej serii. Złącza 7/16 DIN albo 4.3-10, kolory pasm, AISG, silniki i pokrętła tiltu, obejmy 42–115 mm.
  Anteny dłuższe niż maszt mają przedłużkę rury. Bez potwierdzonych wymiarów: MetaAAU (jak AAU5613), AIR 3268 / 3255 (z objętości 23 l), 800 10302, AIR 21, wysokość
  APXVBB4L20B. Dookólna 736 347 ma w grze dwa złącza zamiast jednego (radio ma dwa tory). Nazwy w Hurtowni odpowiadają wymiarom i liczbie portów; identyfikatory i porty bez zmian, więc stare zapisy działają.
- **Poczta**: przycisk „Przeczytaj wszystkie”, licznik nieprzeczytanych i przewijanie listy (kółko, strzałki, pasek), więc starsze listy też da się otworzyć.
- **Kto ma jakie bloki** (UKE, druga zakładka): pasek każdego pasma z blokami naszymi, konkurencji i wolnymi (`bandMap`). Podział jest liczony,
  nie zapisywany: nasze zakresy z zapisu, reszta z rozstrzygniętych przetargów wg wag operatorów. Test: `BANDS_LOG=1`.
- **Hurtownia**: lista ma filtry pasm (LTE 2600 FDD i TDD osobno) i przewijanie, a przy radiu widać, czy jest na nie rezerwacja. Zakładka
  **Zwroty** odkupuje niezamontowany sprzęt za 80% dzisiejszej ceny (40% za modele wycofane). Test: `RETURN_TEST=<model>`, z `LINKUSE_TEST=-1`
  także `PC_APP`, `PC_TAB`, `PC_FILTER`, `PC_SCROLL`.
- **Dokładne modele radiolinii** (`tools/blender/radiolinie.py`, scena `blender/radiolinie.blend`, paczka `assets/radiolinie/` wspólna dla wszystkich map):
  9 zestawów antena + jednostka + uchwyt według katalogów. Jednostki: Ericsson RAU1 (411 × 326 × 144 mm), RAU2 (321 × 260 × 97), MINI-LINK 6352
  (321 × 259 × 108), Nokia FlexiHopper (230 × 210 × 170), Nokia UBT (240 × 220 × 80), Huawei XMC-2 (222 × 222 × 75), RTN 380 (320 × 265 × 73).
  Anteny: Andrew VHLP2 (Ø 658 mm), Andrew VHLP4 (Ø 1291 mm, bęben 748 mm, zastrzał), Nokia 0,3 m (Ø 390 mm). Bez potwierdzonego rysunku: dokładna
  średnica anten Ericsson 0,3 / 0,6 m, antena 0,3 m przy Wavence, a UBT-SA ma wymiary UBT-S.
  Antena wisi obok rury (272–407 mm od osi), dlatego każdy model ma wersję „_lewa”: gra wybiera stronę dalszą od wieży, a na słupach także od drabiny
  i kabli. Kable wychodzą z gniazd modelu: `if` + `gnd` albo `opt` + `dc`. Dalej niż 12 m od kamery rysowana jest wersja „_l”.
  Test: `LINK_CAM=<stacja>,<kąt ≥ 10°>,<nr>` pokazuje antenę pod dowolnym kątem i wypisuje kolizje radiolinii na wszystkich stacjach.
  Zapis: `flatpak run org.blender.Blender -b --factory-startup --python $PWD/tools/blender/radiolinie.py -- eksport`
- **Druga radiolinia** (program Stacje, wiersz „Druga”): do tej samej stacji przepustowości się sumują (2 × 600 = 1200 Mbit/s), do innej ruch
  dzieli się na dwie drogi proporcjonalnie do przepustowości (`linkFrac`, `linkJams`). Drugie anteny wiszą pod wszystkimi pierwszymi, na maszcie
  dachowym po przeciwnej stronie. Nie da się zlecić przęsła bez widoczności ani zrobić pętli. Test: `LINK2_TEST=<stacja>[:<cel>]`, `LINK2_SAVE=1`.
- **Łącze główne**: pakiety do 1 Gbit/s (2011), 2 × 1 i 4 × 1 Gbit/s (2012), 10 (2013), 20 (2014), 40 (2016), 100 (2019) i 400 Gbit/s (2024).
  Lista w programie Finanse pomija pakiety dużo mniejsze od obecnego.
- **Bloki w przetargach**: w każdym przetargu jest kilka bloków o różnej szerokości (np. 1800 MHz: 2 × 5 / 10 / 15 / 20 MHz,
  3,6 GHz: 60 / 80 / 100 / 120 MHz). Im wyższa oferta, tym lepszy blok: więcej MHz i czystsza część pasma. Kliknięcie bloku w
  programie UKE podpowiada kwotę, przy każdym widać cenę wywoławczą i szansę. Pojemność GSM / UMTS / LTE / 5G rośnie z liczbą MHz
  względem standardowej rezerwacji (2 × 10 MHz, UMTS 2100: 2 × 15, UMTS 900: 2 × 5, 2600: 2 × 20, 3,6 GHz: 100), blok zakłócany
  daje −8%, czysty +8%; szersze pasmo wymaga też szybszej radiolinii. Program UKE pokazuje posiadane MHz w każdym pasmie.
  Dodatkowe bloki do posiadanych pasm: 1800 MHz (2013), 2100 MHz (2017), 3,6 GHz (2025). Starsze zapisy mają rezerwacje standardowe.
  Test: `AUCTION_TEST=ext1800:600000:1400000` z `--slot` (wynik dla każdej kwoty; `AUCTION_OPEN=950000` – otwarte okno,
  `AUCTION_WON=1` – zostaw wygraną i zapisz, tylko na kopii zapisu!).
- Przetargi na częstotliwości: złożenie oferty blokuje jej kwotę na koncie (wadium), przy przegranej kwota wraca.
  Wygrana bez pokrycia (stare zapisy) daje 30 dni na wpłatę (program UKE → „Zapłać”). Stary zapis, w którym najwyższa
  oferta przegrała tylko przez brak środków, jest po wczytaniu rozpatrywany ponownie („Korekta wyniku”).
- **Bank** (komputer): kredyt obrotowy Banku Wilga S.A. – 50 tys. zł do limitu (2 mln zł + 5 000 zł za abonenta
  + 500 tys. zł za każdą zbudowaną stację, łącznie najwyżej 10 mln zł zadłużenia; do 10 kredytów naraz), 12/24/36/60 mies., oprocentowanie jak w danym roku
  (19,5% w 2000 r., ~5,5% w latach 2013–2020), prowizja 1,5%. Rata annuitetowa pobierana 1. dnia miesiąca; „Spłać
  całość” bez dodatkowych opłat. Ujemne saldo obciążane odsetkami od debetu (24% rocznie).
- **Reklama** (komputer): kampanie Agencji Kreator (ulotki, billboardy, prasa, radio, TV regionalna, „telefon za 1 zł”,
  od 2004 internet, od 2010 media społecznościowe). Podnoszą rozpoznawalność marki (Finanse), a ta zwiększa udział
  w nowych umowach (do ×2,2) i przyspiesza przyrost klientów; po kampanii wygasa (~4 mies.). Działa tylko w zasięgu.
  Test: `ECON_TEST=1` z `--load` (kredyt + rok kampanii; `ECON_TEST=0` – bez).
- **Obciążenie sieci**: abonenci rozkładają się po sektorach jak mieszkańcy w zasięgu (najsilniejszy sygnał),
  25 mErl na abonenta w godzinie szczytu, dobowy profil ruchu (szczyt 17–20). Pojemność sektora z Erlang B (2% blokad)
  z liczby kanałów TRX. Widać to na karcie stacji (ruch teraz), w programie Stacje (teraz i w szczycie) i w Finansach.
  Sektor przeciążony w szczycie blokuje połączenia, a część klientów odchodzi. Mail z ostrzeżeniem przychodzi od 85%.
  Test: `LOAD_LOG=1`.
- **Konkurencja**: Polfon, Telwira, Centra GSM (od 2007 r. też Fala Mobile) stawiają z czasem wieże przy miejscowościach
  (wieża, ogrodzony plac, szafa, anteny). Są na mapie zasięgu. W miejscowości bez konkurencji zdobywamy więcej nowych
  umów (×1,3), przy czterech sieciach mniej (×0,72). Test: `RIVAL_LOG=1` wypisuje rozmieszczenie.
- **Wiadomości** (komputer): serwis „Telekom Dziś” – wydarzenia branżowe 2000–2020, nowe stacje konkurencji, umowy
  kolokacji, nasze wyniki.
- **Kolokacja**: operatorzy przysyłają oferty najmu miejsca na naszych wieżach z działek (kratowa: 2 miejsca, maszt: 1).
  Odpowiedź w programie Stacje („Przyjmij” / „Odrzuć”, ważna 30 dni). Ekipa operatora przyjeżdża białym Iveco za 4–10
  dni, przez dwa dni robocze stawia własną szafę w tylnym rogu placu i trzy anteny niżej na wieży. Potem płaci czynsz
  (od 2 800 zł/mies. w 2000 r.) i jednorazową opłatę za przyłączenie. Najemca wzmacnia jednak konkurencję w tej
  miejscowości. Test: `SITE_TEST=1 TENANT_TEST=0|1|2` (oferta / ekipa montuje / działa).
- **Rozbudowa sektorów**: na każdej wieży (baza i wieże z katalogu) sektor ma dwa maszty obok siebie. Na pierwszym jest
  antena i 2 RRU (`secN_ant`, `secN_rru`, `secN_rru2`), na drugim druga antena i 2 kolejne RRU (`secN_ant2`, `secN_rru3`,
  `secN_rru4`). Każde RRU nadaje przez antenę, do której prowadzą jego jumpery (zysk i tilt tej anteny). BBU ma 12 gniazd
  CPRI (0–6 górny rząd, 7–11 dolny), a prostownik 9 wyjść −48 V dla RRU – starczy na 3 pasma (np. GSM 900, DCS 1800,
  UMTS) w 3 sektorach. Kable ułożone do gniazd, które zmieniły miejsce, po wczytaniu układają się od nowa. Test: `SITE_TEST=3 MULTI_TEST=1` (druga antena + RRU w sektorze A).
- Plac stacji na pochyłym terenie: płyta placu jest w fizyce pełnym blokiem z 2,5-metrowym podjazdem dookoła, więc
  da się wejść przez bramę z niższego terenu (wcześniej próg ~0,4 m blokował wejście na plac, do szafy i na drabinę).
  Test: `WALK_IN=<nr stacji od 0>` z `--load` (gracz idzie z bramy do wieży), `YARD_TEST=1` (mapa kolizji placów).
- Rozwój miejscowości: domy z planu mapy powstają 3× szybciej, a mieszkańców przybywa ~2% rocznie (do +60%).
- Drugi przetarg UMTS (2004 r., czwarta rezerwacja) dla tych, którzy nie wygrali pierwszego. Przetarg na pasmo,
  które już mamy, nie jest pokazywany.
- **Łącze główne NordaNet** (baza → sieć szkieletowa) przenosi ruch całej sieci: rozmowy (16 kbit/s na zajęty kanał
  +25%) i dane na abonenta rosnące z latami (CSD, GPRS/EDGE, od UMTS i LTE dużo więcej). Pakiety w Finansach:
  E1 2 Mbit/s (9 800 zł/mies.), 2×E1, 4×E1, 8×E1 16 Mbit/s, od 2001 r. E3 34 Mbit/s, od 2002 r. STM-1 155 Mbit/s,
  od 2007 r. Ethernet 100 Mbit/s, od 2011 r. 1 Gbit/s, od 2018 r. 10 Gbit/s. Dane 3G/4G liczone tylko dla części klientów
  z takimi telefonami (3G: 4% w 2002 r., +7 pkt rocznie; 4G: 5% w 2011 r., +9 pkt rocznie). Zmiana pakietu: 5 000 zł, przełączenie w 3 dni. Od 85% w szczycie przychodzi mail.
  Przeciążone łącze gubi ruch i klienci odchodzą.
- **Dachy bloków**: w programie Działki są dachy 7 bloków w Radomierzu (spółdzielnie/wspólnoty, ok. 2 400–3 400 zł/mies.).
  Na dachu stawia się „Stację dachową” (Hurtownia → Wieże i maszty): rury antenowe przykręcone wspornikami do attyki
  przy krawędzi dachu (po dwie na sektor), maszt radiolinii na stojaku balastowym, balustrada, drabina z koszem na tylnej ścianie, wysięgnik wciągarki, koryta kablowe, bębny,
  licznik i szafa – wszystko działa jak na wieży (montaż sprzętu, kable, PEM). PEM dla dachu liczony dla balkonów
  sąsiednich bloków (~30 m). Test: `SITE_TEST=3 SITE_TOWER=tower_roof6 SITE_STAY=cab|top|ladder`.
- Naprawione zawieszenie gry (np. po „Zleć budowę”): skracanie za długich napisów w programach na komputerze wpadało
  w nieskończoną pętlę. Test: `ORDER_LOAD=<wieża> ORDER_PC=1` z `--load`.
- Dach bloku ma zabezpieczenie przed spadnięciem (gracz wypchnięty za krawędź wraca za balustradę), a trzymany kabel
  nie ściąga montera, gdy ten jest wysoko (podest, dach). Test: `CLIMB_REAL=<nr stacji> [CLIMB_WALK=<yaw>] [ROOF_SHOVE=1]`
  z `--load` (prawdziwe wspinanie po drabinie).
- E / spacja na górze drabiny przenosi na podest / dach (wcześniej puszczało drabinę – na dachu bloku spadało się 16 m).
- **Oferta** (komputer): obok abonamentu można uruchomić ofertę **na kartę** (180 000 zł, wdrożenie platformy i
  dystrybucji starterów 14 dni). Karta poszerza rynek (×1,22–1,45 nowych umów zależnie od cennika), część nowych klientów
  wybiera kartę zamiast abonamentu; przychód z karty ok. 42% abonamentu (cennik tani 85%, drogi 120%), rotacja ~2%/mies.
  W symulacji roku (cennik standardowy) ok. +20% klientów i ok. +155 tys. zł. Test: `PREPAID=0|1|2 ECON_TEST=0` z `--load`.
- **Wieża kratowa 80 m (9 sektorów)**: czworoboczna, ocynkowana, szeroka stopa (10 m) mocno zwężająca
  się do ~22 m, dalej smukły trzon; wystające spoczniki z barierkami na 30/37/43/49 m (na 43 m talerze radiolinii),
  pomost roboczy na 56 m z 9 masztami sektorowymi (po dwie rury), nad nim trzon kratowy z „klatkami” do 80 m,
  iglica i lampy przeszkodowe. Drabina i koryto kablowe w stopie idą pionowo środkiem wieży (wejście przez otwór
  w dolnym panelu ściany), wyżej po ścianie; plac 18 × 18 m; 640 000 zł, ok. 70 dni. Stacje obsługują do 9
  sektorów (A–I) – karta stacji, Stacje, PEM i obciążenie liczą tyle sektorów, ile masztów ma wieża.
- **Kolokacja u konkurencji** (Działki → „Wieże konkurencji”): wniosek o miejsce na wieży innego operatora, odpowiedź
  w 5–10 dni, potem nasza stacja na jego placu – szafa w wolnym rogu, sprzęt na drugich rurach masztów (pierwsze zajmują
  jego anteny), brama na klucz, czynsz ok. 3 400 zł/mies. (maszt 80%). Test: `COLO_TEST=1 [COLO_GATE=1 WALK_IN=0]`.
- Szafa na placu ma kolizję prostokątną, taką jak jej obrys (jak w bazie), więc przed frontem da się stanąć i wpinać kable.

## Nowe stacje na działkach: plac, ogrodzenie, paka Iveco

- Wieża na działce stoi na żwirowym placu z ogrodzeniem z siatki (brama, drut kolczasty, tabliczka ostrzegawcza),
  z szafą telekomunikacyjną (klimatyzator), mostem kablowym do wieży i licznikiem przy bramie. Plac powstaje
  w połowie budowy, wieża po odbiorze. Ogrodzenie i szafa blokują przejście.
- **Paka Iveco**: otwórz tylne albo przesuwne drzwi i wejdź do środka. Karton upuszczony (G) na pace zostaje
  na podłodze i jedzie razem z autem; podnosisz go jak zwykle (E).
- Kurier wjeżdża łukiem w bramę, a po wyładunku wyjeżdża tyłem na jezdnię i odjeżdża przodem (bez zawracania na placu).
  Ekipa PEM parkuje na poboczu przed bazą.
- Miejscowości rosną: przy drogach na obrzeżach z biegiem lat (do ~2030) przybywa domów i bloków, a z nimi
  mieszkańców w zasięgu. Klienci przybywają co godzinę gry; udział w rynku rośnie stale (~13% po roku, ~28% po 5 latach).
- Drogi: bez krótkich kikutów i zdublowanych jezdni obok dróg głównych, uliczki we wsiach odchodzą prostopadle
  od drogi głównej, mosty mają płytę z gzymsami, bariery i filary.

## Świat i ekonomia (2000 →)

- **Czas**: 1× = minuta gry na sekundę (doba = 24 min), 2× = 10 min/s, 3× = godzina/s, 4× = 6 godzin/s (doba w 4 s –
  do czekania na budowę wieży, montaż i pomiary PEM). Słońce liczone dla Polski
  (51,4°N, czas letni), noc z gwiazdami i księżycem, pory roku (jesienne i opadające liście, śnieg zimą),
  pogoda zmienia się co kilka godzin (deszcz, śnieg, mgła, wiatr), nawierzchnie mokną, śnieg narasta i topnieje.
  **L** – latarka.
- **Zasięg**: bilans łącza GSM/UMTS/LTE (moc, zysk anteny, charakterystyka 65°, tilt), Okumura-Hata / COST-231
  z otoczeniem (miasto, wieś, las, pola) i dyfrakcją na wzgórzach. „Zasięg” w pasku = % mapy z dobrym
  sygnałem w budynkach.
- **Klienci** przybywają stopniowo (nasycenie rynku w Polsce w danym roku, udział nowego operatora),
  limit to pojemność sieci (TRX → Erlang B). Codziennie wpływy z abonamentów, koszty (łącze E1, prąd, dzierżawy),
  rozliczenie 1. dnia miesiąca.
- **Komputer w biurze** (E): Hurtownia (realne modele Kathrein, Nokia, Ericsson, Huawei – pojawiają się
  i znikają z rynku wg lat), Działki (dzierżawa pod stacje), UKE (przetargi: 1800 MHz i UMTS w 2000, LTE 800/2600
  w 2015, 3,6 GHz w 2023, 700 MHz w 2024), Finanse, Poczta, Mapa zasięgu.
- **Kurier** (białe Iveco Daily III) dowozi zamówienia pod bramę. **Nasze niebieskie Iveco** stoi na placu:
  E przy drzwiach kierowcy – wsiądź, W/S gaz/hamulec, A/D skręt, Spacja ręczny, H klakson, **C** – kamera
  z kabiny / zza auta, E wysiądź;
  drzwi przesuwne i tylne otwiera się E.
- Na każdym maszcie jest miejsce na antenę i dwa RRU (dwa pasma). Pasmo radia musi mieścić się w zakresie
  wejścia anteny i trzeba mieć na nie licencję.
- **Dźwięk**: otoczenie zależne od pory dnia i pogody, kroki zależne od podłoża, drabina, wciągarka, drzwi,
  silnik diesla. Dźwięki generuje `python3 tools/make_sounds.py`.
- **Gleba 3D**: teren odkształca się naprawdę (siatka co 12,5 cm w miejscach śladów) – koleiny z wałami ziemi,
  ślady stóp w błocie i śniegu, przygnieciona trawa; koła i nogi stoją w zagłębieniach.
- **Błoto**: po deszczu (i w roztopy) pola i łąki mokną – koła żłobią koleiny, które wypełnia woda, auto się
  zapada i może się zakopać. Wyjazd: bujanie (W i S na zmianę) albo **P** – pomoc drogowa (450 zł, 1,5 h).
  Asfalt i żwir placu nie rozmiękają; koleiny wygładzają się, gdy ziemia wyschnie. Na płaskim terenie tworzą się kałuże.
- **Dźwięki** w większości z prawdziwych nagrań CC0 (lista: assets/sounds/CREDITS.txt), konwerter: `build/sndconv`.
- Podgląd modelu Iveco w Blenderze: `exec(open('tools/blender/van_preview.py').read())`.

## Zapisy gry

- Każda sieć ma własny plik w `~/.config/operator/` (`save.json`, `save_2.json`…). Nowa gra zawsze tworzy nowy plik,
  więc nie kasuje poprzedniej. Gra zapisuje się sama co minutę i przy wyjściu.
- Menu: **Kontynuuj** (ostatnio grana sieć), **Nowa gra**, **Wczytaj grę**; w pauzie także „Zapisz jako nowy”.
- Zmiana sieci lub mapy zapisuje bieżącą grę i uruchamia program ponownie. Usunięte zapisy trafiają do folderu
  `usuniete`, uszkodzony plik jest oznaczony na liście.
- Uruchamianie: `--load`, `--slot save_2.json`, `--new-era 0|1|2 --new-name "Nazwa" --map map03 [--no-rivals]`.
  Testy: `SLOT_TEST=save.json`, `SAVES_SHOT=1`.

## Wydajność

- Rozdzielczość 3D dopasowuje się sama do karty (interfejs zostaje ostry), dalekie drzewa i drobne części mają prostsze
  modele, modele i drogi poza kadrem nie są rysowane, cienie i kable liczą się tylko po zmianie, a zasięg w tle.
- Pomiar: `BENCH=1 ./build/operator --load --shot x.png --frames 100000 --size 1920x1048` (na kopii zapisu, z innym `HOME`);
  `BENCH_ONLY`, `BENCH_LEN`, `BENCH_SPEED`, `BENCH_SHOTS=folder`.
- Intel UHD (i3-1215U), 1920×1048, 25.12.2026: `map01` z zapisem gry 23–42 FPS, `map02`–`map04` (nowa gra, rok 2012) 34–45 FPS.

## Nowa gra: era startu i nazwa sieci

- Menu → **Nowa gra** otwiera okno: wpisujesz nazwę swojej sieci (do 24 znaków, widać ją w pasku gry
  i w wiadomościach branżowych) i wybierasz erę startu:
  - **GSM – marzec 2000**: rezerwacja GSM 900, 1 mln zł, łącze E1, w garażu Kathrein 742 264 + Nokia MetroSite 900,
  - **UMTS – styczeń 2006**: rezerwacje 900 / 1800 / 2100, 2,5 mln zł, 4 × E1, w garażu Ericsson RBS 3418 (UMTS 2100),
  - **LTE – styczeń 2013**: rezerwacje 900 / 1800 / 2100 i UMTS 900, 4 mln zł, Ethernet 100 Mbit/s, w garażu
    Kathrein 800 10665 + Huawei RRU3971 (LTE 1800); aukcje LTE 800 / 2600 w 2015 r.
- **Graj bez konkurencji** (pole obok nazwy): nie ma innych operatorów, ich wież, najemców ani hurtu. Pasmo kupujesz za cenę
  wywoławczą, wynik jest od razu, a przetargi – także sprzed daty startu – czekają bez terminu. Zapis to pamięta (`solo`).
- Przetargi sprzed daty startu są zamknięte (bez zaległej poczty), wiadomości z przeszłości lądują w archiwum jako
  przeczytane, hurtownia ma sprzęt z danego roku, miejscowości i wieże konkurencji są takie jak w tym roku, a intro
  i poradnik mówią o technologii ery (w UMTS / LTE jumpery idą do niebieskich wejść 1710–2690 MHz).
- LTE 1800 to osobna warstwa (kod 1804) – nie myli się z GSM 1800 (nazwa, pomiar PEM).
- Zapis pamięta nazwę, erę i modele sprzętu startowego. Test: `ERA=0|1|2 OP_NAME="…"`, `ERA_LOG=1`, `NEWGAME_SHOT=1`.

## Modele anten i RRU

- Anteny: radom z profilu z zaokrąglonym frontem, zaślepki z fazą, przetłoczenia, tabliczka marki i znamionowa,
  tylne listwy ze śrubami, dolny uchwyt stały i górny z zestawem do pochylania (sektory ze skalą, sworzeń),
  złącza 7/16 DIN z kołnierzami i pierścieniami pasm, napęd RET z gniazdem AISG (anteny z RET), zacisk uziemienia.
- RRU: odlew z zaokrąglonymi krawędziami, radiator z pionowych żeber (front i boki), pokrywa w kolorze producenta
  (Huawei – biała, Ericsson – czarna), uchwyt do noszenia, płyta montażowa z obejmami, panel złącz (RF, SFP w osłonie,
  dławnica DC, uziemienie), dioda; starsze radia (Nokia MetroSite, Ericsson RBS 2111) jako szafki z drzwiami,
  zamkiem, żaluzjami i daszkiem.

## Sprzęt co roku: anteny wieloportowe, MIMO, anteny aktywne 5G

- Hurtownia ma ponad 80 anten i radiów z latami sprzedaży 2000–2038 – co rok–dwa nowości (Kathrein, CommScope/Andrew, RFS, Huawei,
  Ericsson, Nokia): od Kathrein 739 623 i Nokia MetroSite, przez RRUS 01/11, Flexi, RRU3804/3936/3929, anteny 6-, 8-
  i 12-portowe (Kathrein 800 10692, CommScope NNHH, Ericsson Antenna 4002, Huawei ASI4518R10, RFS APXVBB4L20B), radia 4T4R
  (Radio 4449/4419/4466, AirScale AHFIB, RRU5258, RRU5904w) i 8T8R (RRU5909), po 5G NR 700 (Radio 4480, AirScale
  Pandion) i anteny aktywne massive MIMO 32T32R / 64T64R w paśmie 3,6 GHz (Huawei AAU5613/5636/MetaAAU, Ericsson AIR
  6449/3268/3255, Nokia Habrok). W hurtowni widać liczbę portów anteny i liczbę torów radia (2T2R, 4T4R, 64T64R AAU).
- Grudzień 2026: 33 kolejne pozycje, m.in. Kathrein 739 624, 742 212, 742 265, 800 10302 i dookólna 736 347, Huawei ADU/ATR/ASI,
  CommScope/Andrew NNVV, RRV4, HBXX, DBXNH, trzy anteny RFS, radia Huawei, Ericsson, Nokia i ZTE, AIR 6488/6419/21.
  Większość wymiarów pochodzi z kart katalogowych; Radio 2219, AHHB, AIR 6419 i AIR 21 są częściowo oszacowane.
- **MIMO w sieci**: radio 4T4R / 8T8R ma 4 / 8 gniazd RF; liczą się tory podłączone jumperami do wejść anteny na pasmo
  radia (2 → 2T2R, 4 → 4T4R…). Pojemność LTE / NR: 4T4R ×1,6, 8T8R ×2, 32T32R ×3,2, 64T64R ×3,8 (względem 2T2R),
  4T4R / 8T8R dodają też 1,5 / 2,5 dB mocy. Karta stacji pokazuje np. „LTE 1800 4T4R + 5G NR 3,6 GHz 64T64R”.
- **Antena aktywna (AAU)**: radio z anteną w jednej obudowie, wisi w miejscu RRU, ma tylko światłowód i zasilanie –
  bez jumperów i osobnej anteny; zysk anteny wbudowany (23–27 dBi).
- **5G NR**: pasma 3,6 GHz (aukcja 2023) i 700 MHz (aukcja 2024); pojemność ok. 4 200 abonentów na nośną 3,6 GHz,
  ruch danych 5G od ok. 2021 r.
- Monterzy: podłączają tyle jumperów, ile torów ma radio (do anteny z największą liczbą wolnych wejść, najpierw na tym
  samym maszcie), a jeśli wejść brakuje, piszą „działa jako 2T2R”. Planer zakupów liczy wejścia anten w portach
  i dobiera antenę z wystarczającą liczbą wejść; dla AAU nie kupuje anteny.
- Test: `YEAR=2025 LIC_ALL=1 SITE_TEST=3 STAFF_TEST=1 STAFF_BUY="LTE:1800,NR:3600,LTE:800"`, `CATALOG_LOG=1`.

## Demontaż radiolinii

Program **Stacje**, lista „Zamontowane radiolinie” pod podglądem wieży (własne i przychodzące z innych stacji) → **Demontuj**.
Zlecenie wykonuje ekipa TelMont w 1–2 dni za 1 800 zł; sprzęt odkupuje za 80% ceny (40%, gdy modelu nie ma już w sprzedaży).
Najpierw znika antena na dalszym końcu i łącze przestaje działać, potem antena i kable na stacji. Przed zleceniem gra
pokazuje przepustowość po demontażu i stacje, które zostaną bez łącza.

- Test: `UNLINK_TEST=<stacja>:<0|1>`, `UNLINK_HALF=1` (zatrzymaj w połowie), `UNLINK_SAVE=<klatka>`.
