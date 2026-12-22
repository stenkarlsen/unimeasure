// Hjelpefunksjoner for nivåmåleren.
// Holdes enkle og uten avhengigheter, så de er lette å lese og teste.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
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

inline std::string fmt3(float x) {
  if (std::isnan(x)) return "–,–––";
  char buf[16];
  snprintf(buf, sizeof(buf), "%.3f", x);
  for (char *p = buf; *p; p++)
    if (*p == '.') *p = ',';
  return std::string(buf);
}

// ====================================================================
// Trådløst: RAPT Pill og målehode
// Begge sender små Bluetooth-pakker (annonseringer) som skjermen lytter på.
// ====================================================================

static constexpr uint16_t RAPT_COMPANY_ID = 0x4152;  // "RA" – starten på "RAPT"
static constexpr uint16_t HEAD_COMPANY_ID = 0xFFFF;  // Bluetooth-nummeret som er satt av til egne tester
static constexpr int MAX_PILLS = 4;
static constexpr int HISTORY_POINTS = 2016;    // 14 døgn med ett punkt hvert 10. minutt
static constexpr int HISTORY_STEP_S = 600;     // sekunder mellom punktene
static constexpr int POINTS_PER_DAY = 144;
static constexpr int GRAPH_MAX_POINTS = 240;   // grafen tegnes med høyst så mange punkter
static constexpr uint32_t HISTORY_MAGIC = 0x554D4831;  // "UMH1": kjennemerke for lagret graf

inline uint16_t be16(const uint8_t *p) { return (uint16_t) ((p[0] << 8) | p[1]); }
inline float be_float(const uint8_t *p) {
  uint32_t u = ((uint32_t) p[0] << 24) | ((uint32_t) p[1] << 16) | ((uint32_t) p[2] << 8) | (uint32_t) p[3];
  float f;
  memcpy(&f, &u, sizeof(f));
  return f;
}

// ---------- RAPT Pill ----------
// Vanlig måling er dokumentert i det åpne prosjektet rapt-ble: 23 byte etter produsentnummeret,
// "PT", versjon, ... temperatur, SG, batteri.
// Fastvare 2.0 (fra oktober 2026) sender i tillegg en pakke på 24 byte, type 0xB7, flere ganger i
// minuttet når Pillen er våken eller lader. Den er ikke offisielt dokumentert. Oppsettet er hentet
// fra sbaird123/rapt-brewing-hacs og sairon/rapt-ble#35, som er kommet fram til det samme.
struct PillReading {
  float temp_c{NAN};
  float sg{NAN};        // NAN når SG ikke gir mening, typisk fordi Pillen ikke flyter i væske
  float sg_raw{NAN};    // det Pillen faktisk sendte
  float velocity{NAN};  // SG-poeng per døgn, negativ når SG faller
  bool velocity_valid{false};
  int battery{-1};
  float tilt{NAN};      // grader fra loddrett: 0 = står rett opp, 90 = ligger flatt, 180 = på hodet
  bool extra{false};    // fra 24-bytepakken, som ikke følger det valgte intervallet
};

// Pillen regner ut SG fra hvor mye den heller. Ligger den ikke i væske, blir tallet meningsløst,
// men temperaturen er fortsatt riktig. Derfor forkastes bare SG, ikke hele målingen.
inline void set_pill_sg(PillReading &out, float sg) {
  out.sg_raw = sg;
  bool ok = !std::isnan(sg) && sg >= 0.9f && sg <= 1.2f;
  out.sg = ok ? sg : NAN;
  if (!ok) {
    out.velocity_valid = false;
    out.velocity = NAN;
  }
}

// Lengderetningen til Pillen er x-aksen. Flytende i vann heller den rundt 30 grader, i vørter mer.
inline float pill_tilt(float x, float y, float z) {
  float len = std::sqrt(x * x + y * y + z * z);
  if (len < 1.0f) return NAN;
  return std::acos(std::max(-1.0f, std::min(1.0f, x / len))) * 57.29578f;
}

inline bool parse_pill(const uint8_t *d, size_t n, PillReading &out) {
  out = PillReading{};
  if (n < 3 || d[0] != 'P' || d[1] != 'T') return false;
  if (n == 24 && d[2] == 0xB7) {
    uint16_t sg = be16(d + 10);
    int16_t temp = (int16_t) be16(d + 14);
    uint16_t batt = be16(d + 16);
    uint16_t tilt = be16(d + 12);
    if (sg == 0xFFFF || temp == INT16_MIN) return false;  // pakke uten måling
    out.extra = true;
    if (tilt <= 18000) out.tilt = tilt / 100.0f;
    out.temp_c = temp / 100.0f;
    if (batt <= 10000) out.battery = (int) std::lround(batt / 100.0f);
    set_pill_sg(out, sg / 10000.0f);
  } else if (n == 23 && d[2] >= 1) {
    if (d[2] >= 2) {
      out.velocity_valid = d[4] != 0;
      out.velocity = be_float(d + 5);
    }
    out.temp_c = be16(d + 9) / 128.0f - 273.15f;
    out.battery = std::min(100, std::max(0, (int) std::lround((int16_t) be16(d + 21) / 256.0f)));
    out.tilt = pill_tilt((int16_t) be16(d + 15), (int16_t) be16(d + 17), (int16_t) be16(d + 19));
    set_pill_sg(out, be_float(d + 11) / 1000.0f);
  } else {
    return false;
  }
  // Rimelighetssjekk, så støy ikke havner på skjermen.
  return !std::isnan(out.temp_c) && out.temp_c >= -20.0f && out.temp_c <= 110.0f;
}

// Beskriver en Pill-pakke som ikke ble brukt. Tom tekst betyr en kjent pakke uten måling.
inline void describe_rejected_pill(const uint8_t *d, size_t n, char *out, size_t out_size) {
  if (n == 9 && memcmp(d, "PTdPillG1", 9) == 0) return;
  if (n == 24 && d[2] == 0xB7) return;
  snprintf(out, out_size, "ukjent pakke, %u byte, type %02X", (unsigned) n, n > 2 ? (unsigned) d[2] : 0u);
}

// ---------- Krasjrapport ----------
static constexpr uint32_t CRASH_MAGIC = 0x554D4331;  // "UMC1"
struct CrashStore {
  uint32_t magic{0};
  char text[636]{0};
};

// Plukker det nyttige ut av én linje fra ESPHomes krasjrapport og legger det til i out.
// Adresselinjene («BT3: 0x42012345 ...») kortes ned til bare adressen, så alt får plass på ett bilde.
inline void add_crash_line(std::string &out, const char *message) {
  std::string m = message;
  size_t p = m.find("]: ");
  if (p != std::string::npos) m = m.substr(p + 3);
  p = m.find('\033');
  if (p != std::string::npos) m.resize(p);
  while (!m.empty() && (m.back() == ' ' || m.back() == '\n' || m.back() == '\r')) m.pop_back();
  size_t b = m.find_first_not_of(' ');
  if (b == std::string::npos) return;
  m = m.substr(b);
  if (m.find("CRASH DETECTED") != std::string::npos || m.find("addr2line") != std::string::npos) return;
  bool is_addr = (m[0] == 'B' || m[0] == 'b') && (m[1] == 'T' || m[1] == 't') && m.find("0x") != std::string::npos;
  if (is_addr) {
    size_t line = out.rfind('\n');
    line = line == std::string::npos ? 0 : line + 1;
    if (line < out.size()) out += out.compare(line, 2, "0x") == 0 ? " " : "\n";
    out += m.substr(m.find("0x"), 10);
    return;
  }
  if (m.compare(0, 11, "Captured by") == 0) m = "Fra forrige versjon";
  p = m.find("  (");
  if (p != std::string::npos) m.resize(p);
  // Årsaken og «other core» får egne linjer. Resten av nøkkeltallene deler én.
  bool own_line = m.compare(0, 6, "Reason") == 0 || m.compare(1, 9, "ther core") == 0;
  if (own_line) {
    if (!out.empty() && out.back() != '\n') out += "\n";
    out += m + "\n";
  } else {
    if (!out.empty() && out.back() != '\n') out += "  ·  ";
    out += m;
  }
}

// ---------- Målehode ----------
// Pakke etter produsentnummeret (11 byte, minste byte først):
//   'U' 'M'  versjon  flagg  avstand_mm(2)  temp_x100(2)  batteri_mV(2)  teller
struct HeadReading {
  bool echo_ok{false};
  bool temp_ok{false};
  float dist_m{NAN};  // slik ESPHome måler den (regnet med 343 m/s)
  float temp_c{NAN};
  float batt_v{NAN};
  uint8_t seq{0};
};

inline std::vector<uint8_t> build_head_packet(float dist_m, float temp_c, float batt_v, uint8_t seq) {
  bool echo_ok = !std::isnan(dist_m) && dist_m > 0.0f && dist_m < 6.0f;
  bool temp_ok = !std::isnan(temp_c) && temp_c > -40.0f && temp_c < 85.0f;
  uint16_t mm = echo_ok ? (uint16_t) std::lround(dist_m * 1000.0f) : 0;
  int16_t t = temp_ok ? (int16_t) std::lround(temp_c * 100.0f) : 0;
  uint16_t mv = std::isnan(batt_v) ? 0 : (uint16_t) std::lround(std::min(6.5f, std::max(0.0f, batt_v)) * 1000.0f);
  uint8_t flags = (echo_ok ? 1 : 0) | (temp_ok ? 2 : 0);
  return {
      (uint8_t) (HEAD_COMPANY_ID & 0xFF), (uint8_t) (HEAD_COMPANY_ID >> 8),
      'U', 'M', 1, flags,
      (uint8_t) (mm & 0xFF), (uint8_t) (mm >> 8),
      (uint8_t) ((uint16_t) t & 0xFF), (uint8_t) ((uint16_t) t >> 8),
      (uint8_t) (mv & 0xFF), (uint8_t) (mv >> 8),
      seq,
  };
}

inline bool parse_head(const uint8_t *d, size_t n, HeadReading &out) {
  if (n != 11 || d[0] != 'U' || d[1] != 'M' || d[2] != 1) return false;
  uint8_t flags = d[3];
  out.echo_ok = flags & 1;
  out.temp_ok = flags & 2;
  uint16_t mm = (uint16_t) (d[4] | (d[5] << 8));
  int16_t t = (int16_t) (d[6] | (d[7] << 8));
  uint16_t mv = (uint16_t) (d[8] | (d[9] << 8));
  out.dist_m = out.echo_ok ? mm / 1000.0f : NAN;
  out.temp_c = out.temp_ok ? t / 100.0f : NAN;
  out.batt_v = mv > 0 ? mv / 1000.0f : NAN;
  out.seq = d[10];
  return true;
}

// ---------- Tilstand på skjermen ----------
struct PillState {
  uint64_t mac{0};
  char name[8]{0};  // de siste tegnene i adressen, f.eks. "A1:B2"
  PillReading r{};
  int rssi{0};
  uint32_t last_ms{0};
  bool seen{false};
  bool restored{false};       // målingen er hentet fra flash etter en omstart, Pillen er ikke hørt ennå
  uint32_t restored_epoch{0};  // når den lagrede målingen ble mottatt, 0 = ukjent
  uint16_t gaps_s[4]{0};       // tiden mellom de siste sendingene
  uint8_t gap_next{0};
  uint32_t last_regular_ms{0};  // siste vanlige måling, altså ikke 24-bytepakken
  bool has_regular{false};

  // Hvor ofte Pillen sender, i sekunder. 0 = ikke lært ennå. En sending skjermen gikk glipp av gir
  // dobbel tid, derfor brukes den korteste.
  uint16_t interval_s() const {
    uint16_t best = 0;
    for (uint16_t g : gaps_s)
      if (g != 0 && (best == 0 || g < best)) best = g;
    return best;
  }
};

// Siste måling fra Pillen i karet, lagret i flash så den overlever strømbrudd.
struct SavedPill {
  uint32_t magic{0};
  uint32_t epoch{0};
  uint64_t mac{0};
  float temp_c{0}, sg{0}, velocity{0};
  int16_t battery{-1};
  uint16_t interval_s{0};
  uint32_t velocity_valid{0};
};
static constexpr uint32_t SAVED_PILL_MAGIC = 0x554D5031;  // "UMP1"

struct HeadState {
  HeadReading r{};
  int rssi{0};
  uint32_t last_ms{0};
  bool seen{false};
};

// Historikk for grafen. Verdiene lagres som heltall for å spare minne.
// Hele strukturen lagres også i flash hver halvtime, så grafen overlever omstart.
struct History {
  uint32_t magic{HISTORY_MAGIC};
  uint32_t last_epoch{0};        // når siste punkt ble lagt inn (sekunder siden 1970), 0 = ukjent
  int32_t count{0};
  int32_t next{0};
  int16_t temp[HISTORY_POINTS];  // grader x 100
  uint16_t sg[HISTORY_POINTS];   // SG x 10000, 0 = mangler

  void push(float t, float g, uint32_t epoch = 0) {
    // 0 betyr «ingen verdi». SG kan mangle selv om temperaturen er der.
    int16_t tv = std::isnan(t) ? 0 : (int16_t) std::lround(t * 100.0f);
    if (!std::isnan(t) && tv == 0) tv = 1;  // nøyaktig 0,00 °C
    temp[next] = tv;
    sg[next] = std::isnan(g) ? 0 : (uint16_t) std::lround(g * 10000.0f);
    next = (next + 1) % HISTORY_POINTS;
    if (count < HISTORY_POINTS) count++;
    if (epoch != 0) last_epoch = epoch;
  }
  // i = 0 er eldste punkt
  int index(int i) const { return (next - count + i + 2 * HISTORY_POINTS) % HISTORY_POINTS; }
  void clear() {
    magic = HISTORY_MAGIC;
    count = 0;
    next = 0;
    last_epoch = 0;
  }
  bool valid() const {
    return magic == HISTORY_MAGIC && count >= 0 && count <= HISTORY_POINTS && next >= 0 && next < HISTORY_POINTS;
  }
  // Legger inn tomme punkter for tiden skjermen var av, så tidsaksen stemmer.
  void fill_gap(uint32_t now_epoch) {
    if (last_epoch < 1600000000UL || now_epoch <= last_epoch) return;
    uint32_t missed = (now_epoch - last_epoch) / HISTORY_STEP_S;
    if (missed > (uint32_t) HISTORY_POINTS) missed = HISTORY_POINTS;
    for (uint32_t i = 1; i < missed; i++) push(NAN, NAN);
    if (missed > 0) last_epoch = now_epoch;
  }
};

struct State {
  PillState pills[MAX_PILLS];
  HeadState head;
  // Grafen for karet denne skjermen hører til. Tar 8 kB, så den bor på heapen (havner i det
  // store ekstraminnet) og ikke i det trange internminnet som Wi-Fi og Bluetooth trenger.
  History &hist{*new History()};
  uint32_t ble_packets{0};  // alt som er hørt på Bluetooth siden oppstart, vises under Diagnose
  char pill_reject[64]{0};  // siste Pill-pakke som ble forkastet, vises under Diagnose
  std::string crash;        // rapporten fra siste krasj, tom = ingen
};

inline State &st() {
  static State s;
  return s;
}

inline bool is_fresh(bool seen, uint32_t last_ms, uint32_t now_ms, uint32_t max_age_ms) {
  return seen && (uint32_t) (now_ms - last_ms) < max_age_ms;
}

inline PillState *find_pill(uint64_t mac) {
  if (mac == 0) return nullptr;
  for (auto &p : st().pills)
    if (p.seen && p.mac == mac) return &p;
  return nullptr;
}

// Lagrer en måling fra en Pill. Er listen full, byttes den som har vært stille lengst.
inline void store_pill(uint64_t mac, const char *addr, const PillReading &r, int rssi, uint32_t now_ms) {
  PillState *slot = find_pill(mac);
  bool known = slot != nullptr;
  if (slot == nullptr) {
    for (auto &p : st().pills)
      if (!p.seen) { slot = &p; break; }
  }
  if (slot == nullptr) {
    slot = &st().pills[0];
    for (auto &p : st().pills)
      if ((uint32_t) (now_ms - p.last_ms) > (uint32_t) (now_ms - slot->last_ms)) slot = &p;
  }
  if (!known) *slot = PillState{};
  PillReading reading = r;
  if (r.extra) {
    // 24-bytepakken mangler trend og noen ganger batteri. Behold det vi vet fra før.
    if (!std::isnan(r.sg)) {
      reading.velocity = slot->r.velocity;
      reading.velocity_valid = slot->r.velocity_valid;
    }
    if (r.battery < 0) reading.battery = slot->r.battery;
  } else {
    if (slot->has_regular) {
      // Pillen sender samme måling flere ganger på rad. Først etter en pause er det en ny sending.
      uint32_t gap = (now_ms - slot->last_regular_ms) / 1000;
      if (gap >= 45 && gap <= 3 * 3600) {
        slot->gaps_s[slot->gap_next] = (uint16_t) gap;
        slot->gap_next = (slot->gap_next + 1) % 4;
      }
    }
    slot->last_regular_ms = now_ms;
    slot->has_regular = true;
  }
  slot->restored = false;
  slot->mac = mac;
  size_t len = addr ? strlen(addr) : 0;
  const char *tail = len >= 5 ? addr + len - 5 : (addr ? addr : "");
  snprintf(slot->name, sizeof(slot->name), "%s", tail);
  slot->r = reading;
  slot->rssi = rssi;
  slot->last_ms = now_ms;
  slot->seen = true;
}

// De to siste leddene i Bluetooth-adressen, slik de står på Pillen: "A1:B2".
inline std::string mac_tail(uint64_t mac) {
  char buf[8];
  snprintf(buf, sizeof(buf), "%02X:%02X", (unsigned) ((mac >> 8) & 0xFF), (unsigned) (mac & 0xFF));
  return buf;
}

inline SavedPill pack_pill(const PillState &p, uint32_t epoch) {
  SavedPill s;
  s.magic = SAVED_PILL_MAGIC;
  s.epoch = epoch;
  s.mac = p.mac;
  s.temp_c = p.r.temp_c;
  s.sg = p.r.sg;
  s.velocity = std::isnan(p.r.velocity) ? 0.0f : p.r.velocity;
  s.velocity_valid = p.r.velocity_valid;
  s.battery = (int16_t) p.r.battery;
  s.interval_s = p.interval_s();
  return s;
}

// Legger den lagrede målingen tilbake etter en omstart. Den vises i grått til Pillen høres igjen.
inline bool restore_pill(const SavedPill &s, uint64_t selected) {
  if (s.magic != SAVED_PILL_MAGIC || s.mac == 0 || s.mac != selected || find_pill(s.mac) != nullptr) return false;
  if (std::isnan(s.temp_c)) return false;
  PillState &p = st().pills[0];
  if (p.seen) return false;
  p = PillState{};
  p.mac = s.mac;
  snprintf(p.name, sizeof(p.name), "%s", mac_tail(s.mac).c_str());
  p.r.temp_c = s.temp_c;
  p.r.sg = s.sg;
  p.r.velocity = s.velocity;
  p.r.velocity_valid = s.velocity_valid != 0;
  p.r.battery = s.battery;
  p.gaps_s[0] = s.interval_s;
  p.gap_next = 1;
  p.restored = true;
  p.restored_epoch = s.epoch;
  p.seen = true;
  return true;
}

// Så lenge regnes en måling som fersk: minst en halvtime, og lenge nok til å tåle én tapt sending.
inline uint32_t pill_max_age_ms(const PillState *p) {
  uint32_t s = p == nullptr ? 0 : p->interval_s() * 5u / 2u;
  return std::min<uint32_t>(3 * 3600, std::max<uint32_t>(30 * 60, s)) * 1000u;
}
inline bool pill_fresh(const PillState *p, uint32_t now_ms) {
  return p != nullptr && !p->restored && is_fresh(p->seen, p->last_ms, now_ms, pill_max_age_ms(p));
}

inline bool head_online(uint32_t now_ms) { return is_fresh(st().head.seen, st().head.last_ms, now_ms, 3000); }

// ---------- Tekster til skjermen ----------
inline std::string age_text_s(uint32_t s) {
  if (s < 90) return "nå";
  if (s < 3600) return fmt0(s / 60) + " min siden";
  if (s < 48 * 3600) return fmt0(s / 3600) + " t siden";
  return fmt0(s / 86400) + " d siden";
}
inline std::string age_text(uint32_t age_ms) { return age_text_s(age_ms / 1000); }

// Når Pillen sist ble hørt. now_epoch = 0 betyr at klokken ikke er stilt ennå.
inline std::string pill_age_text(const PillState &p, uint32_t now_ms, uint32_t now_epoch) {
  if (!p.restored) return age_text((uint32_t) (now_ms - p.last_ms));
  if (now_epoch == 0 || p.restored_epoch == 0 || now_epoch < p.restored_epoch) return "før omstart";
  return age_text_s(now_epoch - p.restored_epoch);
}
// «sender hvert 5. min», eller tom tekst når det ikke er lært ennå.
inline std::string interval_text(const PillState *p) {
  if (p == nullptr || p->interval_s() == 0) return "";
  int m = std::max(1, (int) std::lround(p->interval_s() / 60.0f));
  return m == 1 ? std::string("sender hvert minutt") : "sender hvert " + fmt0(m) + ". min";
}

enum KarStatus { KAR_NO_PILL = 0, KAR_NO_SIGNAL, KAR_WAITING, KAR_NOT_FLOATING, KAR_MEASURING, KAR_FERMENTING, KAR_STABLE };

inline KarStatus kar_status(uint64_t mac, uint32_t now_ms) {
  if (mac == 0) return KAR_NO_PILL;
  PillState *p = find_pill(mac);
  // Rett etter en omstart er det normalt at det tar litt tid før Pillen sender igjen.
  if ((p == nullptr || p->restored) && now_ms < pill_max_age_ms(p)) return KAR_WAITING;
  if (!pill_fresh(p, now_ms)) return KAR_NO_SIGNAL;
  if (std::isnan(p->r.sg)) return KAR_NOT_FLOATING;
  if (!p->r.velocity_valid) return KAR_MEASURING;
  if (p->r.velocity <= -1.0f) return KAR_FERMENTING;
  if (std::fabs(p->r.velocity) < 1.0f) return KAR_STABLE;
  return KAR_MEASURING;
}

inline const char *kar_status_text(KarStatus s) {
  switch (s) {
    case KAR_NO_PILL: return "INGEN PILL";
    case KAR_NO_SIGNAL: return "INGEN SIGNAL";
    case KAR_WAITING: return "VENTER";
    case KAR_NOT_FLOATING: return "HAR KONTAKT";
    case KAR_FERMENTING: return "GJÆRER";
    case KAR_STABLE: return "STABIL";
    default: return "MÅLER";
  }
}

// Pillen heller som om den flyter, men SG er likevel ugyldig. Da er det kalibreringen det skorter på.
inline bool looks_floating(const PillReading &r) { return r.tilt >= 15.0f && r.tilt < 75.0f; }

// Kort tekst der SG-tallet ellers står.
inline const char *no_sg_text(const PillReading &r) { return looks_floating(r) ? "Ugyldig SG" : "Ikke i væske"; }

inline std::string no_sg_reason(const PillReading &r) {
  if (looks_floating(r)) return "SG gir ikke mening. Kalibrer Pillen i RAPT-appen.";
  const char *how = "flyter ikke fritt";
  if (r.tilt < 15.0f) how = "står rett opp";
  else if (r.tilt > 140.0f) how = "står på hodet";
  else if (r.tilt >= 75.0f && r.tilt <= 105.0f) how = "ligger flatt";
  return std::string("Pillen ") + how + ". Legg den i væske for å få SG.";
}

inline std::string trend_text(const PillReading &r) {
  if (std::isnan(r.sg)) return no_sg_reason(r);
  if (!r.velocity_valid || std::isnan(r.velocity)) return "Trend kommer etter noen timer";
  float per_day = std::fabs(r.velocity) / 1000.0f;
  if (per_day < 0.0005f) return "Stabil siste døgn";
  return std::string(r.velocity < 0 ? "Faller " : "Stiger ") + fmt3(per_day) + " per døgn";
}

// ---------- Graf ----------
// Hvor langt tilbake grafen viser. Velges under Innstillinger -> Skjerm.
static constexpr int GRAPH_SPAN_COUNT = 5;
inline const char *graph_span_text(int span) {
  switch (span) {
    case 0: return "1 døgn";
    case 1: return "3 døgn";
    case 3: return "2 uker";
    case 4: return "Hele ølet";
    default: return "1 uke";
  }
}
// Antall punkter i tidsaksen. «Hele ølet» følger hvor mye som er lagret, minst 6 timer.
inline int graph_window_points(int span, int count) {
  switch (span) {
    case 0: return POINTS_PER_DAY;
    case 1: return 3 * POINTS_PER_DAY;
    case 3: return 14 * POINTS_PER_DAY;
    case 4: return std::min(HISTORY_POINTS, std::max(count, POINTS_PER_DAY / 4));
    default: return 7 * POINTS_PER_DAY;
  }
}
// Tekst under grafen: «24 t siden», «3,5 d siden».
inline std::string graph_axis_text(int points_back) {
  float hours = points_back * (HISTORY_STEP_S / 3600.0f);
  if (hours < 47.5f) return fmt0(hours) + " t siden";
  float days = hours / 24.0f;
  bool whole = std::fabs(days - std::round(days)) < 0.05f;
  return (whole ? fmt0(days) : fmt1(days)) + " d siden";
}

// Lager punktene til én kurve for de siste «window» punktene. Nyeste punkt havner helt til høyre.
// Er det flere punkter enn grafen trenger, slås de sammen til snitt.
// Returnerer antall punkter. xs og ys må ha plass til GRAPH_MAX_POINTS verdier.
inline int build_series(const History &h, bool gravity, int window, int w, int ht, int *xs, int *ys) {
  if (window < 2) window = 2;
  if (window > HISTORY_POINTS) window = HISTORY_POINTS;
  int m = std::min((int) h.count, window);
  int bucket = (window + GRAPH_MAX_POINTS - 1) / GRAPH_MAX_POINTS;
  static float sum[GRAPH_MAX_POINTS];
  static uint16_t num[GRAPH_MAX_POINTS];
  int buckets = (window + bucket - 1) / bucket;
  for (int b = 0; b < buckets; b++) { sum[b] = 0; num[b] = 0; }
  float lo = 1e9f, hi = -1e9f;
  for (int i = h.count - m; i < h.count; i++) {
    int k = h.index(i);
    if (gravity ? h.sg[k] == 0 : (h.temp[k] == 0 && h.sg[k] == 0)) continue;
    float v = gravity ? h.sg[k] / 10000.0f : h.temp[k] / 100.0f;
    int b = (h.count - 1 - i) / bucket;  // 0 = nyeste
    sum[b] += v;
    num[b]++;
  }
  for (int b = 0; b < buckets; b++) {
    if (num[b] == 0) continue;
    float v = sum[b] / num[b];
    lo = std::min(lo, v);
    hi = std::max(hi, v);
  }
  if (hi < lo) return 0;
  float min_span = gravity ? 0.004f : 1.0f;
  if (hi - lo < min_span) {
    float mid = 0.5f * (hi + lo);
    lo = mid - 0.5f * min_span;
    hi = mid + 0.5f * min_span;
  }
  float pad = 0.12f * (hi - lo);
  lo -= pad;
  hi += pad;
  int n = 0;
  for (int b = buckets - 1; b >= 0; b--) {  // eldste først
    if (num[b] == 0) continue;
    float v = sum[b] / num[b];
    float back = b * bucket + 0.5f * (bucket - 1);
    int x = w - (int) std::lround(back * w / (window - 1));
    xs[n] = std::max(0, x);
    ys[n] = ht - (int) std::lround((v - lo) / (hi - lo) * ht);
    n++;
  }
  return n;
}

// ---------- Brewfather ----------
static constexpr int MAX_BATCHES = 5;

struct Batch {
  std::string id;     // Brewfather sin egen ID for batchen
  std::string title;  // "#12  Barleywine"
  float og{NAN};
};
struct BatchList {
  Batch items[MAX_BATCHES];
  int count{0};
};
inline BatchList &bf() {
  static BatchList s;
  return s;
}

// Brewfather vil ha "bruker-ID:nøkkel" pakket som base64 i innloggingen.
inline std::string base64_encode(const std::string &in) {
  static const char *tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  size_t i = 0;
  while (i + 2 < in.size()) {
    uint32_t v = ((uint8_t) in[i] << 16) | ((uint8_t) in[i + 1] << 8) | (uint8_t) in[i + 2];
    out += tbl[(v >> 18) & 63]; out += tbl[(v >> 12) & 63]; out += tbl[(v >> 6) & 63]; out += tbl[v & 63];
    i += 3;
  }
  if (i + 1 == in.size()) {
    uint32_t v = (uint8_t) in[i] << 16;
    out += tbl[(v >> 18) & 63]; out += tbl[(v >> 12) & 63]; out += "==";
  } else if (i + 2 == in.size()) {
    uint32_t v = ((uint8_t) in[i] << 16) | ((uint8_t) in[i + 1] << 8);
    out += tbl[(v >> 18) & 63]; out += tbl[(v >> 12) & 63]; out += tbl[(v >> 6) & 63]; out += '=';
  }
  return out;
}

// Korter ned en tekst til maks antall byte uten å dele en bokstav som æ, ø eller å i to.
inline std::string utf8_trim(std::string s, size_t max_bytes) {
  if (s.size() <= max_bytes) return s;
  size_t n = max_bytes;
  while (n > 0 && ((uint8_t) s[n] & 0xC0) == 0x80) n--;
  s.resize(n);
  while (!s.empty() && s.back() == ' ') s.pop_back();
  return s;
}

// Alkohol i volumprosent ut fra OG og SG nå.
inline float abv_percent(float og, float sg) { return std::max(0.0f, (og - sg) * 131.25f); }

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
