# ESP32-S3 desk alarm clock (LCDWIKI ES3C28P)

A desk alarm clock shaped like a ball (about 113 mm across) with a big round "bite"
scooped out of the front. The bite is lined with a black bezel that holds the 2.8"
touch screen, and the whole face looks up by 15°. A big snooze button sits on top and
the speaker is behind a grille in the back. The ball splits into a front half and a
back half. The wake-up jingle is an original design.

## Screens

Captured from the clock itself. The character slot shows the sun here; you add your own characters (see *Add your own characters*).

| Midnight | Pixel jump | Block jump |
|---|---|---|
| ![](firmware/screenshots/clock_midnight.png) | ![](firmware/screenshots/clock_pixel_jump.png) | ![](firmware/screenshots/clock_block_jump.png) |
| **Words** | **World** | **Night** |
| ![](firmware/screenshots/clock_words.png) | ![](firmware/screenshots/clock_world.png) | ![](firmware/screenshots/night.png) |
| **Alarm setup** | **Settings (MORE)** | **Alarm ringing** |
| ![](firmware/screenshots/alarm_setup.png) | ![](firmware/screenshots/settings.png) | ![](firmware/screenshots/ring.png) |
| **Clocky listening** | **Clocky talking** | **Clocky's answer** |
| ![](firmware/screenshots/robot_listening.png) | ![](firmware/screenshots/robot_talking.png) | ![](firmware/screenshots/answer.png) |

## What's in the kit

| Folder | Contents |
|---|---|
| `enclosure/alarm_clock_enclosure.scad` | Parametric enclosure for OpenSCAD: body, black bezel, back lid, top button, fit test, collision check |
| `enclosure/stl/` | Ready-made STL files, `all_parts.stl` with every part on one plate, Bambu Studio projects (`.3mf`) and preview images |
| `enclosure/bezel_smooth_X2D.json` | Bambu Studio print settings for a smooth bezel |
| `firmware/alarm_clock/` | Arduino sketch (`alarm_clock.ino`) + `config.h` |

## Extra parts you need

- 1 × 12×12 mm tactile switch (7.3 mm tall incl. actuator; any height works if you change `sw_h`)
- 4 × M2.5 × 6 self-tapping screws (board → bezel)
- 3 × M3 × 16 pan-head self-tapping screws (back half → front half; the head must fit through a 7 mm hole)
- Hot glue (speaker into its cradle, switch into its pocket, bezel into the front half)

## 1. Check the numbers, then print the fit test

The board numbers in the `.scad` come from LCDWIKI's ES3C28P outline drawing, so most of them should already fit.
These ones are estimates. Check them with calipers before you print the full body:

- `mic_u` and `mic_v`: position of the mic port (or set `use_mic_hole = false`)
- `usb_v`: height of the USB-C centre above the PCB's bottom edge
- `plug_top_u` and `plug_bottom_u`: where the 1.25 mm sockets are along the long edges
- `spk_w`, `spk_h` and `spk_t`: speaker size

After changing anything, set `part = "check"` and render (F6). An empty result means nothing collides.

Then print `fit_test.stl`. It's the back 6 mm of the bezel, so it only takes a few minutes.
Lay the board on it and check that the glass drops into the pocket, the screen lines up with the window and the 4 screw holes line up.

## 2. Print

| Part | Orientation | Notes |
|---|---|---|
| `body` | As exported (seam face down) | Shell colour (orange in the preview). No supports. 0.2 mm layers, 3 walls |
| `bezel` | As exported (flat back down) | **Black.** No supports |
| `lid` | As exported (flat back face down) | Shell colour. No supports |
| `button` | As exported (flat top on the bed) | One piece with three snap hooks. Print it in a contrasting colour, for example black like the bezel |

PLA or PETG both work. If you use PETG, a textured PEI sheet gives the front a nice finish.

## 3. Assemble

1. Lay the **board** on the back of the **bezel**, glass down into the pocket, with **USB-C on the left and the MIC end on the right** as seen from the front. Screw it on with 4 × M2.5 screws. Don't overtighten.
2. Slide the bezel and board into the front half from the back until the bezel sits in the bite, with the USB-C port lined up with its slot. Glue the bezel in a few spots.
3. Glue the **tactile switch** into the pocket on the tower in the back half, actuator facing the top hole. Solder 2 wires to it, one to each side of the switch.
4. Connect the switch to the **UART header**: one leg to **RXD** (GPIO44), the diagonally opposite leg to **GND**. The serial monitor runs over USB, so these pins are free. To use the IO header instead (IO21 and IO14), change `PIN_BTN` and `PIN_BTN_GND` in `config.h`.
5. Plug the **speaker** into the SPEAKER connector, then glue it face-down into the cradle on the back half.
6. Push the **button** into the top hole of the back half from the outside until its three hooks click in behind the shell. To take it out again, squeeze the hooks together from the inside.
7. Push the two halves together (the ring on the back half locates them) and drive the 3 × M3 screws in through the holes in the back half. The tower holds the switch under the button stem.

## 4. Firmware

1. Install the Arduino IDE (or `arduino-cli`) and the **esp32 by Espressif** board package (version 3.x or newer).
2. In Library Manager, install **LovyanGFX**.
3. The timezone in `config.h` is already set to Stockholm. Wi-Fi is set up later from your phone (see *How to use it*), so nothing else needs editing.
4. Choose these board settings: **ESP32S3 Dev Module**, *USB CDC On Boot: Enabled*, *PSRAM: OPI PSRAM*, *Flash Size: 16MB*. The `partitions.csv` in the sketch folder gives the app 14 MB, so many characters fit.
5. Upload. If it won't upload, hold **BOOT**, tap **RESET**, then let go of BOOT.

With `arduino-cli`, the same settings are `-b esp32:esp32:esp32s3:CDCOnBoot=cdc,PSRAM=opi,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB --build-property upload.maximum_size=14680064`.

If the picture looks wrong, change a setting in `config.h`:

- Picture is upside down: change `LCD_ROTATION` from 3 to 1.
- Colours look like a photo negative: toggle `LCD_INVERT`.
- Red and blue are swapped: toggle `LCD_BGR`.
- Taps land in the wrong place: open the alarm setup, hold a finger on the red bar at the top for 6 seconds, then tap the four red dots. The result is saved.

If the Serial Monitor shows "Audio NOT found", compare the codec start-up in `es8311Init()` with the audio demo in LCDWIKI's download pack for this board.

## Clock themes

Tap the clock, then **MORE**, to pick one of ten themes:

- **Midnight:** huge angular digits on black, the character in the middle and a red alarm bar.
- **Pixel jump:** a retro look in the style of the [AnimatedPixelClock](https://github.com/Keralots/AnimatedPixelClock) project. Blocky dot-matrix digits, and when the time changes the character runs under each changed digit and jumps up to bump it.
- **Words:** the time written out, the way a child learns to say it: "TEN / twenty-three / in the morning". Inspired by the time-in-words clockface of the [Clockwise](https://github.com/jnthas/clockwise) project.
- **World:** a map of the world with the night side shaded and the sun where it is overhead, updated every minute. Your town (the weather place) is the red dot; Cairo, New York and Tokyo show their time underneath. The map is made from [Natural Earth](https://www.naturalearthdata.com) (public domain) by `firmware/tools/make_world_map.py`.
- **Block jump:** the hours and minutes on two blocks above a grassy ground. When a number changes, your character runs under that block, jumps and bumps it. The layout follows the [Clockwise](https://github.com/jnthas/cw-cf-0x01) jumping clockface; the drawing is this clock's own, and the character is whichever one you have loaded.

The next five follow the look of the [Number Animations](https://www.aicssanimations.com/directory/Number-Animations) demos on aicssanimations.com, drawn from scratch for this screen:

- **Odometer:** hours, minutes and seconds on mechanical drums that roll upwards; the last seconds drum is blue.
- **Pomodoro:** a focus timer. Tap **START FOCUS** for 25 minutes of focus, then a 5-minute break (15 minutes after four sessions), with a chime at each change. The digits roll up as they count; the dots at the top show the four sessions. Tap **STOP** to stop. While no timer runs, it shows the clock.
- **Launch:** the clock, and a countdown to the next alarm (or the end of a snooze) in DAYS / HRS / MIN / SEC boxes, where new numbers drop in. A rocket crosses the last 12 hours.
- **Flip clock:** flip cards for the hours and minutes, and small ones for the seconds. The top half falls over the hinge, then the new bottom half lands.
- **Nixie:** four glowing orange tubes in a wooden case, with a slight flicker. When the minute changes, the tubes run through their numbers and land left to right.

The night clock is always black and dim.

## Add your own characters

The clock can show pictures or animated GIFs of your choice: the chosen one stands on the clock screen and jumps on the ringing screen. Tap the character on the clock to switch to the next one; after the last one comes the sun and moon. The choice is saved. With more than one character they also take turns every 10 minutes (`CHAR_ROTATE_MIN` in `config.h`, 0 = never).

1. Save one or more GIFs or PNGs in `firmware/character/`. A transparent background is kept. A solid background, such as black, is cut away, together with a dark floor or shadow.
2. Run `python firmware/tools/make_character.py` (needs the Pillow package). It writes `firmware/alarm_clock/character.h`.
3. Upload the firmware again.

Animations longer than 48 frames are thinned out, and more if everything together would not fit in 11 MB. `firmware/tools/character_preview.png` shows what each one turned into. To remove all characters, delete `character.h` and upload again.

## How to use it

| Where | Action | What happens |
|---|---|---|
| Clock | Tap the screen | Open alarm setup. Hold an arrow to change the number quickly |
| Alarm setup | Tap a weekday | Switch the alarm on or off for that day. Monday to Friday are on at the start |
| Alarm setup | Tap CLOCK | Set the time of day and today's weekday by hand |
| Alarm setup | Tap MORE | Theme, alarm sound (it plays once when you pick it), assistant voice volume, alarm volume, whether Clocky listens by itself after answering, the power saver, and how soon the screen dims when nobody touches it (Never, 1, 2, 5, 10 or 30 minutes; the first tap on a dimmed clock only wakes it), each with left and right arrows |
| Alarm setup | Tap WI-FI, then SET UP | The clock opens its own Wi-Fi network and shows its name and password. Join it with your phone, open the page it shows, pick your home Wi-Fi and type its password |
| Alarm setup | Tap WI-FI, then SETTINGS PAGE | The clock shows a web address and a PIN. Open the address on a phone or PC on the same Wi-Fi to set the voice assistant's Azure details, and the few things that need a keyboard: the assistant's name and voices, the wake-up words and the weather place |
| Clock | Hold a finger on the screen, ask a question, let go | A robot face listens, thinks and speaks the answer. A tap stops it talking; holding the screen stops it and listens to a new question. Needs Wi-Fi and the Azure details on the settings page |
| Clock | Hold the top button, ask a question, let go | Clocky answers, the same as holding the screen. Only when Clocky is set up |
| Clock (dimmed or at night) | Tap the screen or press the top button | Wake the screen; this press does nothing else. Holding the button still talks to Clocky |
| Clock (snoozing) | Press the top button | Cancel the snooze |
| Ringing | Tap SNOOZE | Snooze for 5 min |
| Ringing | Press the top button, tap STOP, or tap anywhere else on the screen | Stop the alarm |

- The alarm starts quiet and gets louder over 30 seconds. The RGB LED pulses while it rings.
- The alarm sound is chosen on the clock (tap it, then MORE): four tunes (Sunrise, Bells, Bounce, Gentle), or the assistant's voice saying your wake-up words every 15 seconds with the Sunrise tune in between. The voice needs Wi-Fi.
- A Saturday or Sunday you switch on rings once, then switches itself off again, so weekends stay quiet unless you ask.
- The chip at the bottom of the clock shows the day and time of the next alarm.
- Your alarm time and days are saved to flash, so they survive a power cut.
- With Wi-Fi, the clock fetches today's weather once a day from open-meteo.com: an icon and the low / high temperature in the top-left corner, and a "what to wear" line on the ringing screen. Set your town on the settings page.
- After a start, a welcome screen shows while the clock joins Wi-Fi and fetches the time (a few seconds, 25 at most). A tap skips it.
- Clocky remembers the last six turns for five minutes, so it can play talking games: ask it for a riddle, a guessing game or a quiz, then just answer: after Clocky has spoken it listens by itself for up to 7 seconds (a tap cancels). Say goodbye or good night and Clocky says bye and goes back to the clock. Switch the listening off under MORE > Listen, and then you hold the screen for every answer.
- The board has no clock battery. With Wi-Fi set up, the clock fetches the time and date at every start; without it you set them by hand after every restart.
- From 22:00 to 07:00 the screen dims and shows only the time and the alarm time on black. A tap brings the full clock back for 10 seconds.

## Family schedule (optional)

Clocky can answer "What do I have tomorrow?", "Any exams this week?" or "What homework is left?" from a schedule kept on another computer on your home network, such as a Raspberry Pi. That computer serves:

- `GET /clocky/schedule?day=<today|tomorrow|monday..sunday|YYYY-MM-DD>&child=<name, optional>`: one day as short plain text: school hours, lessons, exams that day, homework due that day, sport
- `GET /clocky/upcoming?days=<1-14>&child=<name, optional>`: exams and unfinished homework in the coming days
- `GET /clocky/kids`: the children's names

All require the header `X-Clocky-Token`. Enter the address (e.g. `http://pi.local:8080`) and the token on the clock's settings page.

Clocky only asks for the schedule when a child asks about school, lessons, exams, homework, sport or plans: the chat model gets the `get_schedule` and `get_upcoming` tools and calls them when it needs them. The names and the schedule are not sent to Azure otherwise. If speech-to-text misspells a name (Sarah for Sara), the clock retries with the closest known name. If that computer is off, Clocky says it can't check right now.

Over USB serial, `sched tomorrow Sara` and `upcoming 7 Omar` fetch what the tools would get.

## Home music (optional)

With the same address and token, the clock also plays the family's songs from that computer. Ask Clocky for a singer or a song ("play Tyla") or for "the family's songs": the clock asks `GET /clocky/music/search?q=<words>` first, then `/clocky/yt/search` (YouTube), then Radio Browser, and plays what it finds one song after another through `/clocky/music/stream?id=` or `/clocky/yt/stream?id=` (MP3, mono 16 kHz). `<` and `>` step through the songs, and the music bar shows the title. Every request carries `X-Clocky-Mode: kid`, so that computer applies its rules for children (YouTube only after its suitability check). Clocky itself turns down songs that are not suitable for the ages on the settings page.

Over USB serial, `music tyla` and `music home` test it.

## Wake word (optional)

Say a wake word instead of holding the screen: "Hey Buddy, play some music". The clock listens for it itself (Espressif's ESP-SR WakeNet, nothing leaves the clock until the word is heard), beeps, and Clocky listens hands-free for the question. The free words are **Sophia**, **Hey Buddy** and **Hey Nova**; a word of your own ("Hi Clocky") would have to be trained by Espressif.

1. Run `python firmware/tools/make_wake_models.py`. It downloads Espressif's esp-sr models once (about 190 MB) and writes `firmware/tools/srmodels.bin`.
2. Flash it to the `model` partition from `partitions.csv`: `python -m esptool --chip esp32s3 -p COM5 write-flash 0xE20000 firmware/tools/srmodels.bin` (your port). The partition table must be the one in this folder; an upload from the Arduino IDE or `arduino-cli` writes it.
3. Restart the clock, tap it, then **MORE**: a new last row, **Wake word**, picks Off, Sophia, Hey Buddy or Hey Nova. Without the models the row is not there.

While a word is chosen the processor stays at full speed (the power saver's 80 MHz is too slow to listen), and the clock does not listen while Clocky talks or the alarm rings. Over loud music the speaker drowns the word; the music bar or the top button work then. Over USB serial, `ww` shows the word and how often it was heard, `ww 2` chooses one.

## The alarm

The tunes (Sunrise, Bells, Bounce, Gentle) play on soft bells, start quietly and get louder over 30 seconds. With **Clocky's voice** as the alarm sound, Clocky says something new every 15 seconds or so between the tunes: first a cheerful good morning with the day and the weather, then playful nudges, then more insistent ones. The wake-up words on the settings page are worked into what it says. If nobody stops the alarm within 10 minutes (`RING_TIMEOUT_MIN`), it snoozes for 5 minutes and rings again, up to three times.

## Music and bedtime stories

Tap the clock, then **MUSIC**, or just ask Clocky ("play rain sounds for 20 minutes", "play some relaxing music", "stop the music").

- **Radio:** internet radio, by default [SomaFM Drone Zone](https://somafm.com/dronezone/) (free, no ads). The `<` and `>` buttons under the sounds step through the stations in `firmware/alarm_clock/stations.h` (ambient, chill, jazz, classical, kids, lullabies, Quran, Arabic, folk and more; edit the list freely, MP3 streams only), or ask Clocky ("play jazz", "play some classical music", "next station"). Ask for something that is not in the list ("play reggae", "play bossa nova") and the clock searches [Radio Browser](https://www.radio-browser.info/) for a free MP3 station of that genre or name (needs Wi-Fi; if nothing is found, the usual station plays). The station from the settings page (any MP3 stream) stays the starting one. If there is no Wi-Fi or the station does not answer, the clock plays the ocean instead.
- **Card:** plays the `.mp3` files in the `/music` folder of a TF card in the slot on the back of the board (FAT32; LCDWIKI ES3C28P pins CLK 38, CMD 40, D0 39, 1-bit mode). `<` and `>` are previous and next track, `MIX` shuffles. Without a card it looks for `/music` in the flash's FAT partition (Arduino partition scheme "16M Flash (3MB APP/9.9MB FATFS)"). With no card and no files the clock plays the ocean instead. Ask Clocky for "play my music files" or "shuffle my music".
- **Lullaby:** a music box playing Brahms' Lullaby and Twinkle, Twinkle, Little Star, with slow quiet notes in between.
- **Rain, Ocean, Noise:** made on the clock itself, so they work without Wi-Fi.
- **Stop after** 15, 30, 45, 60 or 90 minutes; the last minute fades out. A short press on the top button stops the music, and so does the alarm. While Clocky listens or talks, the music waits.
- **PAUSE / PLAY** holds the music where it is (the sleep timer waits too); the radio picks up again after a pause. **-** and **+** change the volume in steps of 10 %; it is the same volume as Clocky's voice (MORE > Voice). Over USB serial: `music pause`, `music resume`, `music vol 70`.
- While music plays, a **music bar** sits at the bottom of the clock (at the top on Pomodoro and Flip clock): what plays (tap it for the MUSIC screen), **-** / **+**, pause / play and stop. The dark night clock leaves it out; a tap brings it back with the full clock.

Ask Clocky for a **bedtime story** and it makes one up and reads it slowly, then stays quiet. Put the listeners' ages on the settings page ("Ages of the children who listen") so the stories suit them; without it they are written for about 10 to 14.

The radio uses the [libhelix](https://github.com/pschatzmann/arduino-libhelix) MP3 decoder: `arduino-cli lib install --git-url https://github.com/pschatzmann/arduino-libhelix.git` (with `ARDUINO_LIBRARY_ENABLE_UNSAFE_INSTALL=true`). Over USB serial, `music rain 20` / `music stop` test it.

## Timers and reminders

Ask Clocky: "set a timer for 10 minutes", "remind me in 20 minutes to take the pizza out", "remind me at 19:30 to pack my bag", "how long is left on my timer?", "cancel my timers". When one is due the clock chimes, shows it in big letters and Clocky says it out loud; the chime repeats every 20 seconds until you tap the screen or press the top button (or after two minutes). Up to six can be set, and they survive a restart. The alarm still wins if both are due at once. Over USB serial, `timer 0.5 test` sets a 30-second timer and `timer` lists them.

## Power saver

The clock always saves what it can without you noticing: it redraws only when something on the screen moves, and the processor slows down (80 MHz) between frames while the clock face is idle.

**MORE > Power: Saver** saves more, at a small cost:

- The screen is dimmer by day (`BRIGHT_SAVE` in `config.h`).
- At night the screen is off. Tap it or press the top button to see the time for 10 seconds. The alarm still rings and lights the screen.
- Wi-Fi is on only while something needs it: Clocky, the weather once a day (which also sets the clock), and the WI-FI screen. Clocky starts connecting as soon as you start talking, so the wait is short, but the first answer can take a few seconds longer.

## Ideas for later

- Read the battery voltage on IO9 and add a 1000 mAh LiPo on the BAT connector for backup power.
- Play your own WAV files from the microSD card.
- Snooze by clapping, using the onboard mic.
- Add a sunrise colour ramp on the LED.
