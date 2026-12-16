#pragma once
// ===================== Your settings =====================

// Wi-Fi keeps the time and date right by itself, also after a restart or power cut.
// Easiest: leave these as they are and set Wi-Fi up from your phone
// (tap the clock, then WI-FI, then SET UP). Or fill them in here.
#define WIFI_SSID      "YourWiFi"
#define WIFI_PASS      "YourPassword"

// Stockholm time incl. summer time
#define TZ_INFO        "CET-1CEST,M3.5.0,M10.5.0/3"

// Where the weather forecast is for (needs Wi-Fi), until you change it on the
// settings page (tap the clock, then WI-FI, then SETTINGS PAGE).
#define WEATHER_LAT    59.33  // Stockholm
#define WEATHER_LON    18.07

// Voice the assistant starts with: an Azure Speech voice name. This one is a
// child's voice that speaks English only. Change it on the settings page.
#define AZURE_VOICE    "en-US-AnaNeural"
#define AZURE_VOICE_AR "ar-EG-SalmaNeural"   // used when the answer is in Arabic: an Egyptian voice

#define SNOOZE_MINUTES     5
#define RING_TIMEOUT_MIN   10     // stop by itself after this long
#define NIGHT_START_HOUR   22     // dim screen from...
#define NIGHT_END_HOUR     7      // ...until
#define BRIGHT_DAY         150    // 0-255; lower saves the most power
#define BRIGHT_NIGHT       12
#define BRIGHT_DIM         30     // when nobody has touched the clock for a while (MORE > Dim after)
#define BRIGHT_SAVE        90     // daytime brightness with MORE > Power saver on
#define VOLUME_MAX         1.0f   // 0.0-1.0: starting volume of the voice and the alarm; change both on the settings page

// ---- Music ----
// The radio station for "Radio" on the MUSIC tab (an MP3 stream; change it on the settings page).
// SomaFM Drone Zone: calm ambient music, free, no ads.
#define RADIO_URL "http://ice1.somafm.com/dronezone-128-mp3"

#define CHAR_ROTATE_MIN 10    // with several characters: switch to the next one every this many minutes, 0 = never

// ---- Display tweaks (change if the picture looks wrong) ----
#define LCD_ROTATION   3      // 1 or 3: flip if the picture is upside-down
#define LCD_INVERT     true   // colours look like a photo negative? toggle this
#define LCD_BGR        false  // red and blue swapped? toggle this

// ---- Top button: tactile switch between RXD and GND on the UART header ----
// (RXD is GPIO44; the serial monitor uses the USB port, so the UART pins are
//  free. Set PIN_BTN_GND to a pin number to drive that pin LOW as the ground
//  instead, e.g. 21 and 14 on the IO header)
#define PIN_BTN        44
#define PIN_BTN_GND    -1
