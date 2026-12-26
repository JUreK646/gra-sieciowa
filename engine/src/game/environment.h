#pragma once
// Otoczenie: pora dnia (położenie słońca), pora roku, pogoda (chmury, deszcz, śnieg), pokrywa śnieżna.
// Liczone z zegara gry (start: 1 marca 2000, Polska ~51.4°N).

#include <cstdint>
#include <string>
#include "render/renderer.h"

struct GameDate {
  int year = 2000, month = 3, day = 1, hour = 8, minute = 0, wday = 3, yday = 60;   // month 1..12, yday 0..365
  float hourF = 8.f;
};
GameDate gameDate(double minutes);

class Environment {
public:
  // stan pogody (zapisywany)
  float cloud = 0.3f, precip = 0.f, temp = 6.f, wind = 0.5f;
  float snowCover = 0.f, wet = 0.f;
  float targetCloud = 0.3f, targetPrecip = 0.f, tempOffset = 0.f;
  double nextChange = 0;   // minuta gry następnej zmiany pogody
  uint32_t rng = 12345;
  bool flashlight = false;

  /** dt w minutach gry */
  void update(double minutes, double dtMin);
  EnvParams params(double minutes) const;
  std::string weatherLabel() const;   // „Słonecznie, 14°C” itp.
  bool snowing() const { return precip > 0.05f && temp < 0.8f; }

private:
  float rand01();
  float climateTemp(const GameDate& d) const;
};
