# Fitting: what every slot item draws

The inventory behind the fitting framework (plan Phase 29): for each item a slot row can hold,
what it draws today (src/c/slots.c `item_draw`), its widest content, what it shows before its
data is in, and how it can narrow. Fonts: **24** is the face's own 24 px font (tt-24, which also
holds the icons), **19** the 19 px one (tt-19), **14** the badge font.

Kinds:

- **fixed**: one width once placed (bounded digits, fixed icons).
- **locale**: words from the watch's language (`strftime`); the watch measures all 7 days or
  12 months itself at placement.
- **live**: the width changes while the face runs (charging, a Glance, Do Not Disturb). The
  fit reserves the widest state.
- **phone text**: text from the phone or the settings, of any length.
- **scrolling**: takes the room left and scrolls during a Glance.

Narrower forms are proposals; the first form is always today's.

| Item (settings key) | Draws today | Widest content | Before data | Kind | Narrower forms |
|---|---|---|---|---|---|
| `IT_DAY` (day) | weekday, 24 | locale, 3 letters in English ("WED") | - | locale | - |
| `IT_DAY_LONG` (dayLong) | weekday in full, 24 | "WEDNESDAY" (buffer 11) | - | locale | the short day |
| `IT_DATE` (date) | dd/mm, fixed digit cells, slash in accent | "88/88" | - | fixed | - |
| `IT_MONTH` (month) | month, 24 | "MAY".."SEP" | - | locale | - |
| `IT_MONTH_LONG` (monthLong) | month in full, 24 | "SEPTEMBER" | - | locale | the short month |
| `IT_DAY_NUM` (dayNum) | day of the month | "28" | - | fixed | - |
| `IT_WEEK` (week) | accent W + ISO week | "W53" | - | fixed | - |
| `IT_YEAR` (year) | year | "2026" | - | fixed | - |
| `IT_FULL_DATE` (fullDate) | "6 DEC 2026" or "DEC 6 2026" (date order) | "28 SEP 2026" | - | locale | the year in two digits ("28 SEP 26"), then without it ("28 SEP") |
| `IT_ISO_DATE` (isoDate) | 2026-12-06, dashes in accent | fixed digits | - | fixed | month and day ("12-06") |
| `IT_BADGE` (badge) | icon 24 + text 14 | the room left | - | scrolling | - |
| `IT_TEXT` (text, compact) | text, 24 | 31 characters | nothing | phone text | 19 px, then scrolling (today it is left out when too wide) |
| `IT_NOTIF` (notifications, compact) | bell + count | count from the phone, unbounded | nothing; "--" without permission | phone text | bound at "99+" |
| `IT_MEETING` (meeting, compact) | next meeting's time, "TMR", or "--" | "23:59" | "--" | fixed | - |
| `IT_HR` (heartRate) | big heart or HR + bpm, "!" while live | "HR 199 !" | "--"; hidden in Do Not Disturb | live | the label instead of the heart icon |
| `IT_HR_AVG` (heartRateAvg) | AV + bpm | "AV 199" | "--" | fixed | - |
| `IT_HR_RANGE` (heartRateRange) | heart + low-high | "199-199" | "--" | fixed | - |
| `IT_STEPS` (steps) | steps icon or ST + count | unbounded | "--" | fixed once bound | "99999", then "123K" |
| `IT_STEPS_TYP` (stepsTypical) | icon + ahead/behind | unbounded, signed | "--" | fixed once bound | as steps |
| `IT_STEPS_GOAL` (stepsGoal) | icon + % of goal | unbounded ("250%") | "--" | fixed once bound | bound at "999%" |
| `IT_STEPS_LEFT` (stepsLeft) | icon + steps to go, signed | unbounded | "--" | fixed once bound | as steps |
| `IT_DIST` (distance) | KM or MI + d.d | "99.9" | "--" | fixed | - |
| `IT_KCAL` (calories) | KC + number | "9999" | "--" | fixed | - |
| `IT_SLEEP` (sleep) | SL + h:mm | "23:59" | "--" | fixed | - |
| `IT_DEEP` (deepSleep) | DS + h:mm | "23:59" | "--" | fixed | - |
| `IT_ACTIVE` (activeTime) | AT + h:mm | "23:59" | "--" | fixed | - |
| `IT_BATT` (battery) | icon, or number + %; the icon gains the number while charging and in a Glance | "100%" + icon | - | live | the icon only |
| `IT_STATUS` (status) | up to 3 icons: Bluetooth lost, Do Not Disturb, charging | 3 icons | nothing when none is active | live | - |
| `IT_WX_ICON` (weatherIcon) | weather icon | one icon | nothing | fixed | - |
| `IT_WX_COND` (weatherCond) | icon + condition, 19 | condition from the phone, 11 characters | nothing | phone text | the icon only |
| `IT_WX_TEMP` (temperature) | temperature + unit | "-40°F" | nothing, or "--" when too old | fixed | - |
| `IT_WX_HERE` (weatherHere, compact) | icon + temperature | icon + "-40°F" | nothing, or "--" | fixed | the temperature only |
| `IT_SUN` (sun) | sunrise or sunset icon (or SR/SS) + time | "23:59" | "--" | fixed | - |
| `IT_RAIN` (rain) | rain icon or RN + % | "100%" | "--" | fixed | - |
| `IT_HILO` (hiLo) | high/low, slash in accent | "-40°/-40°" | "--" | fixed | the high only |
| `IT_AQI` (aqi) | AQ + index | "AQ 500" | "--" | fixed | - |
| `IT_ZONE1-6` (zone1-6, compact time) | code 14 + time 19 | "WWW 23:59" | "--:--" | fixed | - |
| `IT_PLACE1-4` (place1-4, compact place weather) | code 14 + icon + temperature | code + icon + "-40°F" | the code only | fixed | without the icon |
| `IT_COUNTDOWN` (countdown) | label (up to 3) + days, then h:mm | "NYE 999D" | "--" | fixed once bound | without the label |

Outside slot rows, the item beside the small clock (`s_clock_item`, src/c/draw.c) has its own
fitting path and joins the same rules. The full-width rows (weather, time rows, place weather, the
meeting, notifications, text) keep their own layouts; their scrolling labels (the weather
condition, place-weather condition, the meeting title, the notification title, the text) keep
flexing live.

Open points (plan, Simon to decide): whether a slot keeps its room while its item has no data yet
(today an empty item takes no room), and which faces may change once because they fit only
today's value.
