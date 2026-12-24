// Beerzebub API v1: valg av brygg og innsending av målingene fra RAPT Pill.
// Her ligger alt som ikke trenger skjerm eller nett, så det kan testes på en vanlig PC.
#pragma once

#include <cctype>
#include <cstdlib>
#include <ctime>

#include "nivamaler.h"

namespace nivamaler {

static constexpr int BZ_MAX_BREWS = 20;       // så mange aktive brygg vises i listen
static constexpr int BZ_QUEUE_SIZE = 720;     // målinger som får plass mens nettet er borte
static constexpr int BZ_SLOTS = 4;            // så mange ulike brygg kan ligge i køen samtidig
static constexpr size_t BZ_ID_SIZE = 64;
static constexpr uint32_t BZ_LINK_MAGIC = 0x554D424C;   // "UMBL"
static constexpr uint32_t BZ_QUEUE_MAGIC = 0x554D4231;  // "UMB1"
static constexpr uint32_t BZ_HOLD_MS = 60 * 60 * 1000;  // så lenge ventes det etter en feil brukeren må rette

// ---------- Adresse og nøkkel ----------
inline std::string bz_trim(const std::string &s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace((unsigned char) s[a])) a++;
  while (b > a && std::isspace((unsigned char) s[b - 1])) b--;
  return s.substr(a, b - a);
}

// Rydder adressen brukeren limte inn. Resultatet slutter uten skråstrek. Tom tekst = kan ikke brukes.
// Den direkte adressen .../index.php?bz_api= godtas også. Den virker selv om serveren ikke har satt opp /api/v1.
// API-et krever https, og nøkkelen skal aldri sendes åpent, så http:// godtas ikke.
inline std::string bz_base_url(const std::string &in) {
  std::string s = bz_trim(in);
  if (s.empty()) return "";
  static const char *const DIRECT = "?bz_api=";
  size_t q = s.find(DIRECT);
  bool direct = q != std::string::npos;
  if (direct) s.resize(q);  // resten er et kall som ble limt inn sammen med adressen
  for (char c : s)
    if ((unsigned char) c <= 0x20 || (unsigned char) c >= 0x7F || c == '?' || c == '#' || c == '@') return "";
  size_t scheme = s.find("://");
  std::string rest = scheme == std::string::npos ? s : s.substr(scheme + 3);
  std::string proto = scheme == std::string::npos ? "https" : s.substr(0, scheme);
  for (char &c : proto) c = (char) std::tolower((unsigned char) c);
#ifdef BZ_ALLOW_HTTP  // bare for testing på PC
  if (proto != "https" && proto != "http") return "";
#else
  if (proto != "https") return "";
#endif
  while (!rest.empty() && rest.back() == '/') rest.pop_back();
  size_t slash = rest.find('/');
  if (rest.empty() || slash == 0) return "";
  size_t host_end = slash == std::string::npos ? rest.size() : slash;
  for (size_t i = 0; i < host_end; i++) rest[i] = (char) std::tolower((unsigned char) rest[i]);
  if (slash == std::string::npos) rest += direct ? "/index.php" : "/api/v1";  // bare domenet er skrevet inn
  return proto + "://" + rest + (direct ? DIRECT : "");
}

// Hele adressen til ett kall, for begge adressetypene.
inline std::string bz_endpoint(const std::string &base, const char *call, const char *query = "") {
  bool direct = !base.empty() && base.back() == '=';
  std::string s = base + (direct ? "" : "/") + call;
  if (query[0]) s += (direct ? "&" : "?") + std::string(query);
  return s;
}

// Nøkkelen slik den skal stå etter «Bearer ». Tom tekst = mangler eller har ugyldige tegn.
inline std::string bz_clean_key(const std::string &in) {
  std::string s = bz_trim(in);
  if (s.size() > 7 && (s.compare(0, 7, "Bearer ") == 0 || s.compare(0, 7, "bearer ") == 0)) s = bz_trim(s.substr(7));
  for (char c : s)
    if ((unsigned char) c <= 0x20 || (unsigned char) c >= 0x7F) return "";
  return s;
}

inline uint32_t bz_hash(const uint8_t *d, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; i++) h = (h ^ d[i]) * 16777619u;
  return h;
}
// Kjennemerke for serveren. En brygg-ID gjelder bare på serveren den kom fra. Bare vertsnavnet teller,
// så man kan bytte mellom /api/v1 og den direkte adressen uten å velge øl på nytt.
inline uint32_t bz_server(const std::string &base) {
  size_t a = base.find("://");
  if (a == std::string::npos) return 0;
  a += 3;
  size_t b = std::min(base.size(), base.find('/', a));
  return bz_hash((const uint8_t *) base.data() + a, b - a);
}

// ---------- Brygget som er valgt ----------
enum BzEnd : uint8_t { BZ_END_NONE = 0, BZ_END_USER, BZ_END_NOT_ACTIVE, BZ_END_NOT_FOUND };

// Lagres i flash med en gang det endres.
struct BzLink {
  uint32_t magic{BZ_LINK_MAGIC};
  uint32_t server{0};
  char id[BZ_ID_SIZE]{0};
  char name[48]{0};
  uint8_t active{0};
  uint8_t ended{BZ_END_NONE};
  uint8_t pad[2]{0, 0};
  bool valid() const { return magic == BZ_LINK_MAGIC && id[BZ_ID_SIZE - 1] == 0 && name[sizeof(name) - 1] == 0; }
};

// ---------- Køen av målinger ----------
struct BzEntry {
  uint32_t epoch{0};   // måletidspunktet i sekunder siden 1970 (eller millis() når no_clock er satt)
  int16_t temp{INT16_MIN};  // grader x 100, INT16_MIN = mangler
  uint16_t sg{0};           // SG x 10000, 0 = mangler
  uint8_t slot{0};
  uint8_t no_clock{0};
  uint8_t pad[2]{0, 0};
};
struct BzSlot {
  uint32_t server{0};
  char id[BZ_ID_SIZE]{0};
};

// Eldste måling først. Hver måling husker hvilket brygg den hører til, og verdiene endres aldri.
struct BzQueue {
  uint32_t magic{BZ_QUEUE_MAGIC};
  int32_t count{0};
  BzSlot slots[BZ_SLOTS];
  BzEntry e[BZ_QUEUE_SIZE];

  void clear() {
    magic = BZ_QUEUE_MAGIC;
    count = 0;
    for (auto &s : slots) s = BzSlot{};
  }
  bool valid() const {
    if (magic != BZ_QUEUE_MAGIC || count < 0 || count > BZ_QUEUE_SIZE) return false;
    for (const auto &s : slots)
      if (s.id[BZ_ID_SIZE - 1] != 0) return false;
    for (int i = 0; i < count; i++)
      if (e[i].slot >= BZ_SLOTS) return false;
    return true;
  }
  void remove_at(int i) {
    if (i < 0 || i >= count) return;
    memmove(&e[i], &e[i + 1], sizeof(BzEntry) * (count - i - 1));
    count--;
  }
  bool slot_used(int s) const {
    for (int i = 0; i < count; i++)
      if (e[i].slot == s) return true;
    return false;
  }
  // Finner plassen til brygget, eller tar en ledig. Er alle opptatt, vrakes målingene til brygget
  // som har ventet lengst. discarded får antallet.
  int slot_for(uint32_t server, const char *id, int &discarded) {
    for (int s = 0; s < BZ_SLOTS; s++)
      if (slots[s].id[0] && slots[s].server == server && strcmp(slots[s].id, id) == 0) return s;
    int s = 0;
    while (s < BZ_SLOTS && slot_used(s)) s++;
    if (s == BZ_SLOTS) {
      s = e[0].slot;
      discarded += purge_slot(s);
    }
    slots[s] = BzSlot{};
    slots[s].server = server;
    snprintf(slots[s].id, sizeof(slots[s].id), "%s", id);
    return s;
  }
  int purge_slot(int s) {
    int n = 0;
    for (int i = count - 1; i >= 0; i--)
      if (e[i].slot == s) { remove_at(i); n++; }
    return n;
  }
  // Samme brygg og tidspunkt er samme måling for serveren, så to målinger kan ikke dele tidspunkt.
  uint32_t unique_epoch(int slot, uint32_t epoch, int skip = -1) const {
    for (int i = 0; i < count; i++) {
      if (i != skip && !e[i].no_clock && e[i].slot == slot && e[i].epoch == epoch) {
        epoch++;
        i = -1;
      }
    }
    return epoch;
  }
  // epoch = 0 betyr at klokken ikke er stilt. Da huskes millis(), og tidspunktet regnes ut senere.
  // Returnerer hvor mange gamle målinger som måtte vike.
  int push(uint32_t server, const char *id, float temp_c, float sg_v, uint32_t epoch, uint32_t now_ms) {
    if (std::isnan(temp_c) && std::isnan(sg_v)) return 0;
    int discarded = 0;
    BzEntry n;
    n.slot = (uint8_t) slot_for(server, id, discarded);
    if (count >= BZ_QUEUE_SIZE) {
      remove_at(0);
      discarded++;
    }
    n.no_clock = epoch == 0;
    n.epoch = epoch == 0 ? now_ms : unique_epoch(n.slot, epoch);
    if (!std::isnan(temp_c)) n.temp = (int16_t) std::lround(temp_c * 100.0f);
    if (!std::isnan(sg_v)) n.sg = (uint16_t) std::lround(sg_v * 10000.0f);
    e[count++] = n;
    return discarded;
  }
  // Klokken er stilt: gi målingene som kom før det, riktig tidspunkt.
  bool set_clock(uint32_t now_epoch, uint32_t now_ms) {
    bool changed = false;
    for (int i = 0; i < count; i++) {
      if (!e[i].no_clock) continue;
      uint32_t t = now_epoch - (uint32_t) (now_ms - e[i].epoch) / 1000;
      e[i].epoch = unique_epoch(e[i].slot, t, i);
      e[i].no_clock = 0;
      changed = true;
    }
    return changed;
  }
  // millis() starter på nytt ved omstart, så målinger uten klokke er verdiløse da.
  void drop_no_clock() {
    for (int i = count - 1; i >= 0; i--)
      if (e[i].no_clock) remove_at(i);
  }
  int first_for(uint32_t server) const {
    for (int i = 0; i < count; i++)
      if (!e[i].no_clock && slots[e[i].slot].server == server) return i;
    return -1;
  }
  int find(const BzEntry &x) const {
    for (int i = 0; i < count; i++)
      if (!e[i].no_clock && e[i].slot == x.slot && e[i].epoch == x.epoch) return i;
    return -1;
  }
  void move_last(int i) {
    if (i < 0 || i >= count) return;
    BzEntry x = e[i];
    remove_at(i);
    e[count++] = x;
  }
};

// ---------- Er dette en ny måling? ----------
// Pillen gjentar samme pakke mange ganger. En måling er ny når innholdet er nytt, eller når Pillen
// har vært stille en stund. Høyst én måling hvert 45. sekund.
struct BzDetector {
  bool any{false}, regular{false};
  uint32_t last_new_ms{0}, last_regular_ms{0}, last_hash{0};

  bool is_new(const uint8_t *d, size_t n, bool extra, uint32_t now_ms) {
    bool rested = !any || (uint32_t) (now_ms - last_new_ms) >= 45000;
    bool ok;
    uint32_t h = bz_hash(d, n);
    if (extra) {
      // 24-bytepakken kommer i tillegg til den vanlige og oftere. Den brukes bare når den vanlige uteblir.
      bool have_regular = regular && (uint32_t) (now_ms - last_regular_ms) < 3u * 3600 * 1000;
      ok = !have_regular && (!any || (uint32_t) (now_ms - last_new_ms) >= 15u * 60 * 1000);
    } else {
      bool after_pause = !regular || (uint32_t) (now_ms - last_regular_ms) >= 45000;
      ok = rested && (after_pause || h != last_hash);
      regular = true;
      last_regular_ms = now_ms;
    }
    if (!ok) return false;
    any = true;
    last_new_ms = now_ms;
    last_hash = h;
    return true;
  }
};

// ---------- Svar fra serveren ----------
enum BzAction {
  BZ_ACCEPTED,   // mottatt, også når den var registrert fra før
  BZ_DROP,       // akkurat denne målingen er ugyldig og sendes ikke igjen
  BZ_STOP_BREW,  // brygget tar ikke imot flere målinger
  BZ_RETRY,      // forbigående feil, prøv igjen senere
  BZ_HOLD,       // noe må rettes av brukeren (nøkkel, tilgang, adresse)
};

// status <= 0 betyr at det ikke kom noe svar.
inline BzAction bz_classify(int status, bool success, const std::string &err) {
  if (status == 200) return success ? BZ_ACCEPTED : BZ_RETRY;
  if (err == "INVALID_MEASUREMENT" || err == "INVALID_TIMESTAMP" || err == "INVALID_REQUEST" || err == "MEASUREMENT_CONFLICT")
    return BZ_DROP;
  if (err == "BREW_NOT_ACTIVE" || err == "BREW_NOT_FOUND") return BZ_STOP_BREW;
  if (status <= 0 || status == 408 || status == 429 || status >= 500) return BZ_RETRY;
  return BZ_HOLD;
}

inline std::string bz_error_text(int status, const std::string &err) {
  if (status <= 0) return "Fikk ikke kontakt med Beerzebub.";
  if (err == "UNAUTHORIZED" || status == 401) return "Beerzebub godtok ikke API-nøkkelen.";
  if (err == "API_DISABLED") return "API-et er slått av i Beerzebub.";
  if (err == "BREW_NOT_ACTIVE") return "Brygget er avsluttet i Beerzebub.";
  if (err == "BREW_NOT_FOUND") return "Brygget finnes ikke i Beerzebub.";
  if (err == "MEASUREMENT_CONFLICT") return "Beerzebub har andre tall for samme tidspunkt. Målingen ble hoppet over.";
  if (err == "INVALID_MEASUREMENT") return "Beerzebub godtok ikke måleverdien. Målingen ble hoppet over.";
  if (err == "INVALID_TIMESTAMP") return "Beerzebub godtok ikke tidspunktet. Målingen ble hoppet over.";
  if (err == "INVALID_REQUEST") return "Beerzebub avviste målingen. Den ble hoppet over.";
  if (status == 403) return "API-nøkkelen mangler tilgang i Beerzebub.";
  if (status == 429) return "Beerzebub ber skjermen vente litt.";
  if (status == 404) return "Fant ikke API-et. Sjekk Beerzebub API-adressen.";
  if (status == 200) return "Forsto ikke svaret fra Beerzebub.";
  if (status >= 500) return "Beerzebub har en feil akkurat nå (" + fmt0(status) + ").";
  return "Beerzebub svarte med feil " + fmt0(status) + (err.empty() ? std::string(".") : " (" + err.substr(0, 40) + ").");
}

// 30 s, 1 min, 2 min ... opp til en halvtime.
inline uint32_t bz_backoff_ms(int fails) {
  int k = std::max(0, std::min(6, fails - 1));
  return std::min<uint32_t>(30u << k, 1800u) * 1000u;
}
// Retry-After i sekunder. 0 = mangler eller er en dato, da brukes vanlig ventetid.
inline uint32_t bz_retry_after_ms(const std::string &h) {
  std::string s = bz_trim(h);
  if (s.empty() || s.size() > 7) return 0;
  for (char c : s)
    if (!std::isdigit((unsigned char) c)) return 0;
  return std::min<uint32_t>((uint32_t) std::atoi(s.c_str()), 24u * 3600) * 1000u;
}

// 2026-12-24T12:15:00Z
inline std::string bz_timestamp(uint32_t epoch) {
  time_t t = (time_t) epoch;
  struct tm tm_utc;
  gmtime_r(&t, &tm_utc);
  char b[24];
  strftime(b, sizeof(b), "%Y-%m-%dT%H:%M:%SZ", &tm_utc);
  return b;
}

// ---------- Listen over aktive brygg ----------
struct BzBrew {
  std::string id, name, style, phase, date;
  float og{NAN}, fg{NAN}, target{NAN};
};

struct BzState {
  BzBrew brews[BZ_MAX_BREWS];
  int brew_count{0};
  std::string list_msg;       // teksten over nedtrekkslisten
  std::string conn;           // resultatet av siste kontakt, til statuslinjene
  bool conn_ok{false};

  BzLink link;
  BzQueue &queue{*new BzQueue()};  // 8,9 kB, havner i det store ekstraminnet
  BzDetector detector;

  bool sending{false};
  BzEntry inflight;           // målingen som er underveis
  std::string inflight_id;
  int fails{0};
  bool waiting{false};        // vent til wait_ms etter wait_from
  uint32_t wait_from{0}, wait_ms{0};
  bool hold{false};           // ventingen skyldes noe brukeren må rette
  std::string error;          // siste feilmelding
  uint32_t error_epoch{0};
  uint32_t ok_epoch{0};       // siste vellykkede overføring
  bool ok_any{false};
  int discarded{0};           // målinger som er vraket siden oppstart

  bool dirty{false};          // køen er endret siden den sist ble lagret
  int saved_count{0};         // antall målinger i den lagrede kopien
  uint32_t saved_ms{0};
  bool saved_any{false};

  bool wait_over(uint32_t now_ms) const { return !waiting || (uint32_t) (now_ms - wait_from) >= wait_ms; }
  void wait(uint32_t now_ms, uint32_t ms) { waiting = true; wait_from = now_ms; wait_ms = ms; }
  void retry_now() { waiting = false; hold = false; fails = 0; }
};

inline BzState &bz() {
  static BzState s;
  return s;
}

inline std::string bz_json_text(const char *v) { return v == nullptr ? std::string() : bz_trim(v); }

// Leser listen «brews» fra svaret. T er JsonArray. Ukjente felter hoppes over.
template<typename T> void bz_parse_brews(T arr, BzState &s) {
  s.brew_count = 0;
  for (auto b : arr) {
    if (s.brew_count >= BZ_MAX_BREWS) break;
    if (b["id"].isNull()) continue;
    std::string id = b["id"].template as<std::string>();  // blir tekst også om serveren sender et tall
    std::string status = bz_json_text(b["status"] | "fermenting");
    if (id.empty() || id.size() >= BZ_ID_SIZE || status != "fermenting") continue;
    BzBrew n;
    n.id = id;
    n.name = bz_json_text(b["name"] | "");
    n.style = bz_json_text(b["style"] | "");
    n.phase = bz_json_text(b["fermentationPhase"] | "");
    n.date = bz_json_text(b["brewDate"] | "");
    n.og = b["og"] | NAN;
    n.fg = b["expectedFg"] | NAN;
    n.target = b["targetTemperature"] | NAN;
    if (!(n.og >= 0.98f && n.og <= 1.25f)) n.og = NAN;
    s.brews[s.brew_count++] = n;
  }
}

// Målingen er lest fra Pillen. Legges i køen når et brygg er valgt.
inline bool bz_measure(BzState &s, bool enabled, uint32_t server, const PillReading &r, uint32_t epoch, uint32_t now_ms) {
  if (!enabled || !s.link.active || s.link.id[0] == 0 || server == 0 || server != s.link.server) return false;
  s.discarded += s.queue.push(server, s.link.id, r.temp_c, r.sg, epoch, now_ms);
  s.dirty = true;
  return true;
}

inline void bz_set_link(BzState &s, uint32_t server, const std::string &id, const std::string &name) {
  // Er API-adressen byttet, kan ikke målinger til den gamle serveren sendes lenger.
  for (int k = 0; k < BZ_SLOTS; k++) {
    if (s.queue.slots[k].id[0] == 0 || s.queue.slots[k].server == server) continue;
    s.discarded += s.queue.purge_slot(k);
    s.queue.slots[k] = BzSlot{};
    s.dirty = true;
  }
  s.link = BzLink{};
  s.link.server = server;
  snprintf(s.link.id, sizeof(s.link.id), "%s", id.c_str());
  snprintf(s.link.name, sizeof(s.link.name), "%s", utf8_trim(name, sizeof(s.link.name) - 1).c_str());
  s.link.active = 1;
  s.detector = BzDetector{};
  s.error.clear();
  s.retry_now();
}
inline void bz_end_link(BzState &s, BzEnd why) {
  s.link.active = 0;
  s.link.ended = why;
}

// Velger neste måling og husker den mens den er underveis.
inline bool bz_take_next(BzState &s, uint32_t server) {
  int i = s.queue.first_for(server);
  if (i < 0) return false;
  s.inflight = s.queue.e[i];
  s.inflight_id = s.queue.slots[s.inflight.slot].id;
  s.sending = true;
  return true;
}

// Behandler svaret på målingen som var underveis. Returnerer true hvis brygget ble stoppet.
inline bool bz_finish(BzState &s, int status, bool success, const std::string &err, uint32_t retry_after_ms,
                      uint32_t now_ms, uint32_t now_epoch) {
  s.sending = false;
  BzAction a = bz_classify(status, success, err);
  int i = s.queue.find(s.inflight);
  if (a == BZ_ACCEPTED) {
    s.queue.remove_at(i);
    s.dirty = true;
    s.retry_now();
    s.ok_any = true;
    s.ok_epoch = now_epoch;
    s.conn = "Tilkoblet";
    s.conn_ok = true;
    return false;
  }
  s.error = bz_error_text(status, err);
  s.error_epoch = now_epoch;
  // Serveren svarte som den skal når den avviser én måling eller ett brygg. Ellers er tilkoblingen i ulage.
  s.conn_ok = a == BZ_DROP || a == BZ_STOP_BREW;
  s.conn = s.conn_ok ? std::string("Tilkoblet") : s.error;
  if (a == BZ_DROP) {
    s.queue.remove_at(i);
    s.discarded++;
    s.dirty = true;
    s.retry_now();
  } else if (a == BZ_STOP_BREW) {
    uint32_t server = s.queue.slots[s.inflight.slot].server;
    int n = s.queue.purge_slot(s.inflight.slot);
    s.discarded += n;
    s.dirty = true;
    s.retry_now();
    if (s.link.active && s.link.server == server && s.inflight_id == s.link.id) {
      bz_end_link(s, err == "BREW_NOT_FOUND" ? BZ_END_NOT_FOUND : BZ_END_NOT_ACTIVE);
      return true;
    }
  } else if (a == BZ_HOLD) {
    s.hold = true;
    s.wait(now_ms, BZ_HOLD_MS);
  } else {
    s.hold = false;
    s.fails++;
    s.wait(now_ms, retry_after_ms > 0 ? retry_after_ms : bz_backoff_ms(s.fails));
    // Er det én bestemt måling serveren snubler i, skal den ikke sperre for de andre.
    if (status >= 500) {
      s.queue.move_last(i);
      s.dirty = true;
    }
  }
  return false;
}

// Skal køen lagres i flash nå? En måling som ble sendt med en gang, trenger aldri å lagres.
inline bool bz_should_save(BzState &s, uint32_t now_ms, bool shutdown) {
  if (!s.dirty) return false;
  if (s.queue.count == 0 && s.saved_count == 0) {
    s.dirty = false;
    return false;
  }
  return shutdown || !s.saved_any || (uint32_t) (now_ms - s.saved_ms) >= 5u * 60 * 1000;
}
inline void bz_mark_saved(BzState &s, uint32_t now_ms) {
  s.dirty = false;
  s.saved_any = true;
  s.saved_count = s.queue.count;
  s.saved_ms = now_ms;
}

// ---------- Tekster til skjermen ----------
enum BzLight { BZ_LIGHT_OFF, BZ_LIGHT_IDLE, BZ_LIGHT_OK, BZ_LIGHT_QUEUE, BZ_LIGHT_ERROR };

// Fargen på ikonet på forsiden.
inline BzLight bz_light(const BzState &s, bool enabled, uint32_t server, bool has_key) {
  if (!enabled || s.link.id[0] == 0 || s.link.ended == BZ_END_USER) return s.queue.count > 0 && enabled ? BZ_LIGHT_QUEUE : BZ_LIGHT_OFF;
  if (!s.link.active || !has_key || server == 0 || server != s.link.server || s.hold) return BZ_LIGHT_ERROR;
  if (s.fails > 0 || s.queue.count > 1) return BZ_LIGHT_QUEUE;
  return s.ok_any ? BZ_LIGHT_OK : BZ_LIGHT_IDLE;
}

// «2026-12-24» -> «24.12.2026». Ukjent format returneres som det er.
inline std::string bz_date(const std::string &d) {
  if (d.size() < 10 || d[4] != '-' || d[7] != '-') return d;
  return d.substr(8, 2) + "." + d.substr(5, 2) + "." + d.substr(0, 4);
}

// Én linje i nedtrekkslisten. Linjeskift skiller valgene, så de må ikke finnes i navnet.
inline std::string bz_option(const BzBrew &b) {
  std::string s = utf8_trim(b.name.empty() ? "Uten navn" : b.name, 48);
  for (char &c : s)
    if ((unsigned char) c < 0x20) c = ' ';
  if (!b.date.empty()) s += "  ·  " + bz_date(b.date);
  return s;
}

inline std::string bz_details(const BzBrew &b) {
  std::string s = b.style.empty() ? std::string("Stil ikke oppgitt") : utf8_trim(b.style, 60);
  s += "\nOG " + (std::isnan(b.og) ? std::string("ikke oppgitt") : fmt3(b.og));
  if (!std::isnan(b.fg)) s += "  ·  forventet FG " + fmt3(b.fg);
  if (!b.phase.empty()) s += "\n" + utf8_trim(b.phase, 60);
  if (!std::isnan(b.target)) s += (b.phase.empty() ? "\nØnsket " : "  ·  ønsket ") + fmt1(b.target) + " °C";
  return s;
}

}  // namespace nivamaler
