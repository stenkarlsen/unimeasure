// Hjelpefunksjoner for nivåmåleren.
// Holdes enkle og uten avhengigheter, så de er lette å lese og teste.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace nivamaler {

// Maks antall kalibreringspunkter som lagres.
static constexpr int MAX_POINTS = 16;
using PointArray = std::array<float, MAX_POINTS>;

// Lydhastighet i luft ved temperatur t (°C), i m/s.
inline float speed_of_sound(float t_c) {
  if (std::isnan(t_c)) t_c = 20.0f;
  return 331.3f + 0.606f * t_c;
}

// ESPHome-sensoren regner med 343 m/s. Korrigerer avstanden for faktisk temperatur.
inline float compensate_distance(float raw_m, float t_c) {
  return raw_m * speed_of_sound(t_c) / 343.0f;
}

inline float median(std::vector<float> v) {
  if (v.empty()) return NAN;
  std::sort(v.begin(), v.end());
  size_t n = v.size();
  return (n % 2) ? v[n / 2] : 0.5f * (v[n / 2 - 1] + v[n / 2]);
}

inline float stddev(const std::vector<float> &v) {
  if (v.size() < 2) return 0.0f;
  float m = 0;
  for (float x : v) m += x;
  m /= v.size();
  float s = 0;
  for (float x : v) s += (x - m) * (x - m);
  return std::sqrt(s / (v.size() - 1));
}

// Fjerner verdier som ligger langt unna medianen (støy, falske ekko).
inline std::vector<float> reject_outliers(const std::vector<float> &v, float max_dev_cm) {
  float med = median(v);
  std::vector<float> out;
  for (float x : v)
    if (std::fabs(x - med) <= max_dev_cm) out.push_back(x);
  return out;
}

// Volum (liter) fra avstand (cm), ved lineær interpolasjon mellom
// kalibreringspunktene. Punktene er sortert etter stigende volum
// (og dermed synkende avstand).
inline float volume_from_distance(float d_cm, const PointArray &dist, const PointArray &vol, int n) {
  if (n < 2 || std::isnan(d_cm)) return NAN;
  // Over tomt-punktet (lenger unna enn tom tank): 0 liter.
  if (d_cm >= dist[0]) return 0.0f;
  for (int i = 0; i < n - 1; i++) {
    if (d_cm <= dist[i] && d_cm >= dist[i + 1]) {
      float span = dist[i] - dist[i + 1];
      if (span <= 0.0001f) return vol[i + 1];
      float f = (dist[i] - d_cm) / span;
      return vol[i] + f * (vol[i + 1] - vol[i]);
    }
  }
  // Høyere enn siste punkt: forleng den siste strekningen.
  float span = dist[n - 2] - dist[n - 1];
  if (span <= 0.0001f) return vol[n - 1];
  float slope = (vol[n - 1] - vol[n - 2]) / span;  // liter per cm
  return std::max(0.0f, vol[n - 1] + (dist[n - 1] - d_cm) * slope);
}

// Setter inn et punkt sortert etter volum. Finnes volumet fra før, erstattes det.
// Returnerer false hvis listen er full.
inline bool insert_point(PointArray &dist, PointArray &vol, int &n, float d_cm, float v_l) {
  for (int i = 0; i < n; i++) {
    if (std::fabs(vol[i] - v_l) < 0.001f) {
      dist[i] = d_cm;
      return true;
    }
  }
  if (n >= MAX_POINTS) return false;
  int pos = n;
  while (pos > 0 && vol[pos - 1] > v_l) {
    vol[pos] = vol[pos - 1];
    dist[pos] = dist[pos - 1];
    pos--;
  }
  vol[pos] = v_l;
  dist[pos] = d_cm;
  n++;
  return true;
}

// Sjekker at mer væske gir kortere avstand hele veien.
inline bool points_consistent(const PointArray &dist, int n) {
  for (int i = 0; i < n - 1; i++)
    if (dist[i + 1] >= dist[i]) return false;
  return true;
}

inline void remove_point(PointArray &dist, PointArray &vol, int &n, int idx) {
  if (idx < 0 || idx >= n) return;
  for (int i = idx; i < n - 1; i++) {
    dist[i] = dist[i + 1];
    vol[i] = vol[i + 1];
  }
  n--;
}

// Batteriprosent fra hvilespenning for én Li-ion-celle.
inline int battery_percent(float v) {
  static const float V[] = {3.30f, 3.40f, 3.50f, 3.60f, 3.70f, 3.80f, 3.90f, 4.00f, 4.10f, 4.20f};
  static const float P[] = {0, 5, 10, 20, 35, 50, 65, 80, 90, 100};
  if (std::isnan(v)) return -1;
  if (v <= V[0]) return 0;
  if (v >= V[9]) return 100;
  for (int i = 0; i < 9; i++)
    if (v < V[i + 1]) return (int) std::lround(P[i] + (v - V[i]) / (V[i + 1] - V[i]) * (P[i + 1] - P[i]));
  return 100;
}

// Norsk tallformat med desimalkomma: 23,4
inline std::string fmt1(float x) {
  if (std::isnan(x)) return "––";
  char buf[16];
  snprintf(buf, sizeof(buf), "%.1f", x);
  for (char *p = buf; *p; p++)
    if (*p == '.') *p = ',';
  return std::string(buf);
}

inline std::string fmt2(float x) {
  if (std::isnan(x)) return "––";
  char buf[16];
  snprintf(buf, sizeof(buf), "%.2f", x);
  for (char *p = buf; *p; p++)
    if (*p == '.') *p = ',';
  return std::string(buf);
}

inline std::string fmt0(float x) {
  if (std::isnan(x)) return "––";
  char buf[16];
  snprintf(buf, sizeof(buf), "%.0f", x);
  return std::string(buf);
}

// Liste over punktene som tekst, til skjermen.
inline std::string points_text(const PointArray &dist, const PointArray &vol, int n) {
  if (n == 0) return "Ingen punkter ennå.";
  std::string s;
  for (int i = 0; i < n; i++) {
    s += fmt1(vol[i]) + " L   " + fmt1(dist[i]) + " cm";
    if (i < n - 1) s += "\n";
  }
  return s;
}

}  // namespace nivamaler
