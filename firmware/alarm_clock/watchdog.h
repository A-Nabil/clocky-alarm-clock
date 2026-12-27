#pragma once
// Loop watchdog and restart-surviving alarm state (kept in a header so the Arduino prototype pass leaves it alone)
#include <Arduino.h>
#include <esp_system.h>

// ---------------- Loop watchdog ----------------
// A small task restarts the clock when loop() has not run for WDT_MS. loop() feeds it every pass;
// long things that run inside loop() (listening, speaking, the Wi-Fi wait) feed it too, because
// every delay() on the loop's own task counts as a sign of life. A single call that really can
// take long and does not delay() (a web request on the loop's task) asks for a grace period first.
// Alarm settings are saved to flash as soon as they change, so they survive the restart.
#define WDT_MS 30000
volatile uint32_t wdtBeatMs = 0, wdtGraceUntilMs = 0;
volatile bool wdtOn = false;
TaskHandle_t clkLoopTask = nullptr;
inline void wdtFeed() { wdtBeatMs = millis(); }
inline void wdtGrace(uint32_t ms) { wdtFeed(); wdtGraceUntilMs = millis() + ms; }
inline void wdtDelay(uint32_t ms) {                                // delay() that also feeds, when called by loop()'s task
  if (xTaskGetCurrentTaskHandle() == clkLoopTask) wdtFeed();
  delay(ms);
}
#define delay(ms) wdtDelay(ms)                                     // every delay() in this sketch goes through it

void wdtTask(void*) {
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(1000));
    uint32_t now = millis();
    if (wdtOn && now - wdtBeatMs > WDT_MS && (int32_t)(now - wdtGraceUntilMs) > 0) {
      Serial.printf("Watchdog: loop() stuck for %u ms, restarting\n", (unsigned)(now - wdtBeatMs));
      Serial.flush();
      esp_restart();
    }
  }
}

// What an alarm that already rang must remember over a watchdog restart (survives a software reset,
// not a power cut): which occurrence rang, and a snooze in progress. Plain RAM is lost on restart.
#define ALARM_RTC_MAGIC 0xA1A2B3C4u
RTC_NOINIT_ATTR uint32_t rtcMagic;
RTC_NOINIT_ATTR int32_t  rtcLastKey;
RTC_NOINIT_ATTR int32_t  rtcSnoozeUntil;

