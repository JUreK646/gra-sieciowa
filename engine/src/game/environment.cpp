#include "game/environment.h"
#include <cmath>
#include <ctime>

namespace {
constexpr float PI_F = 3.14159265358979f;
constexpr float LAT = 51.4f;   // szerokość geograficzna (centralna Polska)
constexpr float LON = 20.0f;   // długość geograficzna
// średnie temperatury miesięcy (°C) i szansa na opad w danym okresie pogody
const float MONTH_T[12] = {-2.f, -1.f, 3.f, 8.f, 14.f, 17.f, 19.f, 18.f, 14.f, 9.f, 4.f, 0.f};
const float MONTH_RAIN[12] = {0.32f, 0.3f, 0.28f, 0.26f, 0.3f, 0.33f, 0.33f, 0.3f, 0.27f, 0.28f, 0.34f, 0.35f};
float smooth(float a, float b, float x) {
  float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
  return t * t * (3 - 2 * t);
}
// czas letni w Polsce: ostatnia niedziela marca – ostatnia niedziela października (przybliżenie: 25.03–28.10)
bool summerTime(const GameDate& d) {
  int k = d.month * 100 + d.day;
  return k >= 325 && k < 1028;
}
}  // namespace

GameDate gameDate(double minutes) {
  std::tm t{};
  t.tm_year = 2000 - 1900;
  t.tm_mon = 2;
  t.tm_mday = 1;
  t.tm_min = int(minutes);
  std::time_t tt = timegm(&t);
  std::tm g = *gmtime(&tt);
  GameDate d;
  d.year = g.tm_year + 1900;
  d.month = g.tm_mon + 1;
  d.day = g.tm_mday;
  d.hour = g.tm_hour;
  d.minute = g.tm_min;
  d.wday = g.tm_wday;
  d.yday = g.tm_yday;
  d.hourF = g.tm_hour + (g.tm_min + float(minutes - std::floor(minutes))) / 60.f;
  return d;
}

float Environment::rand01() {
  rng ^= rng << 13;
  rng ^= rng >> 17;
  rng ^= rng << 5;
  return (rng & 0xffffff) / float(0x1000000);
}

float Environment::climateTemp(const GameDate& d) const {
  // płynnie między środkami miesięcy
  float m = (d.month - 1) + (d.day - 15.f) / 30.f;
  int m0 = (int(std::floor(m)) + 12) % 12, m1 = (m0 + 1) % 12;
  float f = m - std::floor(m);
  float base = MONTH_T[m0] * (1 - f) + MONTH_T[m1] * f;
  float amp = 2.5f + 3.f * std::max(0.f, std::sin((d.yday - 80) / 365.f * 2 * PI_F));   // latem większe wahania
  amp *= 1.f - 0.6f * cloud;
  return base + amp * std::sin((d.hourF - 9.f) / 24.f * 2 * PI_F);
}

void Environment::update(double minutes, double dtMin) {
  if (dtMin <= 0) return;
  GameDate d = gameDate(minutes);
  float h = float(dtMin / 60.0);   // godziny gry
  // zmiana pogody co 2–9 godzin
  if (minutes >= nextChange) {
    float r = rand01();
    float rainP = MONTH_RAIN[d.month - 1];
    if (r < rainP) {
      targetCloud = 0.9f + 0.1f * rand01();
      targetPrecip = 0.25f + 0.75f * rand01() * rand01();
    } else if (r < rainP + 0.25f) {
      targetCloud = 0.7f + 0.2f * rand01();
      targetPrecip = 0;
    } else if (r < rainP + 0.55f) {
      targetCloud = 0.3f + 0.3f * rand01();
      targetPrecip = 0;
    } else {
      targetCloud = 0.05f + 0.15f * rand01();
      targetPrecip = 0;
    }
    tempOffset = (rand01() - 0.5f) * 6.f;
    nextChange = minutes + 60.0 * (2.0 + 7.0 * rand01());
  }
  float k = 1.f - std::exp(-h * 0.9f);
  cloud += (targetCloud - cloud) * k;
  float pTarget = cloud > 0.75f ? targetPrecip : 0.f;
  precip += (pTarget - precip) * (1.f - std::exp(-h * 1.5f));
  temp = climateTemp(d) + tempOffset;
  wind = 0.35f + cloud * 0.5f + precip * 0.6f;
  // pokrywa śnieżna i wilgoć
  if (precip > 0.05f && temp < 0.8f) snowCover = std::min(1.f, snowCover + precip * 0.09f * h);
  if (temp > 0.5f) snowCover = std::max(0.f, snowCover - (0.006f * temp + (precip > 0.05f ? 0.03f : 0.f)) * h);
  if (precip > 0.05f && temp >= 0.8f) wet = std::min(1.f, wet + precip * 0.8f * h);
  else wet = std::max(0.f, wet - (0.04f + 0.12f * (1.f - cloud) * (temp > 5.f ? 1.f : 0.4f)) * h);
}

EnvParams Environment::params(double minutes) const {
  GameDate d = gameDate(minutes);
  EnvParams e;
  // --- położenie słońca
  float decl = glm::radians(23.44f) * std::sin(2 * PI_F * (284 + d.yday + 1) / 365.f);
  float solar = d.hourF - (summerTime(d) ? 2.f : 1.f) + LON / 15.f;   // czas słoneczny
  float H = glm::radians(15.f * (solar - 12.f));
  float lat = glm::radians(LAT);
  float sinEl = std::sin(lat) * std::sin(decl) + std::cos(lat) * std::cos(decl) * std::cos(H);
  float el = std::asin(std::clamp(sinEl, -1.f, 1.f));
  float az = std::atan2(std::sin(H), std::cos(H) * std::sin(lat) - std::tan(decl) * std::cos(lat)) + PI_F;   // od północy, w prawo
  vec3 sunDir(std::cos(el) * std::sin(az), std::sin(el), -std::cos(el) * std::cos(az));   // północ = -Z
  float night = smooth(0.08f, -0.14f, sinEl);
  float dayF = smooth(-0.12f, 0.25f, sinEl);
  // barwa nieba: noc -> złota godzina -> dzień
  vec3 nightT(0.016f, 0.02f, 0.038f), golden(1.0f, 0.74f, 0.55f), dayC(1.f);
  vec3 tint = glm::mix(nightT, glm::mix(golden, dayC, smooth(0.04f, 0.32f, sinEl)), dayF);
  tint *= glm::mix(1.f, 0.6f, cloud * cloud);
  e.skyTint = tint;
  e.night = night;
  e.stars = night * std::clamp(1.f - cloud * 1.3f, 0.f, 1.f);
  e.overcast = smooth(0.35f, 0.95f, cloud);
  if (sinEl > -0.04f) {
    e.sunDir = glm::normalize(sunDir + vec3(0, 0.03f, 0));
    e.sunIntensity = 7.5f * smooth(-0.04f, 0.12f, sinEl) * (1.f - 0.93f * smooth(0.5f, 0.95f, cloud));
    e.sunColor = glm::mix(vec3(1.0f, 0.48f, 0.2f), vec3(1.0f, 0.96f, 0.9f), smooth(0.0f, 0.35f, sinEl));
  } else {
    // światło księżyca (uproszczenie: naprzeciw słońca)
    e.sunDir = glm::normalize(vec3(-sunDir.x, std::max(0.45f, -sunDir.y), -sunDir.z));
    e.sunIntensity = 0.35f * night * (1.f - 0.9f * cloud);
    e.sunColor = vec3(0.55f, 0.65f, 0.95f);
  }
  // --- pora roku
  float doy = float(d.yday);
  e.autumn = doy >= 255 ? smooth(255.f, 290.f, doy) : 0.f;
  e.bare = doy >= 290 ? smooth(295.f, 328.f, doy) : (doy < 125 ? 1.f - smooth(98.f, 125.f, doy) : 0.f);
  if (doy < 125) e.autumn = 0.f;
  e.snow = snowCover;
  e.wet = wet;
  e.precip = precip;
  e.precipSnow = temp < 0.8f;
  e.fogMul = 1.f + cloud * 0.8f + precip * 3.f;
  e.exposure = glm::mix(1.0f, 2.6f, night) * (1.f + 0.25f * e.overcast * dayF);
  e.wind = wind;
  e.windDir = glm::normalize(vec2(0.8f, 0.6f));
  e.flashlight = flashlight ? 9.f : 0.f;
  return e;
}

std::string Environment::weatherLabel() const {
  const char* w = precip > 0.05f ? (temp < 0.8f ? "Śnieg" : (precip > 0.6f ? "Ulewa" : "Deszcz"))
                  : cloud > 0.75f ? "Pochmurno"
                  : cloud > 0.35f ? "Częściowe zachmurzenie"
                                  : "Bezchmurnie";
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%s, %+.0f°C", w, temp);
  return buf;
}
