#pragma once
// Music choices that need no Arduino types, so they can be unit-tested on a PC
// (firmware/tests/music_logic_test.cpp): the music kinds, picking a radio station by a word,
// parsing Clocky's [PLAY ...] command, and the playlist for the card (next, previous, shuffle).
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include "stations.h"

enum { MUSIC_OFF = -1, MUSIC_RADIO, MUSIC_LULLABY, MUSIC_RAIN, MUSIC_OCEAN, MUSIC_NOISE, MUSIC_LOCAL, MUSIC_KINDS };
static const char* const MUSIC_NAMES[MUSIC_KINDS] = {"Radio", "Lullaby", "Rain", "Ocean", "Noise", "Card"};
static const char* const MUSIC_WORDS[MUSIC_KINDS] = {"radio", "lullaby", "rain", "ocean", "noise", "card"};   // what Clocky asks for

inline bool musicUsesRing(int kind) { return kind == MUSIC_RADIO || kind == MUSIC_LOCAL; }   // decoded MP3 through the ring buffer

// ---- stations ----
inline bool wordInList(const char* list, const char* w) {          // w is one lower-case word; list is space separated
  size_t n = strlen(w);
  if (!n) return false;
  for (const char* p = list; *p;) {
    while (*p == ' ') p++;
    const char* e = p;
    while (*e && *e != ' ') e++;
    if ((size_t)(e - p) == n && !strncmp(p, w, n)) return true;
    p = e;
  }
  return false;
}
// the first station that one of the words in `text` names (its key or one of its words), or -1
inline int stationFind(const char* text) {
  char buf[96]; size_t n = 0;
  for (; text[n] && n < sizeof(buf) - 1; n++) buf[n] = tolower((unsigned char)text[n]);
  buf[n] = 0;
  for (char* save = nullptr, *w = strtok_r(buf, " ,.;:!?", &save); w; w = strtok_r(nullptr, " ,.;:!?", &save))
    for (int i = 0; i < STATION_COUNT; i++)
      if (!strcmp(STATIONS[i].key, w) || wordInList(STATIONS[i].words, w)) return i;
  return -1;
}
inline int stationStep(int cur, int dir) {                         // next (+1) or previous (-1), wrapping; -1 = the settings page station
  if (cur < 0 || cur >= STATION_COUNT) return dir > 0 ? 0 : STATION_COUNT - 1;
  return (cur + dir + STATION_COUNT) % STATION_COUNT;
}

// ---- Clocky's [PLAY x N] command, e.g. "rain 20", "jazz", "radio classical 45", "card shuffle", "next" ----
enum { PLAY_NONE = 0, PLAY_NEXT, PLAY_PREV, PLAY_SHUFFLE_ON, PLAY_SHUFFLE_OFF };
struct PlayCmd { int kind; int station; int minutes; int action; bool explicitKind; char query[48]; };   // query: words no station matched, for a Radio Browser search
   // station -2 = keep the one chosen, minutes 0 = not said
inline PlayCmd parsePlayCmd(const char* text) {
  PlayCmd c = {MUSIC_RADIO, -2, 0, PLAY_NONE, false, ""};
  char buf[96]; size_t n = 0;
  for (; text[n] && n < sizeof(buf) - 1; n++) buf[n] = tolower((unsigned char)text[n]);
  buf[n] = 0;
  bool first = true, kindSet = false;
  for (char* save = nullptr, *w = strtok_r(buf, " ,.;:!?", &save); w; w = strtok_r(nullptr, " ,.;:!?", &save), first = false) {
    if (isdigit((unsigned char)w[0])) { if (!c.minutes) c.minutes = atoi(w); continue; }
    if (!strcmp(w, "next") || !strcmp(w, "skip")) { c.action = PLAY_NEXT; continue; }
    if (!strcmp(w, "prev") || !strcmp(w, "previous") || !strcmp(w, "back")) { c.action = PLAY_PREV; continue; }
    if (!strcmp(w, "shuffle")) { c.action = PLAY_SHUFFLE_ON; continue; }
    if (!strcmp(w, "inorder") || !strcmp(w, "unshuffle")) { c.action = PLAY_SHUFFLE_OFF; continue; }
    if (!strcmp(w, "sd") || !strcmp(w, "local") || !strcmp(w, "mp3") || !strcmp(w, "library") || !strcmp(w, "files")) { c.kind = MUSIC_LOCAL; kindSet = true; continue; }
    if (!kindSet || c.kind == MUSIC_RADIO) {
      bool hit = false;
      for (int k = 0; k < MUSIC_KINDS; k++) if (first && !strncmp(w, MUSIC_WORDS[k], strlen(MUSIC_WORDS[k]))) { c.kind = k; kindSet = hit = true; break; }
      if (hit) continue;
      int s = stationFind(w);
      if (s >= 0) { c.kind = MUSIC_RADIO; c.station = s; kindSet = true; continue; }
      static const char* const FILLER = "some the a an me my please music radio station stations on to for of and play listen put minute minutes min mins hour hours hr hrs second seconds sec secs";
      if (!wordInList(FILLER, w) && strlen(w) > 1 && strlen(c.query) + strlen(w) + 2 < sizeof(c.query)) {
        if (c.query[0]) strcat(c.query, " ");
        strcat(c.query, w);
      }
    }
  }
  if ((c.action == PLAY_SHUFFLE_ON || c.action == PLAY_SHUFFLE_OFF) && !kindSet) { c.kind = MUSIC_LOCAL; kindSet = true; }
  c.explicitKind = kindSet;
  return c;
}

// ---- the card: which file is next ----
inline bool isMusicFileName(const char* name) {                    // .mp3 files, not hidden ones (macOS leaves ._ copies on cards)
  const char* base = strrchr(name, '/'); base = base ? base + 1 : name;
  size_t n = strlen(base);
  if (n < 5 || base[0] == '.') return false;
  const char* e = base + n - 4;
  return e[0] == '.' && tolower((unsigned char)e[1]) == 'm' && tolower((unsigned char)e[2]) == 'p' && e[3] == '3';
}

#define PLAYLIST_MAX 400
struct Playlist {
  uint16_t order[PLAYLIST_MAX];
  int n = 0, pos = 0;
  bool shuffle = false;
  uint32_t rng = 2463534242u;
  uint32_t rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
  void build(int keepTrack) {                                      // keepTrack: the track that must come first (or -1)
    for (int i = 0; i < n; i++) order[i] = i;
    if (shuffle) for (int i = n - 1; i > 0; i--) { int j = rnd() % (i + 1); uint16_t t = order[i]; order[i] = order[j]; order[j] = t; }
    pos = 0;
    if (keepTrack >= 0) for (int i = 0; i < n; i++) if (order[i] == keepTrack) {
      if (shuffle) { uint16_t t = order[0]; order[0] = order[i]; order[i] = t; } else pos = i;   // in order: carry on from there
      break;
    }
  }
  void reset(int count, bool shuf, uint32_t seed) { n = count < 0 ? 0 : count > PLAYLIST_MAX ? PLAYLIST_MAX : count; shuffle = shuf; if (seed) rng = seed; build(-1); }
  int current() const { return n ? order[pos] : -1; }
  int next() {                                                     // a reshuffle at the end never repeats the track that just played
    if (!n) return -1;
    if (++pos >= n) { int last = order[n - 1]; build(-1); if (shuffle && n > 1 && order[0] == last) { uint16_t t = order[0]; order[0] = order[1]; order[1] = t; } pos = 0; }
    return order[pos];
  }
  int prev() { if (!n) return -1; pos = (pos + n - 1) % n; return order[pos]; }
  void setShuffle(bool on) { if (on == shuffle) return; int cur = current(); shuffle = on; build(cur); }
};

// ---- Radio Browser (all.api.radio-browser.info): search for a station by genre or name ----
// urlEncode: letters and digits stay, everything else becomes %XX
inline void urlEncode(const char* in, char* out, size_t cap) {
  size_t n = 0;
  for (; *in && n + 4 < cap; in++) {
    if (isalnum((unsigned char)*in)) out[n++] = *in;
    else { static const char H[] = "0123456789ABCDEF"; out[n++] = '%'; out[n++] = H[(unsigned char)*in >> 4]; out[n++] = H[*in & 15]; }
  }
  out[n] = 0;
}
// the string value of "key" in the flat JSON object text [o, e); false if absent. Handles \/ and \" escapes.
inline bool jsonStr(const char* o, const char* e, const char* key, char* out, size_t cap) {
  char pat[24]; snprintf(pat, sizeof(pat), "\"%s\":\"", key);
  const char* p = o;
  size_t pl = strlen(pat);
  for (; p + pl <= e; p++) if (!strncmp(p, pat, pl)) break;
  if (p + pl > e) return false;
  p += pl;
  size_t n = 0;
  for (; p < e && *p != '"'; p++) {
    if (*p == '\\' && p + 1 < e) p++;
    if (n + 1 >= cap) { out[n] = 0; return false; }                  // too long: a cut-off address would be a dead one
    out[n++] = *p;
  }
  out[n] = 0;
  return true;
}
// the first station in the search result (a JSON array) that is MP3 and has an http(s) address
inline bool rbParseFirst(const char* json, char* url, size_t urlCap, char* name, size_t nameCap) {
  for (const char* p = json; (p = strchr(p, '{')); ) {
    const char* e = p + 1; bool q = false;
    for (; *e && (q || *e != '}'); e++) { if (*e == '\\' && e[1]) e++; else if (*e == '"') q = !q; }
    if (!*e) return false;
    char codec[16];
    if (jsonStr(p, e, "codec", codec, sizeof(codec)) && !strcasecmp(codec, "MP3") &&
        jsonStr(p, e, "url_resolved", url, urlCap) && !strncmp(url, "http", 4)) {
      if (!jsonStr(p, e, "name", name, nameCap) || !name[0]) snprintf(name, nameCap, "Radio");
      return true;
    }
    p = e;
  }
  return false;
}
