#include "game/catalog.h"
#include <cmath>
#include <cstdio>
#include <ctime>

const std::vector<CatalogItem>& catalog() {
  static const std::vector<CatalogItem> C = [] {
    std::vector<CatalogItem> v;
    auto ant = [&](const char* model, const char* brand, const char* name, const char* proto, float lbLo, float lbHi, float hbLo, float hbHi, float gain,
                   int price, float from, float to, const char* desc) {
      CatalogItem c;
      c.model = model; c.brand = brand; c.name = name; c.category = "antenna"; c.proto = proto; c.box = "item_box_ant";
      c.lbLo = lbLo; c.lbHi = lbHi; c.hbLo = hbLo; c.hbHi = hbHi; c.gain = gain; c.price = price; c.from = from; c.to = to; c.desc = desc;
      v.push_back(c);
    };
    auto rru = [&](const char* model, const char* brand, const char* name, const char* proto, int band, const char* tech, float powerW, int trx,
                   int price, float from, float to, const char* desc) {
      CatalogItem c;
      c.model = model; c.brand = brand; c.name = name; c.category = "rru"; c.proto = proto; c.box = "item_box_rru";
      c.band = band; c.tech = tech; c.powerW = powerW; c.trx = trx; c.price = price; c.from = from; c.to = to; c.desc = desc;
      v.push_back(c);
    };
    // --- anteny sektorowe
    ant("k739630", "Kathrein", "Kathrein 739 623", "ant_k739630", 870, 960, 0, 0, 17.0f, 4900, 2000.0f, 2008.5f,
        "Antena X-pol 65°, 806–960 MHz, 17 dBi, 2 × 7/16 DIN: 1936 × 262 × 116 mm, 12 kg. Klasyka sieci GSM 900 – tylko jedno pasmo.");
    ant("k742215", "Kathrein", "Kathrein 742 264", "ant_k742215", 870, 960, 1710, 2170, 17.5f, 7200, 2000.0f, 2012.0f,
        "Dwupasmowa X-pol 65°: 824–960 i 1710–2170 MHz (GSM 900, DCS 1800, UMTS 2100). 4 × 7/16 DIN, 1296 × 262 × 135 mm, 15 kg, tilt elektryczny pokrętłem.");
    ant("k80010665", "Kathrein", "Kathrein 800 10665", "ant_k80010665", 790, 960, 1710, 2690, 17.8f, 9800, 2010.0f, 2021.0f,
        "Wielopasmowa X-pol 65° z RET: 790–960 i 1710–2690 MHz – gotowa na LTE 800 i LTE 2600. 1997 × 300 × 152 mm, 24 kg, 4 × 7/16 DIN.");
    ant("hw_asi4518", "Huawei", "Huawei ATR4518R11", "ant_hw_asi4518", 690, 960, 1695, 2690, 18.0f, 12500, 2015.5f, 2035.0f,
        "Antena 6-portowa 690–960 / 2 × 1695–2690 MHz, RET, pod LTE i 5G NR w niskich pasmach. 2528 × 349 × 166 mm, 27 kg, 6 × 4.3-10.");
    // --- moduły radiowe na maszt
    rru("metrosite900", "Nokia", "Nokia MetroSite GSM 900", "rru_nokia_metrosite", 900, "GSM", 20, 2, 52000, 2000.0f, 2006.0f,
        "Kompaktowa stacja GSM 900 montowana na maszcie, 2 TRX po 20 W.");
    rru("metrosite1800", "Nokia", "Nokia MetroSite GSM 1800", "rru_nokia_metrosite", 1800, "GSM", 20, 2, 54000, 2000.0f, 2006.0f,
        "Kompaktowa stacja DCS 1800 na maszt, 2 TRX po 20 W. Wymaga licencji 1800 MHz i anteny z wejściem 1710–1880 MHz.");
    rru("rbs2111_900", "Ericsson", "Ericsson RBS 2111 (GSM 900)", "rru_ericsson_2111", 900, "GSM", 20, 2, 47000, 2000.5f, 2010.0f,
        "Zewnętrzna stacja GSM/EDGE 900, 2 TRX.");
    rru("rbs2111_1800", "Ericsson", "Ericsson RBS 2111 (GSM 1800)", "rru_ericsson_2111", 1800, "GSM", 20, 2, 48000, 2000.5f, 2010.0f,
        "Zewnętrzna stacja GSM/EDGE 1800 (DCS), 2 TRX. Wymaga licencji 1800 MHz.");
    rru("rbs3418_2100", "Ericsson", "Ericsson RBS 3418 (UMTS 2100)", "rru_ericsson_3418", 2100, "UMTS", 20, 1, 95000, 2002.5f, 2009.0f,
        "Główny/zdalny moduł WCDMA 2100 MHz, 1 nośna 20 W. Wymaga licencji UMTS.");
    rru("rbs3418_900", "Ericsson", "Ericsson RBS 3418 (UMTS 900)", "rru_ericsson_3418", 900, "UMTS", 20, 1, 98000, 2002.3f, 2009.0f,
        "Radio UMTS w paśmie 900 MHz (refarming) – 3G z zasięgiem GSM 900. Wymaga pozwolenia UMTS 900 (UKE) i anteny 900 MHz.");
    rru("flexi_900", "Nokia", "Nokia Flexi FXDA (UMTS 900)", "rru_nokia_fxdb", 900, "UMTS", 40, 2, 64000, 2008.0f, 2016.0f,
        "Moduł Flexi WCDMA 900 MHz, 2 nośne po 40 W. Wymaga pozwolenia UMTS 900.");
    rru("flexi_2100", "Nokia", "Nokia Flexi FRGP (UMTS 2100)", "rru_nokia_fxdb", 2100, "UMTS", 40, 2, 61000, 2006.0f, 2015.0f,
        "Moduł radiowy Flexi WCDMA 2100, 2 nośne po 40 W.");
    rru("hw3908_900", "Huawei", "Huawei RRU3908 V2 (GSM 900)", "rru_hw_3908", 900, "GSM", 40, 6, 38000, 2008.0f, 2016.0f,
        "Zdalny moduł radiowy GSM 900, do 6 TRX, 2 × 40 W.");
    rru("hw3971_1800", "Huawei", "Huawei RRU3971 (LTE 1800)", "rru_hw_3971", 1800, "LTE", 60, 1, 30000, 2012.0f, 2019.5f,
        "Moduł LTE 1800 MHz 2T2R, 2 × 60 W. Wymaga licencji 1800 MHz.");
    rru("e2217_800", "Ericsson", "Ericsson Radio 2217 B20 (LTE 800)", "rru_ericsson_2217", 800, "LTE", 40, 1, 27000, 2015.8f, 2023.0f,
        "Moduł LTE 800 MHz – duży zasięg na wsi. Antena musi obsługiwać 790–862 MHz.");
    rru("e4415_2600", "Ericsson", "Ericsson Radio 4415 B7 (LTE 2600 FDD)", "rru_ericsson_4415", 2600, "LTE", 40, 1, 26000, 2016.5f, 2026.0f,
        "Moduł LTE 2600 MHz 4T4R – pojemność w miastach. Antena musi obsługiwać 2690 MHz.");
    // --- kolejne generacje (co roku coś nowego): anteny wieloportowe, radia 4T4R / 8T8R, anteny aktywne 5G (massive MIMO)
    auto mi = [&](const char* model, int m) {
      for (auto& c : v)
        if (c.model == model) c.mimo = m;
    };
    mi("e4415_2600", 4);
    ant("k739623", "Kathrein", "Kathrein 739 649", "ant_k739630", 870, 960, 0, 0, 15.5f, 3900, 2000.0f, 2006.0f,
        "Antena X-pol 90°, 806–960 MHz, 15,5 dBi – szeroka wiązka na tereny wiejskie, mniej sektorów na wieży. 1936 × 262 × 116 mm, 12 kg.");
    ant("k741989", "Kathrein", "Kathrein 741 794", "ant_k741989", 0, 0, 1710, 2170, 18.0f, 5200, 2001.0f, 2010.0f,
        "Jednopasmowa X-pol 65°, 1710–2170 MHz, 18 dBi: 1302 × 155 × 69 mm i tylko 6,6 kg. Pod DCS 1800 albo UMTS 2100.");
    ant("andrew_dbxlh", "CommScope", "CommScope (Andrew) DBXLH-6565B", "ant_commscope", 790, 960, 1710, 2180, 17.6f, 7600, 2008.0f, 2016.0f,
        "Dwupasmowa X-pol 65° z RET (Teletilt): 790–960 i 1710–2180 MHz, 4 × 7/16 DIN, 1937 × 269 × 132 mm, 19 kg.");
    ant("rfs_apxvbb", "RFS", "RFS APXVBL26B2", "ant_rfs", 790, 960, 1710, 2690, 17.4f, 6900, 2011.0f, 2019.0f,
        "Dwupasmowa X-pol 65°, 698–960 / 1710–2690 MHz z RET – długa i tańsza alternatywa dla Kathreina. 2690 × 350 × 200 mm, 28 kg, 4 × 4.3-10.");
    ant("k80010692", "Kathrein", "Kathrein 800 10692", "ant_k80010692", 790, 960, 1710, 2690, 18.0f, 11900, 2012.5f, 2020.0f,
        "Antena 6-portowa: 698–960 MHz (2 porty) i 2 × 1710–2690 MHz (4 porty) – gotowa na LTE 4T4R w wysokich pasmach. 2622 × 300 × 152 mm, 31 kg.");
    ant("commscope_nnhh", "CommScope", "CommScope NNHH-65B-R4", "ant_nnhh", 694, 960, 1695, 2690, 18.2f, 15500, 2016.0f, 2027.0f,
        "Antena 8-portowa: 2 × 694–960 i 2 × 1695–2690 MHz – 4T4R w niskich i wysokich pasmach. 1828 × 498 × 197 mm, 31 kg, 8 × 4.3-10.");
    ant("hw_aqu4518", "Huawei", "Huawei ASI4518R10", "ant_hw_aqu4518", 694, 960, 1695, 2690, 18.5f, 19800, 2019.0f, 2035.0f,
        "Antena 12-portowa: 4 × 690–960 i 8 × 1695–2690 MHz – pod radia 8T8R i wiele pasm na jednej rurze. 2695 × 429 × 196 mm, 41 kg.");
    rru("metrosite_edge900", "Nokia", "Nokia MetroSite EDGE 900", "rru_nokia_metrosite", 900, "GSM", 20, 4, 49000, 2002.0f, 2008.0f,
        "Nowsza MetroSite z EDGE: do 4 TRX GSM 900 w jednej szafce na maszcie.");
    rru("hw3804_2100", "Huawei", "Huawei RRU3804 (UMTS 2100)", "rru_hw_3908", 2100, "UMTS", 40, 2, 54000, 2007.0f, 2013.0f,
        "Zdalne radio WCDMA 2100 z rodziny DBS3900, 2 nośne po 40 W – lżejsze i tańsze niż stare RBS.");
    rru("rrus01_2100", "Ericsson", "Ericsson RRUS 01 B1 (UMTS 2100)", "rru_ericsson_rrus12", 2100, "UMTS", 60, 2, 58000, 2009.0f, 2015.0f,
        "Radio multistandardowe RRUS 01, pasmo 2100: 2 nośne WCDMA po 60 W.");
    rru("hw3936_900", "Huawei", "Huawei RRU3936 (UMTS 900)", "rru_hw_3936", 900, "UMTS", 40, 2, 41000, 2011.0f, 2018.0f,
        "Radio UMTS 900 (refarming), 2 nośne po 40 W. Wymaga pozwolenia UMTS 900.");
    rru("hw3929_1800", "Huawei", "Huawei RRU3929 (GSM 1800)", "rru_hw_3908", 1800, "GSM", 40, 6, 36000, 2010.0f, 2018.0f,
        "Radio GSM 1800 do 6 TRX – pojemność głosowa w miastach. Wymaga licencji 1800 MHz.");
    rru("rrus11_1800", "Ericsson", "Ericsson RRUS 11 B3 (LTE 1800)", "rru_ericsson_rrus12", 1800, "LTE", 40, 1, 33000, 2011.5f, 2018.0f,
        "Pierwsze radio LTE 1800 Ericssona: 2T2R, 2 × 40 W.");
    rru("fxeb_1800", "Nokia", "Nokia Flexi FXEB (LTE 1800)", "rru_nokia_fxdb", 1800, "LTE", 40, 1, 31000, 2012.5f, 2019.0f,
        "Moduł Flexi RF LTE 1800, 2T2R, 2 × 40 W.");
    rru("hw3268_2600", "Huawei", "Huawei RRU3268 (LTE 2600 FDD)", "rru_hw_3971", 2600, "LTE", 40, 1, 29000, 2014.0f, 2021.0f,
        "Radio LTE 2600 2T2R – pojemność w centrach miast. Wymaga rezerwacji LTE 2600 FDD (aukcja w 2015 r.) – na rezerwacji TDD nie zadziała.");
    rru("e4449_800", "Ericsson", "Ericsson Radio 4449 B20 (LTE 800, 4T4R)", "rru_ericsson_4415", 800, "LTE", 40, 1, 36000, 2016.5f, 2026.0f,
        "Radio LTE 800 4T4R – większy zasięg i przepustowość na wsi. Do pełnego 4T4R potrzebna antena z 4 portami 790–960 MHz.");
    mi("e4449_800", 4);
    rru("e4419_1800", "Ericsson", "Ericsson Radio 4419 B3 (LTE 1800, 4T4R)", "rru_ericsson_4415", 1800, "LTE", 60, 1, 34000, 2018.0f, 2030.0f,
        "Radio LTE 1800 4T4R, 4 × 60 W. Do 4T4R potrzebna antena z 4 portami 1710–2690 MHz.");
    mi("e4419_1800", 4);
    rru("ahfib_1800", "Nokia", "Nokia AirScale AHFIB (LTE 1800, 4T4R)", "rru_nokia_airscale", 1800, "LTE", 60, 1, 32000, 2018.5f, 2031.0f,
        "Radio AirScale 4T4R 1800 MHz, gotowe pod LTE i NR (DSS).");
    mi("ahfib_1800", 4);
    rru("hw5909_2600", "Huawei", "Huawei RRU5909 (LTE 2600 FDD, 8T8R)", "rru_hw_5909", 2600, "LTE", 40, 2, 46000, 2019.0f, 2030.0f,
        "Radio 8T8R 2600 MHz z beamformingiem – największa pojemność LTE. Potrzebna antena z 8 portami 1695–2690 MHz.");
    mi("hw5909_2600", 8);
    rru("e4480_700", "Ericsson", "Ericsson Radio 4480 B28 (5G NR 700, 4T4R)", "rru_ericsson_4415", 700, "NR", 60, 1, 42000, 2024.3f, 2035.0f,
        "Radio 5G NR w paśmie 700 MHz, 4T4R – zasięg 5G na wsi. Wymaga rezerwacji 700 MHz i anteny 694–960 MHz z 4 portami.");
    mi("e4480_700", 4);
    ant("k742264", "Kathrein", "Kathrein 742 266", "ant_k742266", 870, 960, 1710, 2170, 18.0f, 7900, 2005.0f, 2014.0f,
        "Najdłuższa z rodziny 742 26x (18 dBi): 824–960 i 1710–2180 MHz, 4 × 7/16 DIN, RET. 2516 × 262 × 139 mm, 27 kg.");
    ant("hw_asi4517", "Huawei", "Huawei ATR4517R1", "ant_hw_atr4517", 790, 960, 1710, 2690, 17.3f, 8400, 2013.0f, 2019.0f,
        "Krótka antena 6-portowa: 790–960 (2 porty) i 1710–2690 MHz (4 porty), z RET – tańsza niż Kathrein. 1499 × 349 × 166 mm.");
    ant("ericsson_6888", "Ericsson", "Ericsson Antenna 4002 2L 2M", "ant_ericsson8", 694, 960, 1695, 2690, 18.6f, 17900, 2021.0f, 2035.0f,
        "Antena 8-portowa (linia po przejęciu Kathreina): 4 × 694–960 i 4 × 1695–2690 MHz – 4T4R w obu pasmach. 2437 × 488 × 164 mm.");
    ant("rfs_apxvaarr", "RFS", "RFS APXVBB4L20B", "ant_rfs8", 694, 960, 1695, 2690, 18.3f, 18600, 2022.0f, 2035.0f,
        "Antena 12-portowa o wysokości 2 m: 4 × 694–960 i 8 × 1695–2690 MHz – pod 8T8R i wiele pasm.");
    ant("commscope_nhh65c", "CommScope", "CommScope NNHH-65C-R4", "ant_nnhh65c", 694, 960, 1695, 2690, 18.4f, 14900, 2023.0f, 2035.0f,
        "Dłuższa wersja NNHH: 8 portów 694–960 / 1695–2690 MHz, 2438 × 498 × 197 mm, 39 kg – większy zysk, wbudowany RET.");
    rru("hw5904_800", "Huawei", "Huawei RRU5904w (LTE 800, 4T4R)", "rru_hw_5258", 800, "LTE", 60, 1, 33000, 2022.0f, 2032.0f,
        "Radio LTE 800 4T4R, 4 × 60 W – zasięg i przepustowość na wsi. Potrzebna antena z 4 portami 790–960 MHz.");
    mi("hw5904_800", 4);
    rru("e4466_1800", "Ericsson", "Ericsson Radio 4466 B3 (LTE 1800, 4T4R)", "rru_ericsson_4415", 1800, "LTE", 80, 2, 39000, 2022.5f, 2034.0f,
        "Radio 4T4R 1800 MHz, 4 × 80 W, 2 nośne – dużo pojemności LTE.");
    mi("e4466_1800", 4);
    rru("pandion_700", "Nokia", "Nokia AirScale Pandion (5G NR 700, 4T4R)", "rru_nokia_airscale", 700, "NR", 60, 1, 37000, 2027.0f, 2036.0f,
        "Nowe radio NR 700 MHz 4T4R o niższym poborze mocy. Wymaga rezerwacji 700 MHz.");
    mi("pandion_700", 4);
    // anteny aktywne 5G (AAU): radio i antena w jednej obudowie, wiesza się w miejscu RRU, bez jumperów
    auto aau = [&](const char* model, const char* brand, const char* name, const char* proto, int band, float powerW, int m, float gain, int price,
                   float from, float to, const char* desc) {
      CatalogItem c;
      c.model = model; c.brand = brand; c.name = name; c.category = "rru"; c.proto = proto; c.box = "item_box_rru";
      c.band = band; c.tech = "NR"; c.powerW = powerW; c.trx = 1; c.mimo = m; c.aau = true; c.gain = gain;
      c.price = price; c.from = from; c.to = to; c.desc = desc;
      v.push_back(c);
    };
    aau("hw_aau5613", "Huawei", "Huawei AAU5613 (5G NR 3,6 GHz, 64T64R)", "aau_huawei", 3600, 200, 64, 25.0f, 98000, 2023.5f, 2029.0f,
        "Antena aktywna massive MIMO 64T64R, 200 W, 100 MHz w paśmie C: 795 × 395 × 220 mm, 40 kg. Wiesza się zamiast RRU – bez jumperów i osobnej anteny.");
    aau("air6449_3600", "Ericsson", "Ericsson AIR 6449 (5G NR 3,6 GHz, 64T64R)", "aau_ericsson", 3600, 200, 64, 25.5f, 104000, 2023.5f, 2031.0f,
        "Antena aktywna 64T64R z beamformingiem – największa pojemność 5G w miastach. 778 × 403 × 206 mm, 37,5 kg.");
    aau("air3268_3600", "Ericsson", "Ericsson AIR 3268 (5G NR 3,6 GHz, 32T32R)", "aau_air3268", 3600, 200, 32, 23.5f, 72000, 2024.0f, 2033.0f,
        "Najlżejsza antena aktywna 32T32R: 12 kg i 23 l – tańsza od 64T64R, w sam raz na przedmieścia.");
    aau("habrok32_3600", "Nokia", "Nokia AirScale Habrok 32 (5G NR 3,6 GHz, 32T32R)", "aau_nokia", 3600, 240, 32, 24.0f, 69000, 2024.5f, 2035.0f,
        "Lekka antena aktywna massive MIMO 32T32R, 240 W: 697 × 387 × 185 mm, 20,5 kg.");
    aau("hw_aau5636", "Huawei", "Huawei AAU5636 (5G NR 3,6 GHz, 32T32R)", "aau_hw5636", 3600, 200, 32, 24.0f, 66000, 2025.0f, 2035.0f,
        "Antena aktywna 32T32R nowej generacji – mniejsze zużycie energii. 730 × 385 × 160 mm, 28 kg.");
    aau("air3255_3600", "Ericsson", "Ericsson AIR 3255 (5G NR 3,6 GHz, 32T32R)", "aau_air3268", 3600, 320, 32, 24.5f, 74000, 2027.0f, 2038.0f,
        "Antena aktywna 32T32R o mocy 320 W – zasięg 64T64R przy wadze 32T.");
    aau("hw_metaaau", "Huawei", "Huawei MetaAAU (5G NR 3,6 GHz, 64T64R)", "aau_metaaau", 3600, 320, 64, 27.0f, 112000, 2028.0f, 2038.0f,
        "Antena aktywna z dwukrotnie większą liczbą promienników – największy zysk i pojemność 5G.");
    // --- sprzęt odwzorowany z wymiarów w kartach katalogowych
    ant("k736347", "Kathrein", "Kathrein 736 347 (dookólna)", "ant_k736347", 870, 960, 0, 0, 11.0f, 2600, 2000.0f, 2012.0f,
        "Antena dookólna GSM 900: rura 3,03 m o średnicy 51 mm, 11 dBi. Jedna obsługuje całą okolicę – tania stacja na wieś, ale mały zasięg.");
    v.back().hbw = 360;
    ant("k739624", "Kathrein", "Kathrein 739 624", "ant_k739624", 870, 960, 0, 0, 18.0f, 6300, 2000.0f, 2009.0f,
        "Najdłuższa antena GSM 900 w ofercie: 2580 × 262 × 116 mm, 18 dBi. Największy zasięg na terenach wiejskich.");
    ant("k742212", "Kathrein", "Kathrein 742 212", "ant_k742212", 0, 0, 1710, 2170, 18.0f, 5900, 2002.0f, 2012.0f,
        "Wąska antena 1710–2170 MHz: 1302 × 155 × 69 mm, 18 dBi, elektryczny tilt 0–8°. Pod DCS 1800 i UMTS 2100.");
    ant("k742265", "Kathrein", "Kathrein 742 265", "ant_k742265", 824, 960, 1710, 2180, 17.8f, 8700, 2005.5f, 2015.0f,
        "Dwupasmowa z RET: 1916 × 262 × 139 mm, 22 kg, 824–960 i 1710–2180 MHz – GSM 900 i UMTS 2100 na jednej rurze.");
    ant("hw_adu4518r6", "Huawei", "Huawei ADU4518R6", "ant_hw_adu4518", 790, 960, 1710, 2690, 16.8f, 6200, 2011.5f, 2020.0f,
        "Płaska antena dwupasmowa: 1365 × 269 × 86 mm. Lekka, mały opór wiatru – na maszty dachowe.");
    ant("hw_atr4518r6", "Huawei", "Huawei ATR4518R6", "ant_hw_atr4518", 790, 960, 1710, 2690, 17.9f, 10400, 2013.0f, 2022.0f,
        "Trójpasmowa, 6 × 7/16 DIN: 2020 × 349 × 166 mm. LTE 800 / GSM 900 i dwa zestawy portów pasm wysokich.");
    ant("cs_nnvv", "CommScope", "CommScope NNVV-65B-R4", "ant_nnvv", 698, 960, 1695, 2690, 18.0f, 16400, 2017.0f, 2021.3f,
        "Szeroka antena 8-portowa: 1828 × 498 × 197 mm, 35 kg. 4T4R w niskich i wysokich pasmach.");
    ant("hw_asi4518r37", "Huawei", "Huawei ASI4518R37", "ant_hw_asi37", 694, 960, 1695, 2690, 17.2f, 18900, 2019.5f, 2032.0f,
        "Krótka, wieloportowa: 1509 × 469 × 206 mm. Wiele pasm tam, gdzie nie ma miejsca na dwumetrową antenę.");
    ant("cs_rrv4", "CommScope", "CommScope RRV4-65B-R6H4", "ant_rrv4", 694, 960, 1695, 2690, 18.3f, 19600, 2020.0f, 2034.0f,
        "Antena 12-portowa: 1848 × 498 × 197 mm. Pod 4T4R na dole i 8T8R w pasmach wysokich.");
    ant("rfs_26b", "RFS", "RFS APXVBBLL26B", "ant_rfs_26b", 694, 960, 1695, 2690, 18.9f, 20800, 2020.5f, 2034.0f,
        "Bardzo długa, 8-portowa: 2690 × 499 × 199 mm, 46,5 kg. Najwyższy zysk – pod zasięg LTE 800 i 5G 700 na wsi.");
    ant("rfs_4l24", "RFS", "RFS APXVAA4L24", "ant_rfs_4l24", 617, 960, 1695, 2690, 18.6f, 21900, 2021.5f, 2036.0f,
        "Największa antena w hurtowni: 2436 × 609 × 215 mm, 65 kg, 12 portów. Wszystkie pasma w jednej obudowie.");
    ant("rfs_26h2", "RFS", "RFS APXVBB4L26B2", "ant_rfs_26h2", 694, 960, 1695, 2690, 18.8f, 22400, 2024.0f, 2038.0f,
        "Antena 12-portowa: 2600 × 469 × 205 mm, 12 × 4.3-10, wbudowany RET. Węższa niż inne 12-portowe.");
    rru("hw3953_900", "Huawei", "Huawei RRU3953 (UMTS 900)", "rru_hw_3953", 900, "UMTS", 60, 2, 39500, 2013.0f, 2021.0f,
        "Radio 900 MHz, 400 × 300 × 150 mm, 20 kg, 2 nośne po 60 W. Wymaga pozwolenia UMTS 900.");
    rru("hw3939_1800", "Huawei", "Huawei RRU3939 (LTE 1800)", "rru_hw_3953", 1800, "LTE", 60, 1, 31500, 2012.5f, 2019.0f,
        "Radio 1800 MHz 2T2R, 400 × 300 × 150 mm, 20 kg.");
    rru("hw5901_1800", "Huawei", "Huawei RRU5901 (LTE 1800)", "rru_hw_5901", 1800, "LTE", 80, 1, 29500, 2016.5f, 2027.0f,
        "Bardzo cienkie radio: 400 × 300 × 100 mm, 12 l, 15 kg. 2T2R, 2 × 80 W.");
    rru("hw5502_1800", "Huawei", "Huawei RRU5502 (LTE 1800, 4T4R)", "rru_hw_5502", 1800, "LTE", 60, 2, 41000, 2018.0f, 2030.0f,
        "Radio dwupasmowe 4T4R, 480 × 356 × 140 mm, 25 kg – dwie nośne w jednej obudowie.");
    v.back().mimo = 4;
    rru("e2212_2100", "Ericsson", "Ericsson Radio 2212 B1 (UMTS 2100)", "rru_ericsson_2219", 2100, "UMTS", 80, 2, 47000, 2015.5f, 2022.0f,
        "Radio 2T2R, 2 × 80 W, 17 l i 17 kg. Ostatnia generacja radiów pod UMTS 2100.");
    rru("e2219_800", "Ericsson", "Ericsson Radio 2219 B20 (LTE 800)", "rru_ericsson_2219", 800, "LTE", 80, 1, 30500, 2017.0f, 2028.0f,
        "Radio 2T2R o mocy 2 × 80 W, 17 l i 17 kg – mocniejszy następca Radio 2217.");
    rru("ahhb_1800", "Nokia", "Nokia AirScale AHHB (LTE 1800, 4T4R)", "rru_nokia_ahhb", 1800, "LTE", 60, 1, 33000, 2019.0f, 2031.0f,
        "Małe radio 4T4R: 14 l i 15,5 kg.");
    v.back().mimo = 4;
    rru("rrh4_2600", "Nokia", "Nokia AirScale RRH 4T4R (LTE 2600 FDD)", "rru_nokia_rrh4", 2600, "LTE", 40, 1, 27500, 2018.0f, 2030.0f,
        "Kompaktowe radio 4T4R: 336 × 300 × 120 mm, 12 l, poniżej 14 kg.");
    v.back().mimo = 4;
    aau("air6488_3600", "Ericsson", "Ericsson AIR 6488 (5G NR 3,6 GHz, 64T64R)", "aau_air6488", 3600, 200, 64, 25.0f, 99000, 2023.5f, 2027.0f,
        "Pierwsza generacja 5G Ericssona: 800 × 400 × 150 mm, ok. 45 kg, 64T64R.");
    aau("aeqe_3600", "Nokia", "Nokia AirScale AEQE (5G NR 3,6 GHz, 64T64R)", "aau_aeqe", 3600, 200, 64, 25.0f, 95000, 2023.5f, 2028.0f,
        "Masywna antena aktywna: 750 × 450 × 240 mm, 45 kg, 64T64R.");
    aau("air6419_3600", "Ericsson", "Ericsson AIR 6419 (5G NR 3,6 GHz, 64T64R)", "aau_air6419", 3600, 320, 64, 26.0f, 108000, 2024.5f, 2034.0f,
        "Antena aktywna 64T64R nowej generacji: 717 × 408 × 184 mm, ok. 30 kg – wyraźnie mniejsza i lżejsza od AIR 6449.");
    aau("air21_1800", "Ericsson", "Ericsson AIR 21 (LTE 1800, antena z radiem)", "aau_air21", 1800, 60, 2, 18.0f, 52000, 2012.5f, 2019.0f,
        "Antena panelowa z wbudowanym radiem LTE 1800, 55 kg. Zero jumperów – tylko światłowód i zasilanie. Wymaga licencji 1800 MHz.");
    v.back().tech = "LTE";
    ant("k80010302", "Kathrein", "Kathrein 800 10302 (wąska wiązka 33°)", "ant_k80010302", 0, 0, 1710, 2170, 20.5f, 11800, 2006.0f, 2018.0f,
        "Szeroka, płaska antena o wąskiej wiązce 33°: 2254 × 527 × 99 mm, 30 kg. Sięga daleko, ale tylko w jednym kierunku – dobra na drogę lub odległą wieś.");
    v.back().hbw = 33;
    ant("hbxx6516", "Andrew", "Andrew HBXX-6516DS", "ant_hbxx", 0, 0, 1710, 2180, 18.0f, 7600, 2009.0f, 2019.0f,
        "Czteroportowa antena pasm wysokich: 1297 × 305 × 166 mm, 13,9 kg, 4 × 7/16 DIN. Pozwala na 4T4R w 1800 lub 2100 MHz.");
    ant("dbxnh6565", "Andrew", "Andrew DBXNH-6565B", "ant_dbxnh", 698, 960, 1710, 2180, 17.3f, 8900, 2010.5f, 2020.0f,
        "Dwupasmowa 698–960 / 1710–2180 MHz: 1847 × 301 × 181 mm, 21 kg. Gotowa na LTE 800.");
    rru("hw3908v1_2100", "Huawei", "Huawei RRU3908 V1 (UMTS 2100)", "rru_hw_3908v1", 2100, "UMTS", 40, 2, 52000, 2007.5f, 2013.0f,
        "Duże radio SDR: 485 × 380 × 170 mm, 24,5 kg, 2 nośne po 40 W.");
    rru("hw3936_1800", "Huawei", "Huawei RRU3936 (GSM 1800)", "rru_hw_3936", 1800, "GSM", 40, 6, 36000, 2011.0f, 2020.0f,
        "Radio 400 × 300 × 100 mm, 13,5 kg, do 6 TRX w paśmie 1800 MHz.");
    rru("hw5905_900", "Huawei", "Huawei RRU5905 (GSM 900)", "rru_hw_5905", 900, "GSM", 60, 8, 34000, 2017.0f, 2028.0f,
        "Cienkie radio 400 × 300 × 100 mm, 15 kg, do 8 TRX – utrzymuje GSM 900 w nowoczesnej sieci.");
    // LTE w paśmie 900 MHz (refarming): na własnej rezerwacji 900, po przydzieleniu kanału w programie UKE
    rru("hw3936_l900", "Huawei", "Huawei RRU3936 (LTE 900)", "rru_hw_3936", 900, "LTE", 40, 1, 27000, 2016.0f, 2022.0f,
        "LTE o zasięgu GSM 900: 2T2R, 400 × 300 × 100 mm, 13,5 kg. Działa na Twojej rezerwacji 900 MHz po przydzieleniu kanału LTE (UKE → Podział 900 MHz).");
    rru("rrus12_l900", "Ericsson", "Ericsson RRUS 12 B8 (LTE 900)", "rru_ericsson_rrus12", 900, "LTE", 60, 1, 31000, 2016.1f, 2020.0f,
        "Radio 900 MHz 2T2R, 2 × 60 W. Kanał LTE przydziela się w programie UKE → Podział 900 MHz.");
    rru("fxdb_l900", "Nokia", "Nokia Flexi FXDB (LTE 900)", "rru_nokia_fxdb", 900, "LTE", 80, 1, 34000, 2016.3f, 2021.0f,
        "Moduł Flexi RF 900 MHz o dużej mocy: 80 W na tor, najdalszy zasięg LTE na wsi. Kanał LTE przydziela się w programie UKE → Podział 900 MHz.");
    rru("e2217_l900", "Ericsson", "Ericsson Radio 2217 B8 (LTE 900)", "rru_ericsson_2217", 900, "LTE", 60, 1, 28500, 2017.5f, 2027.0f,
        "Lekkie radio 900 MHz 2T2R, 12,3 kg. Kanał LTE przydziela się w programie UKE → Podział 900 MHz.");
    rru("hw5905_l900", "Huawei", "Huawei RRU5905 (LTE 900)", "rru_hw_5905", 900, "LTE", 80, 1, 29500, 2019.0f, 2036.0f,
        "Cienkie radio 900 MHz 2T2R, 400 × 300 × 100 mm, 15 kg. Kanał LTE przydziela się w programie UKE → Podział 900 MHz.");
    // radia wielosystemowe: GSM i LTE 900 z jednej skrzynki (te same anteny, jumpery i kable)
    auto duo = [&](const char* model, const char* brand, const char* name, const char* proto, float powerW, int price, float from, float to, const char* desc) {
      rru(model, brand, name, proto, 900, "GSM", powerW, 6, price, from, to, desc);
      v.back().tech2 = "LTE";
    };
    duo("hw3936_duo", "Huawei", "Huawei RRU3936 (GSM + LTE 900)", "rru_hw_3936", 40, 36000, 2016.0f, 2022.0f,
        "GSM i LTE 900 z jednej skrzynki: 6 TRX i nośna LTE 2T2R, 400 × 300 × 100 mm, 13,5 kg. Zastępuje zwykłe radio GSM 900 na tych samych kablach i antenie.");
    duo("rrus12_duo", "Ericsson", "Ericsson RRUS 12 B8 (GSM + LTE 900)", "rru_ericsson_rrus12", 60, 41000, 2016.1f, 2020.0f,
        "GSM i LTE 900 z jednej skrzynki, 2 × 60 W, 6 TRX i nośna LTE 2T2R. Zastępuje zwykłe radio GSM 900 na tych samych kablach i antenie.");
    duo("fxdb_duo", "Nokia", "Nokia Flexi FXDB (GSM + LTE 900)", "rru_nokia_fxdb", 80, 45000, 2016.3f, 2021.0f,
        "GSM i LTE 900 z jednego modułu dużej mocy: 80 W na tor, 6 TRX i nośna LTE 2T2R. Zastępuje zwykłe radio GSM 900.");
    duo("hw5905_duo", "Huawei", "Huawei RRU5905 (GSM + LTE 900)", "rru_hw_5905", 80, 39000, 2019.0f, 2036.0f,
        "Cienkie radio 400 × 300 × 100 mm, 15 kg: GSM i LTE 900 z jednej skrzynki, 6 TRX i nośna LTE 2T2R.");
    rru("zte8862_800", "ZTE", "ZTE ZXSDR R8862A (LTE 800)", "rru_zte_r8862", 800, "LTE", 60, 1, 24500, 2014.5f, 2024.0f,
        "Wąskie radio 2T2R: 422 × 218 × 133 mm, 16 kg. Tania alternatywa dla radiów z Europy.");
    rru("zte8862_1800", "ZTE", "ZTE ZXSDR R8862A (LTE 1800)", "rru_zte_r8862", 1800, "LTE", 60, 1, 24500, 2014.0f, 2024.0f,
        "Wąskie radio 2T2R: 422 × 218 × 143 mm, 17 kg.");
    rru("zte8882_2600", "ZTE", "ZTE ZXSDR R8882 (LTE 2600 FDD)", "rru_zte_r8882", 2600, "LTE", 60, 1, 23000, 2013.5f, 2021.0f,
        "Radio 480 × 320 × 150 mm, 23 kg – pojemność w mieście za niewielkie pieniądze.");
    // --- LTE TDD 2600 (2570–2620 MHz, wysyłanie i odbiór na przemian w jednym kanale; kod pasma 2595)
    rru("hw3256_tdd", "Huawei", "Huawei RRU3256 (LTE 2600 TDD, 4T4R)", "rru_hw_3256", 2595, "LTE", 40, 1, 31000, 2013.0f, 2021.0f,
        "Radio LTE TDD 4T4R: 480 × 270 × 140 mm, do 19,5 kg. Wymaga rezerwacji 2600 TDD i anteny do 2690 MHz (do 4T4R – 4 porty).");
    v.back().mimo = 4;
    rru("alu8x20_tdd", "Alcatel-Lucent", "Alcatel-Lucent RRH8x20 (LTE 2600 TDD, 8T8R)", "rru_alu_8x20", 2595, "LTE", 20, 1, 44000, 2013.9f, 2019.0f,
        "Radio LTE TDD z ośmioma torami po 20 W i beamformingiem. Pełne 8T8R tylko z anteną o 8 portach pasma wysokiego.");
    v.back().mimo = 8;
    aau("hw5639_tdd", "Huawei", "Huawei AAU5639w (LTE 2600 TDD, 64T64R)", "aau_hw5639", 2595, 200, 64, 24.5f, 89000, 2019.0f, 2030.0f,
        "Antena aktywna massive MIMO dla LTE TDD – ogromna pojemność w mieście, bez jumperów. 730 × 395 × 160 mm, 38,5 kg. Wymaga rezerwacji 2600 TDD i szybkiej radiolinii.");
    v.back().tech = "LTE";
    // --- wyposażenie szafy stacji (te same urządzenia co w bazie; producent szafy: Teletronik)
    auto cab = [&](const char* model, const char* cat, const char* name, const char* proto, int price, const char* desc) {
      CatalogItem c;
      c.model = model; c.brand = "Teletronik"; c.name = name; c.category = cat; c.proto = proto; c.box = "item_box";
      c.price = price; c.from = 2000.0f; c.to = 2100.0f; c.desc = desc;
      v.push_back(c);
    };
    cab("tt_bbu", "bbu", "BBU – jednostka pasma podstawowego", "dev_bbu", 68000,
        "Sterownik stacji bazowej 19\" 2U: E1 do sieci szkieletowej, zasilanie −48 V, 3 × CPRI do modułów radiowych. Do szafy stacji.");
    cab("tt_psu", "psu", "Prostownik −48 V / zasilacz", "dev_psu", 14500,
        "Prostownik 230 V AC → −48 V DC z wyjściami na BBU, akumulatory i trzy moduły radiowe na wieży. Wejście z gniazda siłowego.");
    cab("tt_bat", "battery", "Akumulatory 48 V 100 Ah", "dev_battery", 7800,
        "Cztery akumulatory żelowe 12 V w półce 3U – podtrzymanie stacji przy zaniku prądu.");
    cab("tt_tx", "tx", "Moduł transmisji E1", "dev_tx", 6200,
        "Moduł zakończenia łącza (E1 / IF radiolinii) – między przełącznicą DDF a portem E1 w BBU.");
    rru("hw5258_1800", "Huawei", "Huawei RRU5258 (LTE 1800/2100)", "rru_hw_5258", 1800, "LTE", 80, 2, 42000, 2018.0f, 2035.0f,
        "Wielopasmowy moduł 4T4R 1800/2100 MHz, 4 × 80 W. Do 4T4R potrzebna antena z 4 portami 1710–2690 MHz.");
    v.back().mimo = 4;
    return v;
  }();
  return C;
}

const std::vector<TowerDef>& towerCatalog() {
  static const std::vector<TowerDef> T = [] {
    std::vector<TowerDef> v;
    auto t = [&](const char* model, const char* name, const char* kind, float h, int price, int days, bool roof, const char* desc) {
      TowerDef d;
      d.model = model; d.name = name; d.proto = model; d.kind = kind; d.height = h; d.price = price; d.buildDays = days; d.roof = roof; d.desc = desc;
      v.push_back(d);
    };
    t("tower_roof6", "Stacja dachowa na bloku (3 maszty sektorowe)", "dach", 4, 46000, 12, true,
      "Trzy podwójne maszty sektorowe i maszt radiolinii na ramach z bloczkami betonowymi – bez kotwienia w stropie, "
      "balustrada, drabina z koszem na ścianie, wysięgnik wciągarki, koryta kablowe i szafa na dachu. Tylko na dach bloku; "
      "zgoda spółdzielni w cenie. Sprzęt montujesz sam, jak na wieży.");
    t("tower_monopole30", "Maszt rurowy (monopol) 30 m", "monopol", 30, 215000, 35, false,
      "Stożkowa rura stalowa ocynkowana z platformą trójkątną. Mało miejsca na działce, szybki montaż dźwigiem. "
      "Fundament palowy, pozwolenie na budowę.");
    t("tower_lattice30", "Wieża kratowa trójnożna 30 m (ocynk)", "krata", 30, 255000, 40, false,
      "Lekka wieża z rur stalowych, ocynkowana ogniowo, bez oznakowania (poniżej 50 m n.p.t. nie jest wymagane poza strefą lotnisk).");
    t("tower_lattice40", "Wieża kratowa trójnożna 40 m", "krata", 40, 340000, 45, false,
      "Wieża z pomostem na 20 m, oznakowana pasami czerwono-białymi, lampy przeszkodowe. Miejsce na 3 sektory i radiolinie.");
    t("tower_tube36", "Wieża rurowa 36 m (słup z koszem)", "monopol", 36, 238000, 32, false,
      "Jasnoszary słup stalowy z trzech coraz cieńszych odcinków, z boku drabina z wiązką kabli, na górze okrągły kosz "
      "z antenami i igły przeciw ptakom. Zajmuje mało miejsca, w mieście najmniej razi. Miejsce dla jednego najemcy.");
    t("tower_beton42", "Wieża strunobetonowa 42 m", "beton", 42, 298000, 38, false,
      "Gładki stożek z betonu wirowanego skręcany z trzech odcinków, stalowy kosz na anteny i wysoka iglica. "
      "Nie rdzewieje i nie wymaga malowania. Dwa pierścienie niżej dla innych operatorów.");
    t("tower_slim45", "Smukła wieża kratowa 45 m (wysięgniki)", "krata", 45, 312000, 42, false,
      "Trójnożna, ocynkowana wieża z rur – najczęstszy widok przy polskich drogach. Anteny na wysięgnikach wprost z nóg, "
      "mały podest roboczy, kable w środku trzonu. Dwa poziomy dla najemców.");
    t("tower_slim54", "Smukła wieża kratowa 54 m (biało-czerwona)", "krata", 54, 438000, 52, false,
      "Czworoboczna, z oznakowaniem przeszkodowym i lampami. Wysoka, a lekka – trzy poziomy dla innych operatorów, "
      "więc szybko zarabia na czynszach.");
    t("tower_lattice80", "Wieża kratowa czworoboczna 80 m (9 sektorów)", "krata", 80, 640000, 70, false,
      "Potężna ocynkowana wieża węzłowa: cztery nogi, spoczniki co ~12 m, duży pomost na 66 m z dziewięcioma masztami "
      "sektorowymi (po dwie rury) i wysoki maszt nad nim. Do 9 sektorów na jednej stacji – pojemność dla dużego miasta "
      "i zasięg na kilkanaście kilometrów. Plac 18 × 18 m, pozwolenie na budowę, fundamenty palowe.");
    t("tower_lattice62", "Wieża kratowa czteronożna 62 m", "krata", 56, 620000, 60, false,
      "Duża wieża na planie kwadratu (56 m konstrukcji + 6 m masztu odgromowego), dwa spoczniki, drabina z koszem i korytem "
      "kablowym, oznakowanie przeszkodowe dzienne i nocne. Największy zasięg na terenie wiejskim.");
    return v;
  }();
  return T;
}

const TowerDef* towerFind(const std::string& model) {
  for (auto& t : towerCatalog())
    if (t.model == model) return &t;
  return nullptr;
}

const std::vector<LinkDef>& linkCatalog() {
  static const std::vector<LinkDef> L = [] {
    std::vector<LinkDef> v;
    auto l = [&](const char* model, const char* brand, const char* name, const char* proto, float ghz, float cap, float km, int price, int fee,
                 float from, float to, const char* desc) {
      LinkDef d;
      d.model = model; d.brand = brand; d.name = name; d.proto = proto; d.ghz = ghz; d.capMbps = cap; d.maxKm = km; d.price = price;
      d.feeMonth = fee; d.from = from; d.to = to; d.desc = desc;
      v.push_back(d);
    };
    l("ml_e23", "Ericsson", "Ericsson MINI-LINK E 23 GHz (8×2 Mbit/s)", "rl_minilink_e", 23, 16, 12, 88000, 350, 2000.0f, 2008.0f,
      "Radiolinia PDH: jednostka wewnętrzna AMM w szafie i RAU1 (41 × 33 × 14 cm, 7 kg) na maszcie, antena 0,6 m. 8 strumieni E1 – wystarczy na kilka stacji GSM.");
    l("fh18", "Nokia", "Nokia FlexiHopper 18 GHz (16×2 Mbit/s)", "rl_flexihopper", 18, 32, 15, 74000, 300, 2001.0f, 2010.0f,
      "Kompaktowa radiolinia PDH z wewnętrznym modułem FIU 19 w BTS Nokia. Jednostka 21 × 23 × 17 cm, 4,5 kg, antena 0,3 m, do 16 × E1.");
    l("ml_tn15", "Ericsson", "Ericsson MINI-LINK TN 15 GHz (STM-1)", "rl_minilink_tn", 15, 155, 25, 125000, 400, 2005.0f, 2014.0f,
      "Radiolinia SDH 155 Mbit/s (128QAM) z modułem AMM 6p, na maszcie RAU2 (32 × 26 × 10 cm, 4,5 kg) i antena 0,6 m – pod transmisję dla UMTS i HSPA.");
    l("rtn950_18", "Huawei", "Huawei OptiX RTN 950 18 GHz (IP, 450 Mbit/s)", "rl_rtn950", 18, 450, 12, 62000, 300, 2010.0f, 2022.0f,
      "Radiolinia pakietowa (Ethernet) z adaptacyjną modulacją do 1024QAM, kanał 56 MHz. Pod LTE. Jednostka XMC-2 (22 × 22 × 7,5 cm, 4,5 kg) na antenie Andrew VHLP2 0,6 m.");
    l("ml6352_80", "Ericsson", "Ericsson MINI-LINK 6352 80 GHz (10 Gbit/s)", "rl_ml6352", 80, 10000, 3, 76000, 150, 2016.0f, 2035.0f,
      "Radiolinia w paśmie E (71–86 GHz), ogromna przepustowość, ale deszcz mocno tłumi – tylko krótkie przęsła (do ~3 km). Całe urządzenie (32 × 26 × 11 cm, 4 kg) wisi na maszcie.");
    l("ubt23", "Nokia", "Nokia Wavence UBT-SA 23 GHz (1 Gbit/s)", "rl_wavence", 23, 1000, 10, 58000, 250, 2017.0f, 2035.0f,
      "Zintegrowana jednostka radiowa (UBT) na maszcie (24 × 22 × 8 cm, 4 kg), 4096QAM, kanał 112 MHz. Pod LTE-A i 5G.");
    l("ml_tn7", "Ericsson", "Ericsson MINI-LINK TN 7 GHz (STM-1, antena 1,2 m)", "rl_tn7", 7, 155, 50, 168000, 520, 2005.0f, 2016.0f,
      "Długie przęsła: niska częstotliwość i duża antena Andrew VHLP4 1,2 m (Ø 129 cm, 32 kg). Deszcz prawie nie przeszkadza.");
    l("rtn950_13", "Huawei", "Huawei OptiX RTN 950A 13 GHz (IP, antena 1,2 m)", "rl_rtn13", 13, 600, 35, 98000, 420, 2013.0f, 2030.0f,
      "Pakietowa radiolinia na odległe wsie: 600 Mbit/s i zapas sygnału z anteny Andrew VHLP4 1,2 m (32 kg). Jednostka XMC-2.");
    l("rtn380_80", "Huawei", "Huawei RTN 380 80 GHz (10 Gbit/s, antena 0,6 m)", "rl_eband6", 80, 10000, 5, 89000, 170, 2018.0f, 2036.0f,
      "Pasmo E z anteną 0,6 m, całe urządzenie (32 × 27 × 7 cm) na maszcie: ta sama przepustowość co MINI-LINK 6352, ale przęsło do ok. 5 km.");
    return v;
  }();
  return L;
}

const LinkDef* linkFind(const std::string& model) {
  for (auto& l : linkCatalog())
    if (l.model == model) return &l;
  return nullptr;
}

const CatalogItem* catalogFind(const std::string& model) {
  for (auto& c : catalog())
    if (c.model == model) return &c;
  return nullptr;
}

float bandFreq(int band) {
  switch (band) {
    case 700: return 768;
    case 800: return 806;
    case 900: return 942;
    case 9021: return 947;   // UMTS 900 (refarming)
    case 9004: return 940;   // LTE 900 (refarming)
    case 1804: return 1842;  // LTE 1800 (warstwa LTE w paśmie DCS)
    case 1800: return 1842;
    case 2100: return 2140;
    case 2600: return 2655;
    case 3600: return 3600;
    default: return float(band);
  }
}

std::string bandName(int band) {
  switch (band) {
    case 900: return "GSM 900";
    case 1800: return "DCS 1800";
    case 2100: return "UMTS 2100";
    case 9021: return "UMTS 900";
    case 9004: return "LTE 900";
    case 1804: return "LTE 1800";
    case 800: return "LTE 800";
    case 2600: return "LTE 2600 FDD";
    case 2595: return "LTE 2600 TDD";
    case 700: return "700 MHz";
    case 3600: return "5G NR 3,6 GHz";
    default: return std::to_string(band) + " MHz";
  }
}

const std::vector<AuctionDef>& auctionDefs() {
  // ceny przeskalowane do rozmiaru firmy (rezerwacje regionalne)
  static const std::vector<AuctionDef> A = {
      {"dcs1800", 1800, "Przetarg na częstotliwości 1800 MHz (DCS)",
       "Prezes URT ogłasza przetarg na rezerwacje od 2 × 5 do 2 × 20 MHz w paśmie 1800 MHz na obszarze województwa. Pozwoli uruchomić "
       "drugą warstwę GSM o większej pojemności w miastach.",
       2000, 5, 15, 2000, 6, 30, 350000,
       {{5, 0.6f, 0, "1875–1880"}, {10, 1, 1, "1865–1875"}, {15, 1.6f, 1, "1850–1865"}, {20, 2.3f, 2, "1805–1825"}}},
      {"umts2100", 2100, "Przetarg na licencje UMTS (2,1 GHz)",
       "Ogłoszono przetarg na rezerwacje częstotliwości dla systemu trzeciej generacji UMTS (od 2 × 5 do 2 × 20 MHz). "
       "Sieć 3G pozwoli sprzedawać transmisję danych.",
       2000, 11, 2, 2000, 12, 15, 1800000,
       {{5, 0.45f, 0, "2165–2170"}, {10, 0.7f, 1, "2155–2165"}, {15, 1, 1, "2140–2155"}, {20, 1.5f, 2, "2110–2130"}}},
      {"umts2100b", 2100, "Przetarg na czwartą rezerwację UMTS (2,1 GHz)",
       "Prezes URTiP ogłasza przetarg na dodatkową, czwartą rezerwację częstotliwości UMTS (od 2 × 5 do 2 × 20 MHz) dla nowego "
       "gracza na rynku. Druga szansa na sieć 3G dla tych, którzy nie mają jeszcze licencji.",
       2004, 9, 15, 2004, 11, 30, 1200000,
       {{5, 0.45f, 0, "2165–2170"}, {10, 0.7f, 1, "2155–2165"}, {15, 1, 1, "2140–2155"}, {20, 1.5f, 2, "2110–2130"}}},
      {"umts900", 9021, "Pozwolenie na UMTS w paśmie 900 MHz",
       "Prezes URTiP pozwala operatorom GSM uruchamiać system UMTS w ich własnych częstotliwościach 900 MHz (refarming). "
       "Licytowane są pozwolenia regionalne – dużo taniej niż licencja UMTS 2100, a zasięg 3G na wsi dużo lepszy.",
       2002, 3, 1, 2002, 4, 30, 180000,
       {{4.2f, 0.65f, 0, "955–959"}, {5, 1, 1, "935–940"}, {10, 1.8f, 2, "940–950"}}},
      {"tdd2600", 2595, "Przetarg UKE: pasmo 2570–2620 MHz (TDD)",
       "Prezes UKE ogłasza przetarg na środek pasma 2,6 GHz: jeden kanał TDD zamiast pary, wysyłanie i odbiór na przemian. Tanio, ale zwycięzca "
       "przez 3 lata oddaje 20% pojemności tej sieci na bezpłatny dostęp do internetu. Radia TDD trafią do hurtowni około 2013 r.",
       2009, 5, 21, 2009, 10, 15, 500000,
       {{20, 0.5f, 0, "2570–2590"}, {30, 0.7f, 1, "2590–2620"}, {50, 1, 2, "2570–2620"}}},
      {"tdd2600b", 2595, "Drugi przetarg UKE: pasmo 2570–2620 MHz (TDD)",
       "Poprzedni zwycięzca nie zbudował sieci i oddał rezerwację, więc Prezes UKE rozdaje pasmo TDD jeszcze raz. Jeden kanał zamiast pary, "
       "wysyłanie i odbiór na przemian. Zwycięzca przez 3 lata oddaje 20% pojemności tej sieci na bezpłatny dostęp do internetu.",
       2013, 11, 4, 2014, 2, 28, 500000,
       {{20, 0.5f, 0, "2570–2590"}, {30, 0.7f, 1, "2590–2620"}, {50, 1, 2, "2570–2620"}}},
      {"ext1800", 1800, "Aukcja UKE: dodatkowe bloki 1800 MHz",
       "Prezes UKE rozdysponowuje wolne częstotliwości 1800 MHz. Wygrany blok dolicza się do posiadanej rezerwacji – szerszy kanał "
       "to większa pojemność GSM i LTE 1800.",
       2013, 5, 6, 2013, 6, 28, 700000,
       {{5, 0.6f, 1, "1845–1850"}, {10, 1, 1, "1835–1845"}, {15, 1.5f, 2, "1830–1845"}}, true},
      {"lte800", 800, "Aukcja UKE: pasmo 800 MHz (LTE)",
       "Prezes UKE ogłasza aukcję na rezerwacje w paśmie 791–821 / 832–862 MHz (dywidenda cyfrowa). Idealne do zasięgu LTE na wsi.",
       2015, 9, 1, 2015, 10, 20, 2400000,
       {{5, 0.6f, 0, "791–796"}, {10, 1, 1, "796–806"}, {15, 1.6f, 2, "806–821"}}},
      {"lte2600", 2600, "Aukcja UKE: pasmo 2600 MHz (LTE FDD)",
       "Aukcja na rezerwacje od 2 × 10 do 2 × 40 MHz w paśmie 2,6 GHz – pojemność LTE w miastach.",
       2015, 9, 1, 2015, 10, 20, 600000,
       {{10, 0.6f, 0, "2680–2690"}, {20, 1, 1, "2660–2680"}, {30, 1.5f, 1, "2650–2680"}, {40, 2.1f, 2, "2620–2660"}}},
      {"ext2100", 2100, "Aukcja UKE: dodatkowe bloki 2100 MHz",
       "Prezes UKE rozdysponowuje wolne bloki 2,1 GHz. Wygrany blok dolicza się do posiadanej rezerwacji i zwiększa pojemność UMTS 2100.",
       2017, 3, 1, 2017, 4, 28, 500000,
       {{5, 0.7f, 1, "2130–2135"}, {10, 1.2f, 2, "2130–2140"}}, true},
      {"nr3600", 3600, "Aukcja UKE: pasmo 3,4–3,8 GHz (5G)",
       "Aukcja na bloki od 60 do 120 MHz w paśmie C (3,4–3,8 GHz) dla sieci 5G.", 2023, 7, 1, 2023, 10, 10, 1500000,
       {{60, 0.6f, 0, "3400–3460"}, {80, 0.8f, 1, "3480–3560"}, {100, 1, 1, "3500–3600"}, {120, 1.4f, 2, "3600–3720"}}},
      {"ext3600", 3600, "Aukcja UKE: dodatkowe bloki 3,6 GHz",
       "Druga aukcja w paśmie C. Wygrany blok dolicza się do posiadanej rezerwacji – szerszy kanał 5G to większa pojemność.",
       2025, 3, 3, 2025, 4, 30, 900000,
       {{20, 0.5f, 1, "3720–3740"}, {50, 1, 1, "3720–3770"}, {80, 1.5f, 2, "3720–3800"}}, true},
      {"b700", 700, "Aukcja UKE: pasmo 700 MHz",
       "Aukcja na rezerwacje w paśmie 703–733 / 758–788 MHz – zasięg 5G i LTE.", 2024, 3, 1, 2024, 4, 30, 1200000,
       {{5, 0.6f, 0, "758–763"}, {10, 1, 1, "763–773"}, {15, 1.6f, 2, "773–788"}}},
  };
  return A;
}

float bandRefMhz(int lic) {
  switch (lic) {
    case 2100: return 15;
    case 9021: return 5;
    case 2600: return 20;
    case 2595: return 25;   // TDD: jeden kanał na oba kierunki, ok. 3/4 czasu na wysyłanie – 25 MHz daje tyle co 2 × 20 MHz FDD
    case 3600: return 100;
    default: return 10;   // 700, 800, 900, 1800
  }
}

std::string mhzText(int lic, float mhz) {
  char b[32];
  std::snprintf(b, sizeof(b), std::abs(mhz - std::round(mhz)) < 0.05f ? "%.0f MHz" : "%.1f MHz", mhz);
  std::string s = b;
  if (size_t p = s.find('.'); p != std::string::npos) s[p] = ',';
  return lic == 3600 || lic == 2595 ? s : "2 × " + s;
}

const char* blockQuality(float q) { return q < 0.5f ? "zakłócany" : q < 1.5f ? "zwykły" : "czysty"; }

double minutesOf(int y, int m, int d, int h) {
  std::tm a{}, b{};
  a.tm_year = 2000 - 1900;
  a.tm_mon = 2;
  a.tm_mday = 1;
  b.tm_year = y - 1900;
  b.tm_mon = m - 1;
  b.tm_mday = d;
  b.tm_hour = h;
  return double(timegm(&b) - timegm(&a)) / 60.0;
}
