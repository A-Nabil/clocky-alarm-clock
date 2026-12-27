#pragma once
// Internet radio stations for the MUSIC tab and for "play jazz" (see music_logic.h).
// Only free, public MP3 streams (libhelix decodes MP3, not AAC). All of them answered with audio/mpeg
// and valid MP3 frames when checked from a PC with curl; stations come and go, so a dead one just
// makes the clock fall back to the ocean sound. Change or add lines freely.
// words: what you can say or type to pick it ("play jazz"); the first station that has the word wins.
#include <stddef.h>

struct Station { const char* key; const char* name; const char* words; const char* url; };

static const Station STATIONS[] = {
  {"drone",   "Drone Zone (ambient)",  "ambient drone relax calm space",  "http://ice1.somafm.com/dronezone-128-mp3"},
  {"salad",   "Groove Salad (chill)",  "chill chillout downtempo groove", "http://ice1.somafm.com/groovesalad-128-mp3"},
  {"lush",    "Lush (mellow)",         "mellow lush vocal",               "http://ice1.somafm.com/lush-128-mp3"},
  {"deep",    "Deep Space One",        "deep sleep",                      "http://ice1.somafm.com/deepspaceone-128-mp3"},
  {"fluid",   "Fluid (instrumental)",  "fluid instrumental hiphop",       "http://ice1.somafm.com/fluid-128-mp3"},
  {"fipjazz", "FIP Jazz",              "jazz fip",                        "http://icecast.radiofrance.fr/fipjazz-midfi.mp3"},
  {"lajazz",  "France Musique Jazz",   "jazz swing",                      "http://icecast.radiofrance.fr/francemusiquelajazz-midfi.mp3"},
  {"jazzwr",  "Jazz Radio",            "jazz smooth",                     "http://jazz-wr04.ice.infomaniak.ch/jazz-wr04-128.mp3"},
  {"classic", "Classical (1.FM)",      "classical classic piano orchestra", "http://strm112.1.fm/classical_mobile_mp3"},
  {"radio4",  "NPO Radio 4 Classical", "classical concert",               "http://icecast.omroep.nl/radio4-bb-mp3"},
  {"teddy",   "Radio Teddy (kids)",    "kids children kid songs",         "http://streamtdy.ir-media-tec.com/live/mp3-128/web/play.mp3"},
  {"junior",  "Radio Junior (kids)",   "junior kids children",            "http://live.slovakradio.sk:8000/Junior_128.mp3"},
  {"baby",    "Baby Sleep Radio",      "lullaby lullabies baby sleep",    "https://radio.hearme.fm:8128/stream"},
  {"tarateel","Quran (Tarateel)",      "quran koran tarateel recitation", "https://qurango.net/radio/tarateel"},
  {"quranmix","Quran (mixed reciters)","quran koran reciters",            "https://qurango.net/radio/mix"},
  {"fairuz",  "Fairuz",                "arabic fairuz arab",              "https://stream.zeno.fm/xkhnk4vee18uv"},
  {"kulthum", "Umm Kulthum",           "arabic kulthum classic-arabic",   "https://stream.zeno.fm/zsgrfxg71s8uv"},
  {"aswat",   "Aswat FM (Arabic pop)", "arabic pop aswat",                "https://broadcast.ice.infomaniak.ch/aswat-high.mp3"},
  {"folk",    "Folk Forward",          "folk acoustic",                   "http://ice1.somafm.com/folkfwd-128-mp3"},
  {"rp",      "Radio Paradise",        "paradise rock eclectic",          "http://stream.radioparadise.com/mp3-128"},
};
static const int STATION_COUNT = sizeof(STATIONS) / sizeof(STATIONS[0]);
