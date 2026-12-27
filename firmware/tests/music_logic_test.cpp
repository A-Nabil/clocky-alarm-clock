// g++ -std=c++17 -I../alarm_clock music_logic_test.cpp -o /tmp/music_logic_test && /tmp/music_logic_test
#include <cstdio>
#include <cstdlib>
#include <set>
#include "music_logic.h"

static int fails = 0, runs = 0;
#define CHECK(cond, name) do { runs++; if (!(cond)) { fails++; printf("FAIL: %s\n", name); } else printf("ok:   %s\n", name); } while (0)

int main() {
  // stations
  bool keysUnique = true, urlsOk = true;
  for (int i = 0; i < STATION_COUNT; i++) {
    for (int j = i + 1; j < STATION_COUNT; j++) if (!strcmp(STATIONS[i].key, STATIONS[j].key)) keysUnique = false;
    if (strncmp(STATIONS[i].url, "http", 4)) urlsOk = false;
  }
  CHECK(STATION_COUNT >= 15, "enough stations");
  CHECK(keysUnique, "station keys unique");
  CHECK(urlsOk, "station urls are http(s)");
  CHECK(!strcmp(STATIONS[stationFind("jazz")].key, "fipjazz"), "jazz -> first jazz station");
  CHECK(!strcmp(STATIONS[stationFind("Play some CLASSICAL music")].key, "classic"), "classical in a sentence");
  CHECK(!strcmp(STATIONS[stationFind("quran")].key, "tarateel"), "quran");
  CHECK(!strcmp(STATIONS[stationFind("lullaby")].key, "baby"), "lullaby word -> baby radio");
  CHECK(!strcmp(STATIONS[stationFind("kulthum")].key, "kulthum"), "station key matches");
  CHECK(stationFind("polka") == -1 && stationFind("") == -1, "unknown word -> -1");
  CHECK(stationFind("jaz") == -1, "no partial words");
  CHECK(stationStep(0, -1) == STATION_COUNT - 1 && stationStep(STATION_COUNT - 1, 1) == 0, "station step wraps");
  CHECK(stationStep(-1, 1) == 0 && stationStep(-1, -1) == STATION_COUNT - 1, "step from the settings station");

  // [PLAY ...]
  PlayCmd c = parsePlayCmd("rain 20");
  CHECK(c.kind == MUSIC_RAIN && c.minutes == 20 && c.station == -2, "rain 20");
  c = parsePlayCmd("radio");
  CHECK(c.kind == MUSIC_RADIO && c.station == -2 && c.minutes == 0, "radio keeps the chosen station");
  c = parsePlayCmd("jazz");
  CHECK(c.kind == MUSIC_RADIO && c.station == stationFind("jazz"), "jazz picks a station");
  c = parsePlayCmd("radio classical 45");
  CHECK(c.kind == MUSIC_RADIO && c.station == stationFind("classical") && c.minutes == 45, "radio classical 45");
  c = parsePlayCmd("Lullaby 30");
  CHECK(c.kind == MUSIC_LULLABY && c.minutes == 30, "lullaby synthesised music box stays");
  c = parsePlayCmd("card shuffle 60");
  CHECK(c.kind == MUSIC_LOCAL && c.action == PLAY_SHUFFLE_ON && c.minutes == 60, "card shuffle 60");
  c = parsePlayCmd("sd");
  CHECK(c.kind == MUSIC_LOCAL, "sd -> card");
  c = parsePlayCmd("next");
  CHECK(c.action == PLAY_NEXT && !c.explicitKind, "next, no kind named");
  c = parsePlayCmd("rain 5"); CHECK(c.explicitKind, "kind named");
  c = parsePlayCmd("whatever");
  CHECK(c.kind == MUSIC_RADIO && c.station == -2, "unknown -> radio as before");
  c = parsePlayCmd("noise");
  CHECK(c.kind == MUSIC_NOISE, "noise");
  CHECK(musicUsesRing(MUSIC_RADIO) && musicUsesRing(MUSIC_LOCAL) && !musicUsesRing(MUSIC_RAIN) && !musicUsesRing(MUSIC_OFF), "ring kinds");

  // file names
  CHECK(isMusicFileName("/music/a.mp3") && isMusicFileName("B.MP3") && isMusicFileName("x y.Mp3"), "mp3 names");
  CHECK(!isMusicFileName("/music/._a.mp3") && !isMusicFileName("a.wav") && !isMusicFileName(".mp3") && !isMusicFileName("mp3"), "non-music names");

  // playlist in order
  Playlist p; p.reset(5, false, 1);
  int seq[7]; for (int i = 0; i < 7; i++) { seq[i] = p.current(); p.next(); }
  CHECK(seq[0] == 0 && seq[4] == 4 && seq[5] == 0 && seq[6] == 1, "in order, wraps");
  p.reset(5, false, 1); CHECK(p.prev() == 4 && p.prev() == 3, "prev wraps backwards");
  p.reset(0, true, 1); CHECK(p.current() == -1 && p.next() == -1 && p.prev() == -1, "empty list");
  p.reset(1, true, 1); CHECK(p.next() == 0 && p.next() == 0, "single track repeats");

  // shuffle: every track once per round, no repeat across rounds
  p.reset(50, true, 12345);
  std::set<int> seen; bool perm = true;
  for (int i = 0; i < 50; i++) { if (!seen.insert(p.current()).second) perm = false; p.next(); }
  CHECK(perm && seen.size() == 50, "shuffle plays every track once per round");
  bool noRepeat = true; int last = -1;
  for (int r = 0; r < 300; r++) { int t = p.current(); if (t == last) noRepeat = false; last = t; p.next(); }
  CHECK(noRepeat, "shuffle never repeats back to back");
  p.reset(10, true, 99); bool moved = false; for (int i = 0; i < 10; i++) if (p.order[i] != i) moved = true;
  CHECK(moved, "shuffle changes the order");
  p.reset(10, false, 1); p.next(); p.next(); p.next();
  int cur = p.current(); p.setShuffle(true);
  CHECK(p.current() == cur && p.shuffle, "turning shuffle on keeps the track");
  std::set<int> s2; for (int i = 0; i < 10; i++) { s2.insert(p.current()); p.next(); }
  CHECK(s2.size() == 10, "after setShuffle still a full round");
  cur = p.current(); p.setShuffle(false); CHECK(p.current() == cur && !p.shuffle, "turning it off keeps the track");
  p.reset(PLAYLIST_MAX + 100, false, 1); CHECK(p.n == PLAYLIST_MAX, "list is capped");

  // search words and Radio Browser
  c = parsePlayCmd("radio reggae 30");
  CHECK(c.kind == MUSIC_RADIO && !strcmp(c.query, "reggae") && c.minutes == 30, "unknown genre becomes a search query");
  c = parsePlayCmd("some bossa nova music please");
  CHECK(!strcmp(c.query, "bossa nova"), "filler words dropped from the query");
  c = parsePlayCmd("jazz"); CHECK(!c.query[0], "known station: no query");
  c = parsePlayCmd("rain 20"); CHECK(!c.query[0], "kind: no query");
  c = parsePlayCmd("next"); CHECK(!c.query[0], "next: no query");
  char enc[40]; urlEncode("bossa nova&x", enc, sizeof(enc));
  CHECK(!strcmp(enc, "bossa%20nova%26x"), "url encode");
  const char* js = "[{\"name\":\"Bad AAC\",\"codec\":\"AAC\",\"url_resolved\":\"http://a/b\"},"
                   "{\"tags\":\"{x}\",\"name\":\"Rock \\\"FM\\\"\",\"url_resolved\":\"https:\\/\\/s.example\\/live?a=1\",\"codec\":\"MP3\"},"
                   "{\"name\":\"Other\",\"codec\":\"MP3\",\"url_resolved\":\"http://c/d\"}]";
  char url[100], nm[40];
  CHECK(rbParseFirst(js, url, sizeof(url), nm, sizeof(nm)) && !strcmp(url, "https://s.example/live?a=1") && !strcmp(nm, "Rock \"FM\""), "first MP3 station, escapes handled");
  CHECK(!rbParseFirst("[]", url, sizeof(url), nm, sizeof(nm)) && !rbParseFirst("[{\"codec\":\"MP3\",\"url_resolved\":\"ftp://x\"}]", url, sizeof(url), nm, sizeof(nm)), "empty or non-http result");

  c = parsePlayCmd("radio 20 minutes"); CHECK(!c.query[0] && c.minutes == 20, "duration words are not a search query");
  c = parsePlayCmd("radio for an hour"); CHECK(!c.query[0], "hour is not a search query");
  CHECK(!rbParseFirst("[{\"codec\":\"MP3\",\"url_resolved\":\"http://aaaaaaaaaaaa\"}]", url, 10, nm, sizeof(nm)), "too long address is rejected");

  printf("%d/%d passed\n", runs - fails, runs);
  return fails ? 1 : 0;
}
