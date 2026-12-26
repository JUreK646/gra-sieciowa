"""
Wspólny opis urządzeń 19" (milimetry) – używany przez:
  * tools/make_device_atlas.py  – rysuje panele czołowe do tekstury (PIL),
  * tools/blender/generate_map01.py – buduje geometrię, gniazda i porty gry.

Układ: x od lewej krawędzi panelu (0..483), y od dołu panelu (0..U*44.45).
Typ portu: 'rj45' (dane / E1), 'power' (zaciski −48 V), 'ac' (gniazdo CEE 230 V), 'sfp' (światłowód CPRI).
Marki są fikcyjne.
"""

U_MM = 44.45
PANEL_W = 483.0
PX_PER_MM = 3.0           # rozdzielczość tekstury
ATLAS_W, ATLAS_H = 3072, 2048

RJ45 = (11.7, 13.6)       # szer., wys. gniazda
POWER = (16.0, 12.0)
SFP = (14.0, 9.5)          # klatka SFP (światłowód CPRI)


def _row(prefix, names, x0, y, dx, kind='rj45'):
    return [(f'{prefix}{i}' if names is None else names[i][0], (f'Port {i}' if names is None else names[i][1]), kind, x0 + (i if names else i - 1) * dx, y)
            for i in (range(len(names)) if names else range(1, 1 + 8))]


def switch_ports():
    ports = []
    for i in range(16):
        col, row = i // 2, i % 2
        x = 150 + col * 19.0
        y = 28.0 if row == 0 else 13.0
        ports.append((f'p{i + 1}', f'Port {i + 1}', 'rj45', x, y))
    return ports


def patch_ports():
    names = [('office', 'Biuro – komputer'), ('tower', 'Wieża (BTS)')] + [(f'p{i}', f'Gniazdo {i}') for i in range(3, 13)]
    return [(pid, pn, 'rj45', 60 + i * 30.0, 20.0) for i, (pid, pn) in enumerate(names)]


DEVICES = {
    # ---------------- szafa w garażu
    'ups': dict(name='Zasilacz UPS 1400 VA', units=2, face=(38, 39, 42), brand='PowerSafe 1400', ports=[],
                leds=[(300, 60, 'green', 'ONLINE'), (315, 60, 'amber', 'BAT'), (330, 60, 'off', 'FAULT')],
                extra=['lcd', 'buttons', 'vents']),
    'server': dict(name='Serwer WWW / poczta', units=2, face=(54, 56, 60), brand='Proxima S200',
                   ports=[('eth0', 'Sieć', 'rj45', 40.0, 20.0)],
                   leds=[(40, 60, 'green', 'PWR'), (55, 60, 'amber', 'HDD')], extra=['drives', 'cdrom']),
    'switch': dict(name='Przełącznik 16 × 10/100', units=1, face=(210, 208, 200), brand='NetWave 16',
                   ports=switch_ports(), leds=[(470 - i * 6, 33, 'green', '') for i in range(4)], extra=['portleds']),
    'router': dict(name='Router 2621', units=1, face=(44, 72, 110), brand='Teletronik 2621',
                   ports=[('wan', 'WAN (E1)', 'rj45', 230.0, 20.0), ('lan0', 'LAN 0', 'rj45', 270.0, 20.0), ('lan1', 'LAN 1', 'rj45', 300.0, 20.0)],
                   leds=[(400, 26, 'green', 'PWR'), (415, 26, 'green', 'ACT'), (430, 26, 'amber', 'WAN')], extra=['console']),
    'patch': dict(name='Panel krosowy', units=1, face=(30, 31, 33), brand='', ports=patch_ports(), leds=[], extra=['numbers']),
    'cpe': dict(name='NordaNet CPE · E1', units=1, face=(22, 52, 120), brand='NordaNet',
                ports=[('lan', 'LAN', 'rj45', 320.0, 20.0)],
                leds=[(380, 26, 'green', 'PWR'), (395, 26, 'green', 'E1'), (410, 26, 'green', 'LAN')], extra=['e1stub']),
    # ---------------- szafa stacji pod wieżą
    'bbu': dict(name='BBU – jednostka pasma podstawowego', units=2, face=(176, 178, 180), brand='Teletronik BBU 2000',
                ports=[('e1', 'E1 (transmisja)', 'rj45', 250.0, 46.0), ('pwr', 'Zasilanie −48 V', 'power', 420.0, 20.0),
                       ('cpri0', 'CPRI 0 – światłowód do RRU', 'sfp', 300.0, 46.0),
                       ('cpri1', 'CPRI 1 – światłowód do RRU', 'sfp', 322.0, 46.0),
                       ('cpri2', 'CPRI 2 – światłowód do RRU', 'sfp', 344.0, 46.0),
                       ('cpri3', 'CPRI 3 – światłowód do RRU', 'sfp', 366.0, 46.0),
                       ('cpri4', 'CPRI 4 – światłowód do RRU', 'sfp', 388.0, 46.0),
                       ('cpri5', 'CPRI 5 – światłowód do RRU', 'sfp', 410.0, 46.0),
                       ('cpri6', 'CPRI 6 – światłowód do RRU', 'sfp', 432.0, 46.0),
                       ('cpri7', 'CPRI 7 – światłowód do RRU', 'sfp', 300.0, 20.0),
                       ('cpri8', 'CPRI 8 – światłowód do RRU', 'sfp', 322.0, 20.0),
                       ('cpri9', 'CPRI 9 – światłowód do RRU', 'sfp', 344.0, 20.0),
                       ('cpri10', 'CPRI 10 – światłowód do RRU', 'sfp', 366.0, 20.0),
                       ('cpri11', 'CPRI 11 – światłowód do RRU', 'sfp', 388.0, 20.0)],   # CPRI 0–6 górny rząd, 7–11 dolny
                leds=[(250, 72, 'green', 'RUN'), (265, 72, 'amber', 'ALM'), (280, 72, 'green', 'E1')], extra=['boards', 'fans']),
    'psu': dict(name='Zasilacz −48 V / prostownik', units=2, face=(170, 172, 174), brand='PowerSafe Rectifier −48 V',
                ports=[('dc1', 'Wyjście −48 V A', 'power', 382.0, 62.0), ('dc2', 'Wyjście −48 V B', 'power', 382.0, 38.0),
                       ('bat', 'Akumulatory', 'power', 382.0, 14.0),
                       ('rru1', 'Wyjście −48 V RRU 1', 'power', 414.0, 62.0), ('rru2', 'Wyjście −48 V RRU 2', 'power', 414.0, 38.0),
                       ('rru3', 'Wyjście −48 V RRU 3', 'power', 414.0, 14.0), ('ac', 'Wejście 230 V AC', 'ac', 455.0, 44.0),
                       ('rru4', 'Wyjście −48 V RRU 4', 'power', 350.0, 62.0), ('rru5', 'Wyjście −48 V RRU 5', 'power', 350.0, 38.0),
                       ('rru6', 'Wyjście −48 V RRU 6', 'power', 350.0, 14.0),
                       ('rru7', 'Wyjście −48 V RRU 7', 'power', 318.0, 62.0), ('rru8', 'Wyjście −48 V RRU 8', 'power', 318.0, 38.0),
                       ('rru9', 'Wyjście −48 V RRU 9', 'power', 318.0, 14.0),
                       ('rru10', 'Wyjście −48 V RRU 10', 'power', 286.0, 62.0), ('rru11', 'Wyjście −48 V RRU 11', 'power', 286.0, 38.0),
                       ('rru12', 'Wyjście −48 V RRU 12', 'power', 286.0, 14.0)],
                leds=[], extra=['rectifiers']),
    'tx': dict(name='Moduł transmisji E1', units=1, face=(60, 62, 66), brand='Teletronik MUX 4×E1',
               ports=[('line', 'Linia (z DDF)', 'rj45', 240.0, 20.0), ('e1', 'E1 do BBU 1', 'rj45', 280.0, 20.0),
                      ('e2', 'E1 do BBU 2', 'rj45', 320.0, 20.0), ('e3', 'E1 do BBU 3', 'rj45', 360.0, 20.0)],
               leds=[(410, 26, 'green', 'SYNC'), (425, 26, 'green', 'E1'), (440, 26, 'off', 'ALM')], extra=[]),
    'battery': dict(name='Akumulatory 48 V 100 Ah', units=3, face=(24, 24, 26), brand='PowerSafe 48V 100Ah',
                    ports=[('dc', 'Zaciski DC', 'power', 420.0, 60.0)], leds=[], extra=['batlabel']),
    'ddf': dict(name='Przełącznica DDF', units=1, face=(36, 37, 40), brand='DDF',
                ports=[('garage', 'Do garażu', 'rj45', 120.0, 20.0), ('out1', 'Wyjście 1', 'rj45', 180.0, 20.0),
                       ('out2', 'Wyjście 2', 'rj45', 240.0, 20.0)], leds=[], extra=['numbers']),
}

GARAGE_RACK = ['ups', 'server', 'switch', 'router', 'patch', 'cpe']   # od dołu
CEE = 18.0   # gniazdo siłowe 230 V (niebieskie, 3 bolce)
TOWER_DEVICES = ['bbu', 'psu', 'tx', 'battery']


def atlas_layout():
    """prostokąty paneli w teksturze (px): id -> (x, y, w, h)"""
    out = {}
    col_w = int(PANEL_W * PX_PER_MM)
    x, y = 0, 0
    for did in GARAGE_RACK + TOWER_DEVICES + ['ddf']:
        h = int(DEVICES[did]['units'] * U_MM * PX_PER_MM)
        if y + h > ATLAS_H:
            x += col_w + 8
            y = 0
        out[did] = (x, y, col_w, h)
        y += h + 8
    return out


def uv_rect(did):
    """prostokąt UV (współrzędne obrazu 0..1, początek w lewym górnym rogu)"""
    x, y, w, h = atlas_layout()[did]
    return (x / ATLAS_W, y / ATLAS_H, (x + w) / ATLAS_W, (y + h) / ATLAS_H)


# tabliczki / napisy marek (wolny obszar atlasu, druga kolumna): nazwa -> (x, y, w, h, tło, kolor tekstu, tekst)
LABELS = {
    'kathrein': (1457, 600, 640, 120, (236, 238, 240), (22, 70, 150), 'KATHREIN'),
    'huawei': (1457, 740, 640, 120, (236, 236, 236), (200, 16, 30), 'HUAWEI'),
    'nokia': (1457, 880, 640, 120, (230, 232, 236), (18, 65, 145), 'NOKIA'),
    'ericsson': (1457, 1020, 640, 120, (225, 228, 232), (30, 40, 60), 'ERICSSON'),
    'kurier': (2117, 600, 780, 200, (250, 200, 20), (25, 25, 25), 'KURIER 24h'),
    'operator': (2117, 820, 780, 200, (20, 70, 160), (255, 255, 255), 'SERWIS SIECI GSM'),
    'iveco': (1457, 1160, 640, 110, (18, 18, 20), (205, 208, 212), 'IVECO'),
    'daily': (1457, 1290, 400, 90, (210, 212, 216), (40, 42, 46), 'DAILY 35S12'),
    'plate': (1877, 1290, 520, 115, (245, 245, 240), (20, 20, 22), 'RA 2000K'),
    'plate2': (1877, 1420, 520, 115, (245, 245, 240), (20, 20, 22), 'WE 4711C'),
    'pem': (2117, 1040, 780, 110, (0, 128, 72), (255, 255, 255), 'POMIARY PEM'),
    'plate3': (1877, 1550, 520, 115, (245, 245, 240), (20, 20, 22), 'WA 31207'),
    'crew': (2117, 1170, 780, 110, (230, 120, 20), (255, 255, 255), 'TELMONT · MONTAŻ GSM'),
    'plate4': (1877, 1680, 520, 115, (245, 245, 240), (20, 20, 22), 'PO 8812T'),
    'commscope': (2417, 1300, 640, 120, (236, 238, 240), (0, 92, 170), 'CommScope'),
    'rfs': (2417, 1440, 640, 120, (236, 238, 240), (210, 30, 40), 'RFS'),
    'zte': (2417, 1580, 640, 120, (232, 235, 238), (0, 110, 190), 'ZTE'),
    'andrew': (2417, 1720, 640, 120, (240, 241, 242), (180, 20, 30), 'ANDREW'),
    'alcatel': (2417, 1860, 640, 120, (232, 234, 238), (90, 30, 120), 'Alcatel·Lucent'),
}


def label_uv(name):
    x, y, w, h = LABELS[name][:4]
    return (x / ATLAS_W, y / ATLAS_H, (x + w) / ATLAS_W, (y + h) / ATLAS_H)
