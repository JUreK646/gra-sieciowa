// Konwerter dźwięków do gry: dowolny WAV/MP3/FLAC/OGG -> mono 16 bit 44.1 kHz WAV.
// sndconv in out [start_s] [len_s] [loop_fade_s] [gain_db] [lowpass_hz]
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#undef STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

int main(int argc, char** argv) {
  if (argc < 3) { std::fprintf(stderr, "uzycie: sndconv in out [start] [len] [fade] [gain_db] [lowpass]\n"); return 1; }
  double start = argc > 3 ? std::atof(argv[3]) : 0, len = argc > 4 ? std::atof(argv[4]) : 0, fade = argc > 5 ? std::atof(argv[5]) : 0;
  double gainDb = argc > 6 ? std::atof(argv[6]) : 0, lp = argc > 7 ? std::atof(argv[7]) : 0;
  const int SR = 44100;
  ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 1, SR);
  ma_decoder dec;
  if (ma_decoder_init_file(argv[1], &cfg, &dec) != MA_SUCCESS) { std::fprintf(stderr, "nie moge otworzyc %s\n", argv[1]); return 2; }
  std::vector<float> all;
  float buf[4096];
  for (;;) {
    ma_uint64 got = 0;
    ma_decoder_read_pcm_frames(&dec, buf, 4096, &got);
    if (!got) break;
    all.insert(all.end(), buf, buf + got);
  }
  ma_decoder_uninit(&dec);
  if (start < 0) {   // automatycznie: od pierwszego głośnego fragmentu (−10 ms)
    float pk0 = 1e-6f;
    for (float v : all) pk0 = std::max(pk0, std::fabs(v));
    size_t i = 0;
    while (i < all.size() && std::fabs(all[i]) < pk0 * 0.04f) i++;
    start = std::max(0.0, double(i) / SR - 0.01);
  }
  size_t s0 = size_t(start * SR), n = len > 0 ? size_t(len * SR) : all.size() - std::min(s0, all.size());
  if (s0 >= all.size()) s0 = 0;
  n = std::min(n, all.size() - s0);
  std::vector<float> x(all.begin() + s0, all.begin() + s0 + n);
  // usunięcie składowej stałej
  double m = 0;
  for (float v : x) m += v;
  m /= std::max<size_t>(x.size(), 1);
  for (float& v : x) v -= float(m);
  if (lp > 0) {   // prosty filtr dolnoprzepustowy (2 x 1-biegunowy)
    float a = std::exp(-2.f * 3.14159265f * float(lp) / SR), y1 = 0, y2 = 0;
    for (float& v : x) { y1 = (1 - a) * v + a * y1; y2 = (1 - a) * y1 + a * y2; v = y2; }
  }
  // pętla: przenikanie końca w początek
  if (fade > 0 && x.size() > size_t(fade * SR) * 2) {
    size_t f = size_t(fade * SR);
    std::vector<float> y(x.begin(), x.end() - f);
    for (size_t i = 0; i < f; i++) {
      float t = float(i) / f;
      y[i] = x[i] * std::sqrt(t) + x[x.size() - f + i] * std::sqrt(1 - t);
    }
    x = y;
  }
  if (fade <= 0 && x.size() > 400)   // krótkie wyciszenie końca (bez trzasku)
    for (size_t i = 0; i < 400; i++) x[x.size() - 1 - i] *= float(i) / 400.f;
  // normalizacja do -1 dBFS (+ korekta)
  float pk = 1e-6f;
  for (float v : x) pk = std::max(pk, std::fabs(v));
  float g = float(std::pow(10.0, (-1.0 + gainDb) / 20.0)) / pk;
  FILE* f = std::fopen(argv[2], "wb");
  if (!f) return 3;
  auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
  auto w16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
  uint32_t data = uint32_t(x.size() * 2);
  std::fwrite("RIFF", 1, 4, f); w32(36 + data); std::fwrite("WAVEfmt ", 1, 8, f);
  w32(16); w16(1); w16(1); w32(SR); w32(SR * 2); w16(2); w16(16);
  std::fwrite("data", 1, 4, f); w32(data);
  for (float v : x) {
    int s = int(std::lround(std::clamp(v * g, -1.f, 1.f) * 32767));
    int16_t q = int16_t(s);
    std::fwrite(&q, 2, 1, f);
  }
  std::fclose(f);
  std::printf("%s: %.1f s\n", argv[2], x.size() / double(SR));
  return 0;
}
