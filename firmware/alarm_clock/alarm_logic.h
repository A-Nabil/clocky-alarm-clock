#pragma once
// The decision "should the alarm ring right now?", kept free of Arduino types so it can be
// unit-tested on a PC (see firmware/tests/alarm_logic_test.cpp).
//
// It rings from any screen (the caller only skips it while already ringing) and also catches
// up: if the loop was blocked, or the clock was busy, through the alarm minute, it still rings
// when the alarm time passed no more than ALARM_CATCHUP_MIN minutes ago and has not rung yet.
#include <stdint.h>
#include <time.h>

#define ALARM_CATCHUP_MIN 5

enum AlarmAction { ALARM_NONE = 0, ALARM_RING = 1, ALARM_RING_SNOOZE = 2 };

struct AlarmCtx {
  bool     timeOk;          // the clock knows the real time
  bool     ringing;         // already ringing: nothing to decide
  bool     alarmOn;
  uint8_t  days;            // bit 0 = Sunday ... bit 6 = Saturday
  int      alarmH, alarmM;
  time_t   now;             // UTC seconds
  int      wday, hour, min; // `now` as local time
  int      lastKey;         // key of the last alarm that rang, -1 = none
  time_t   snoozeUntil;     // 0 = no snooze
  time_t   armedAt;         // the alarm was last edited at this time: occurrences before it do not count
};

struct AlarmDecision {
  AlarmAction action;
  int  key;                 // identifies this occurrence (minutes since 1970 of the alarm time); store it as lastKey
  int  alarmWday;           // weekday the alarm time belongs to (yesterday's, after midnight catch-up)
};

inline bool alarmIsWeekend(int wd) { return wd == 0 || wd == 6; }

inline AlarmDecision alarmDecide(const AlarmCtx& c) {
  AlarmDecision d = {ALARM_NONE, -1, c.wday};
  if (!c.timeOk || c.ringing) return d;
  if (c.alarmOn) {
    int nowMin = c.hour * 60 + c.min, alarmMin = c.alarmH * 60 + c.alarmM;
    int since = nowMin - alarmMin;                            // minutes since the alarm time, 0 = this very minute
    bool yesterday = since < 0;
    if (yesterday) since += 1440;                             // e.g. alarm 23:58, now 00:02
    if (since <= ALARM_CATCHUP_MIN) {
      int wd = yesterday ? (c.wday + 6) % 7 : c.wday;
      int key = (int)(c.now / 60) - since;
      bool armed = (time_t)key * 60 + 59 >= c.armedAt;        // not an occurrence that was over before the last edit
      if (((c.days >> wd) & 1) && key != c.lastKey && armed) {
        d.action = ALARM_RING; d.key = key; d.alarmWday = wd;
        return d;
      }
    }
  }
  if (c.snoozeUntil && c.now >= c.snoozeUntil) d.action = ALARM_RING_SNOOZE;
  return d;
}
