// g++ -std=c++17 -I../alarm_clock alarm_logic_test.cpp -o /tmp/alarm_logic_test && /tmp/alarm_logic_test
#include <cstdio>
#include <cstdlib>
#include "alarm_logic.h"

static int fails = 0, runs = 0;
#define CHECK(cond, name) do { runs++; if (!(cond)) { fails++; printf("FAIL: %s\n", name); } else printf("ok:   %s\n", name); } while (0)

// UTC-based test calendar (timezone does not matter for the logic)
static AlarmCtx at(int y, int mo, int d, int h, int mi, int s = 0) {
  tm t = {}; t.tm_year = y - 1900; t.tm_mon = mo - 1; t.tm_mday = d; t.tm_hour = h; t.tm_min = mi; t.tm_sec = s;
  time_t now = timegm(&t);
  tm l; gmtime_r(&now, &l);
  AlarmCtx c = {};
  c.timeOk = true; c.alarmOn = true; c.days = 0x7F; c.alarmH = 7; c.alarmM = 0;
  c.now = now; c.wday = l.tm_wday; c.hour = l.tm_hour; c.min = l.tm_min;
  c.lastKey = -1; c.snoozeUntil = 0; c.armedAt = 0;
  return c;
}

int main() {
  // 2026-12-28 is a Monday
  { AlarmCtx c = at(2026, 12, 28, 7, 0, 10); auto d = alarmDecide(c);
    CHECK(d.action == ALARM_RING, "alarm minute (idle clock screen)"); }
  { AlarmCtx c = at(2026, 12, 28, 7, 0, 10); auto d = alarmDecide(c);   // screen is irrelevant to the decision: settings/music/assistant
    CHECK(d.action == ALARM_RING && d.key == (int)(c.now / 60), "alarm minute while on settings/music screen (caller passes no screen)"); }
  { AlarmCtx c = at(2026, 12, 28, 7, 0, 10); c.ringing = true;
    CHECK(alarmDecide(c).action == ALARM_NONE, "already ringing: nothing"); }
  { AlarmCtx c = at(2026, 12, 28, 7, 3, 40); auto d = alarmDecide(c);
    CHECK(d.action == ALARM_RING && d.key == (int)(c.now / 60) - 3, "blocked loop: catch-up 3 min late"); }
  { AlarmCtx c = at(2026, 12, 28, 7, 5, 59);
    CHECK(alarmDecide(c).action == ALARM_RING, "catch-up at exactly 5 min late"); }
  { AlarmCtx c = at(2026, 12, 28, 7, 6, 0);
    CHECK(alarmDecide(c).action == ALARM_NONE, "6 min late: too late, no ring"); }
  { AlarmCtx c = at(2026, 12, 28, 7, 30, 0);
    CHECK(alarmDecide(c).action == ALARM_NONE, "30 min late: no ring"); }
  { AlarmCtx c = at(2026, 12, 28, 6, 59, 59);
    CHECK(alarmDecide(c).action == ALARM_NONE, "one minute early: no ring"); }
  { AlarmCtx c = at(2026, 12, 28, 7, 2, 0); c.lastKey = (int)(c.now / 60) - 2;
    CHECK(alarmDecide(c).action == ALARM_NONE, "already triggered key: no double ring"); }
  { AlarmCtx c = at(2026, 12, 28, 7, 0, 30); c.lastKey = (int)(c.now / 60);
    CHECK(alarmDecide(c).action == ALARM_NONE, "already triggered in the exact minute"); }
  { AlarmCtx c = at(2026, 12, 28, 7, 0, 30); c.alarmOn = false;
    CHECK(alarmDecide(c).action == ALARM_NONE, "alarm switched off"); }
  { AlarmCtx c = at(2026, 12, 28, 7, 0, 30); c.timeOk = false;
    CHECK(alarmDecide(c).action == ALARM_NONE, "time not valid yet"); }
  // day rollover
  { AlarmCtx c = at(2026, 12, 28, 0, 2, 0); c.alarmH = 23; c.alarmM = 58;       // Monday 00:02, alarm was Sunday 23:58
    c.days = 1 << 0;                                                           // Sunday only
    auto d = alarmDecide(c);
    CHECK(d.action == ALARM_RING && d.alarmWday == 0 && d.key == (int)(c.now / 60) - 4, "rollover 23:58 -> 00:02 rings for yesterday (Sunday)"); }
  { AlarmCtx c = at(2026, 12, 28, 0, 2, 0); c.alarmH = 23; c.alarmM = 58;
    c.days = 1 << 1;                                                           // Monday only: yesterday (Sunday) is not an alarm day
    CHECK(alarmDecide(c).action == ALARM_NONE, "rollover: yesterday not an alarm day"); }
  { AlarmCtx c = at(2026, 12, 28, 0, 2, 0); c.alarmH = 23; c.alarmM = 58;
    c.days = 1 << 0; c.lastKey = (int)(c.now / 60) - 4;                        // it already rang at 23:58
    CHECK(alarmDecide(c).action == ALARM_NONE, "rollover: already rang before midnight"); }
  { AlarmCtx c = at(2027, 1, 1, 0, 1, 0); c.alarmH = 23; c.alarmM = 59;         // year rollover (Thu 2027-01-01, from Thu 2026-12-31)
    auto d = alarmDecide(c);
    CHECK(d.action == ALARM_RING && d.alarmWday == 4, "year rollover rings once"); }
  // weekend one-shot: the caller clears alarmWday's bit when it rings; afterwards it must not ring again
  { AlarmCtx c = at(2026, 12, 26, 7, 1, 0);                                     // Saturday
    auto d = alarmDecide(c);
    CHECK(d.action == ALARM_RING && d.alarmWday == 6 && alarmIsWeekend(d.alarmWday), "Saturday alarm rings, flagged as weekend one-shot");
    c.days &= ~(1 << d.alarmWday); c.lastKey = d.key; c.now += 120; c.min += 2;
    CHECK(alarmDecide(c).action == ALARM_NONE, "weekend one-shot: no second ring after its day bit is cleared"); }
  { AlarmCtx c = at(2026, 12, 26, 7, 1, 0); c.days = 0x3E;                      // Mon-Fri only, Saturday
    CHECK(alarmDecide(c).action == ALARM_NONE, "Saturday not in days: no ring"); }
  { AlarmCtx c = at(2026, 12, 27, 0, 2, 0); c.alarmH = 23; c.alarmM = 58; c.days = 0x3E;  // Sunday 00:02, alarm "Saturday 23:58" but Sat not set
    CHECK(alarmDecide(c).action == ALARM_NONE, "midnight catch-up respects the weekday of the alarm, not today"); }
  // snooze
  { AlarmCtx c = at(2026, 12, 28, 7, 5, 0); c.lastKey = (int)(c.now / 60) - 5; c.snoozeUntil = c.now - 1;
    CHECK(alarmDecide(c).action == ALARM_RING_SNOOZE, "snooze expired: rings again"); }
  { AlarmCtx c = at(2026, 12, 28, 7, 3, 0); c.lastKey = (int)(c.now / 60) - 3; c.snoozeUntil = c.now + 120;
    CHECK(alarmDecide(c).action == ALARM_NONE, "snooze still pending: no ring, no catch-up of the same key"); }
  { AlarmCtx c = at(2026, 12, 28, 9, 0, 0); c.lastKey = 123; c.snoozeUntil = c.now - 600;   // loop was blocked past the snooze end
    CHECK(alarmDecide(c).action == ALARM_RING_SNOOZE, "snooze overdue after a blocked loop still rings"); }
  // edits
  { AlarmCtx c = at(2026, 12, 28, 7, 3, 0); c.armedAt = c.now;                  // alarm just set to 07:00 at 07:03: do not ring for the past
    CHECK(alarmDecide(c).action == ALARM_NONE, "alarm edited after its time passed: no catch-up"); }
  { AlarmCtx c = at(2026, 12, 28, 7, 0, 30); c.armedAt = c.now;                 // set to the current minute
    CHECK(alarmDecide(c).action == ALARM_RING, "alarm set to the current minute rings"); }
  printf("\n%d checks, %d failed\n", runs, fails);
  return fails ? 1 : 0;
}
