# Deck and PC app: the serial protocol

The deck shows up on the PC as a USB serial port (next to its keyboard). The deck also prints
debug lines on it, so both sides only act on lines with their own first character:

- PC to deck: lines starting with `@`
- Deck to PC: lines starting with `!`

Every line is UTF-8 text ending in `\n`, at most 1000 bytes. Fields are separated by spaces;
`key=value` fields may come in any order and unknown ones are ignored, so either side can add
fields without breaking the other. Text that may hold spaces (names, titles) goes last, after
a `|`.

The deck counts the PC app as connected while any `@` line arrived in the last 4 seconds. The
app sends stats every second, which keeps the link up.

A line break inside a text field would end the line early, so the app takes them out. The deck ignores
anything outside an `@` line, except single-letter test commands after `@test 1` (they switch off
again after 10 minutes, or with `@test 0`).

`!timer focus|break start|pause | <what did it>`: a Pomodoro phase started or paused, for the app's log.

## Phase 1: hello and stats

| Line | Direction | Meaning |
|---|---|---|
| `@hi 1` | PC to deck | Hello, protocol version 1. Sent on connect and every 10 s. |
| `!deck 1 fw=<build> batt=<0-100, or -1 on USB only>` | deck to PC | Answer to `@hi`. |
| `@s cpu=38 cput=62 cpumhz=4200 gpu=72 gput=81 gpumhz=1890 gpuw=168 ram=58 ramu=18.6 ramt=32 down=12.0 up=1.0 vramu=1.9 vramt=12` | PC to deck | Stats, every second. Percentages are 0-100, temperatures in Celsius, network in MB/s, RAM and VRAM in GB. A value the PC can't read is `-`. |
| `@n \| <cpu> \| <gpu> \| <cpu short> \| <gpu short> \| <ram type> \| <ram MT/s>` | PC to deck | The chips' names, full and shortened ("Ryzen 7 7700", "RTX 3060"), then the RAM's type and speed ("DDR5", "4800"; empty if unknown). On connect and every 10 s. |
| `!batt 78` | deck to PC | Battery, every 10 s while connected. |

## Phase 2: now playing

| Line | Direction | Meaning |
|---|---|---|
| `@m state=play pos=102 dur=238 cover=<id> \| <app> \| <title> \| <artist> \| <album>` | PC to deck | The track, every second. `state` is `play` or `pause`; `@m state=none` when nothing is playing. `cover=0`: no cover. |
| `@cv id=<id> w=120 h=120 n=<chunks>` | PC to deck | A cover follows: 120 x 120 RGB565, little-endian, row by row. |
| `@cd <i> <base64>` | PC to deck | Chunk `i` (from 0): 900 base64 characters (675 bytes), the last one shorter. The PC sends one every 15 ms. |
| `@ce id=<id>` | PC to deck | The cover is complete. The deck shows it only if every chunk arrived. |
| `!coverneed <id>` | deck to PC | A cover went missing or broke: send it again. |

## Phase 3: sounds

| Line | Direction | Meaning |
|---|---|---|
| `@snd d=3.0,2.1,0,... \| Airhorn \| Laugh \| ...` | PC to deck | The 12 sounds' lengths in seconds (`0` = no file yet) and names. On connect and when the sounds folder changes. |
| `!sound <i>` | deck to PC | Sound `i` (0-11) was pressed: play it. A new sound stops the last one. |
| `@sndplay <i> dur=<s>` | PC to deck | Playing, for this long. `err=nofile` when the sound has no file. |
| `!soundstop` | deck to PC | Stop the sound playing. |
| `@snd d=... p=<id>,<id>,... \| ...` | PC to deck | `p=`: each sound's picture id (`0` = none). The deck drops removed ones and asks for missing ones. |
| `!sndpicneed <i> <id>` | deck to PC | Send sound i's picture (USB only). |
| `@spv i=<i> id=<id> n=<chunks>`, `@spd <k> <base64>`, `@spe i=<i> id=<id>` | PC to deck | The picture: 110 x 90 RGB565 little-endian, 900 base64 characters per chunk. Saved as /sp<i>.bin. |

## Phase 4: knobs

| Line | Direction | Meaning |
|---|---|---|
| `@knobs t=pc,scroll,zoom p=pc,middle,zoomreset \| PC volume \| Scroll \| Zoom` | PC to deck | Knobs 1-3: what turning (`vol`, `scroll`, `zoom`, `tracks`, `pc`) and pressing (`mute`, `middle`, `zoomreset`, `play`, `none`, `pc`) do, and their names. The deck does everything except `pc` itself, as keyboard and mouse input, so those work without the app. When the app isn't connected the knobs go back to volume, scroll and zoom. |
| `!knob <k> <delta>` | deck to PC | A `pc` knob (0-2) turned by `delta` clicks. |
| `!knobpress <k>` | deck to PC | A `pc` knob was pressed (mute). |
| `@lvl <k> <pct> mute=0\|1 \| <name>` | PC to deck | The level after a turn or press, for the deck's readout. `pct` is `-1` when there's nothing to control; the name then says why ("Discord isn't playing sound"). |

## Phase 5: keys per app

| Line | Direction | Meaning |
|---|---|---|
| `@kp \| <name>` | PC to deck | A key set for the app in front starts; `@kp \|` alone means the usual keys. The deck forgets the previous set. |
| `@kk <key> kind=<k> mods=<m> code=<c> icon=<name> \| <label> \| <text>` | PC to deck | One key of the set (0-13), the same fields as a saved key (`KeyCfg`). Keys the set doesn't send keep their saved action. |
| `@ke` | PC to deck | The set is complete: the deck shows its name in the status bar and a "Keys switched" note. |

The deck sends the keys itself, as before; when the app goes, it drops the set.

## Phase 6: the settings window

| Line | Direction | Meaning |
|---|---|---|
| `@mopt sounds=1 lock=1` | PC to deck | Where the music shows: on the Sounds page, and as a line on the lock screen. On connect and when changed in the window. |
| `@keysget` | PC to deck | Send the saved keys, for the window's key editor. Once per connection. |
| `!key <i> kind=<k> mods=<m> code=<c> icon=<name> \| <label> \| <text>` | deck to PC | One saved key (0-13), the same fields as `@kk`. |
| `@load` | PC to deck | How the deck is doing, for the window's "Inside the deck" card. Every 2 s, only while the Deck page is open. |
| `!load ifree=<b> itotal=<b> imin=<b> iblk=<b> pfree=<b> ptotal=<b> pmin=<b> busy=<%> worst=<ms> up=<s> \| <page>` | deck to PC | Internal RAM free, total, lowest since start and biggest block; PSRAM free, total and lowest (bytes); how busy the UI core's main loop was since the last ask, and its longest pass; seconds since start; the page shown. |

The stats line `@s` also carries `cpuw=<W>` (CPU package power, from the admin helper) and `hc=<a,b,...> hg=<a,b,...>`: the CPU and GPU load for each second since the last line, oldest first. The deck adds one graph point per value.

While a game is drawing (PresentMon, run by the admin helper), `@s` also carries `fps=<n> ft=<ms> low=<n> avg=<n> hz=<n> hf=<a,b,...>` (frame rate, frame time, 1% low over the last 1024 frames, 1 minute average, the screen's refresh rate, one frame rate per second for the graph) and ends with `| <game name>`. Without a game it carries `fps=- hz=<n>` (the main screen's refresh rate), and Monitor's frame-rate card says "No game running".

## From anywhere (the internet relay)

The same lines travel through an MQTT relay when the deck isn't on USB: topics `sdv2/<id>/d2p`
(deck to PC) and `sdv2/<id>/p2d` (PC to deck). Each message is AES-256-GCM: a 12-byte nonce, then
the ciphertext and tag of an 8-byte big-endian millisecond timestamp followed by the line. The
direction (`d2p` / `p2d`) is the associated data. The receiver drops anything not newer than the
last message it accepted, or more than a minute off its clock. See `remote.py` and `firmware/src/net/remote.cpp`.

| Line | Direction | Meaning |
|---|---|---|
| `@remote on=1 port=<n> id=<16 hex> key=<64 hex> host=<b64> user=<b64> pass=<b64>` | PC to deck | The relay details and the key. Accepted over USB only, never through the relay. `@remote on=0` turns it off. |
| `@ping <ms>` / `!pong <ms>` | both | Round trip through the relay, every 15 s; the PC then sends `@rtt <ms>` for the deck's screen. |
| `!rkey kind=<k> mods=<m> code=<c> \| <text>` | deck to PC | Away from the PC: a key the deck would have typed (shortcut, media, text); the PC app presses it. |
| `!rknob fn=volume\|scroll\|zoom\|tracks d=<n>` | deck to PC | Away from the PC: a knob's own action. |
| `!rknobpress fn=mute\|middle\|zoomreset\|play` | deck to PC | Away from the PC: a knob press. |

Album covers are sent over USB only.

## Music buttons, notifications, mic

| Line | Direction | Meaning |
|---|---|---|
| `!media play\|next\|prev` | deck to PC | The deck's music buttons (Sounds card, lock screen song line). The PC app acts on the session the deck shows. Without the PC app the deck sends media keys. |
| `@note kind=app\|dl \| <app> \| <title> \| <body>` | PC to deck | A notification card for 6 s (another app's, or a finished download). Calendar reminders are the deck's own. |
| `@notecount <n>` | PC to deck | Notifications held while a game is in front; the deck shows a bell with the count. |
| `@nopt on=0\|1 cal=<min> night=0\|1` | PC to deck | Notifications on, calendar reminder minutes (0 off), quiet during night sleep. Kept in the deck's flash. |

The stats line `@s` also carries `mic=0|1`: the PC's default microphone is muted (1). Without a microphone it's left out.

## App switches and scheduled keys

| Line | Direction | Meaning |
|---|---|---|
| `@front \| <app>` | PC to deck | The app in front changed (after 0.6 s there; the taskbar, Start and Alt+Tab are skipped). The deck shows "Switched to <app>" for 1.5 s. Not sent when the app's own key set went out (the deck shows "Keys switched"), with notifications off, or while a game is in front and quiet is on. |
| `@sk <i> on=0\|1 h=<0-23> m=<0-59> days=<bits> cd=0\|1 kind=<k> mods=<m> code=<c> key=<-1\|0-13> \| <name> \| <text>` | PC to deck | One scheduled key (0-7). days: bit 0 Monday to bit 6 Sunday. cd: a 5 s countdown with Cancel first. key: one of the deck's keys, else kind/mods/code/text as a saved key. |
| `@ske <n>` | PC to deck | The list is complete: the deck keeps these n in flash and runs them on its own clock. |
| `@skget` | PC to deck | Asks for the list (once per connection). |
| `!sk ...` / `!ske <n>` | deck to PC | The deck's list, the same fields; also sent when one is turned on or off on the deck. |
| `@sktry ...` | PC to deck | "Try now": press it at once (the same fields as `@sk`). |
| `!skrun <i> ran\|missed` | deck to PC | A scheduled key's time came; missed: nothing was connected to receive keys. |

## Reminders

| Line | Direction | Meaning |
|---|---|---|
| `@rm <i> on=0\|1 ic=<0-5> daily=0\|1 days=<bits> every=<min> from=<min> to=<min> \| <name> \| <note>` | PC to deck | One reminder (0-7). ic: stretch, move, water, eyes, workout, bell. from and to: minutes of the day. daily 0: every `every` minutes (5-720) between from and to; daily 1: once a day at from. days: bit 0 Monday to bit 6 Sunday. Name up to 23 bytes, note up to 100. |
| `@rme <n>` | PC to deck | The list is complete: the deck keeps these n in flash, runs them on its own clock and answers with its list. |
| `@rmget` | PC to deck | Asks for the list (once per connection). |
| `!rm ... next=<seconds since 1970, 0 none> done=<today> \| <name> \| <note>` / `!rme <n> paused=0\|1` | deck to PC | The deck's list; also sent when one is answered or changed on the deck. |
| `@rmpause 0\|1` | PC to deck | Pause them all until tomorrow, or turn them back on. |
| `@rmtry ...` | PC to deck | "Try it": show this one's card now (the same fields as `@rm`). Nothing is saved. |

The next one counts from the answer (Done or Skip), or from when the card came if nobody answered within 2 minutes (it's then kept in the notifications). In 10 min brings the same one back. During a game it's a small card. Nothing shows during the deck's night sleep.

## Knob on recent apps

A knob set to "Recent apps' volume" turns the app in front if it's playing sound, else the app
playing in the background, else the app in front, else the one heard last. The press steps to the
next of up to 3 recent apps (the pick holds for 20 s after the knob was last used), unless the
press is set to Mute, Play / pause or Nothing. The deck reports turns and presses as for any PC knob.

"Background app's volume" works the same way but never turns the app in front: it turns the app
heard most recently behind it (why: "Playing behind Chrome"), and the press steps through those.

| Line | Direction | Meaning |
|---|---|---|
| `@lvl <k> <pct> mute=0\|1 n=<apps> i=<which> \| <app> \| <why>` | PC to deck | As `@lvl`, plus how many recent apps (dots), which one this is, and why it was picked ("Playing in the background (Chrome is silent)"). `pct` -1: nothing to turn; `<app>` says why. |

## Deck keys (the deck's own 14 keys, from the PC app)

| Line | Direction | Meaning |
|---|---|---|
| `@keyset <i> kind=<k> mods=<m> code=<c> icon=<name> \| <label> \| <text>` | PC to deck | Save key i (0-13) on the deck, as the phone page does. The deck answers with that key's `!key` line. |
| `@keytry kind=<k> mods=<m> code=<c> \| <label> \| <text>` | PC to deck | Press that action once, to try it. Nothing is saved. |
| `@keyreset` | PC to deck | All 14 keys back to the original layout; the deck then sends all 14 `!key` lines. |

## Key icons

Built-in icons are named (`Copy`, ..., `Unlock`, `Padlock`, `Faster`, `Slower`). Icons uploaded
from the PC app are named `u<slot>` (0-23) in `icon=` fields; the deck keeps them in flash
(LittleFS on the `spiffs` partition), as 24x24 alpha masks it tints with the theme.

| Line | Direction | Meaning |
|---|---|---|
| `@iconput <slot> <base64 of 576 bytes> \| <name>` | PC to deck | Keep this icon in that slot. The deck answers `!iconok <slot> 1` (or `0`). |
| `@icondel <slot>` | PC to deck | Remove it (keys using it show no icon). |
| `@iconsget` | PC to deck | The uploaded icons: `!icon <slot> \| <name>` each, then `!iconsend`. |

Key kind 4 (`KK_SOUND`) plays soundboard sound `code` (0-11): the deck sends `!sound <code>` as its Sounds page does, so it needs the PC app.

| `@pcinfo ver=<version>` | PC to deck | The PC app's version, once per connection, for the deck's About screen. |

The deck keeps the latest 20 notification cards (PC notifications, downloads, calendar reminders, scheduled keys) in flash (`/notes.bin`) for its notification hub.
`!notes kept=<n> new=<n>` says how many there are: the answer to `@notesget`, and sent when it changes. `@notesclear` clears them all.

## Deck layout

What's where on the deck's pages. Home, Monitor, Sounds and Timer are a grid of 6 columns and 4
rows; a block is `name:column,row,width,height`, blocks are separated by `;`, and `-` is an empty
page. The block names and the sizes each one has are in `layout.py` and `firmware/src/ui/layout.cpp` (the
two lists must match). Settings is a list of row names; rows left out follow in their usual order.

| Line | Direction | Meaning |
|---|---|---|
| `@layget` | PC to deck | Send the layouts. Once per connection. |
| `!lay <page> <blocks>` | deck to PC | A page as the deck has it: `home`, `monitor`, `sounds`, `timer`, `settings`. Five lines after `@layget`, one after a save. |
| `@lay home clock:0,0,4,2;weather:4,0,2,2` | PC to deck | Keep this layout in flash and show it. |
| `@lay settings theme,wifi,about` | PC to deck | The Settings rows' order. |
| `!layerr <page>` | deck to PC | Not a layout the deck can show (unknown block, wrong size, overlap, a block twice), or it couldn't be saved; the old one stays. |

## Wallpapers (Frosted glass theme)

The five built-in pictures are in the firmware (`soft`, `mountains`, `waves`, `lights`, `folds`); up to six of the
user's own (`own0` to `own5`) are in the deck's flash storage. The PC keeps small copies of the ones it sent
(`wallpapers/<picture id>.jpg` next to its settings).

| Line | Direction | Meaning |
|---|---|---|
| `@wpget` | PC to deck | Send the wallpapers. Once per connection, and after a change. |
| `!wpinfo glass=<0/1> cur=<id> op=<0-100> fog=<0-100> \| <theme>` | deck to PC | The wallpaper in use, whether the theme is Frosted glass, the cards' opacity and fog, and the theme's name. Also when one of them changes on the deck. |
| `!wp <slot> <picture id> \| <name>` | deck to PC | One of the user's pictures. After them, `!wpend`. |
| `@wpuse <id>` | PC to deck | Use this wallpaper. |
| `@wpop <0-100>` | PC to deck | Card opacity, in tens: 0 clear, 100 solid. |
| `@wpfog <0-100>` | PC to deck | Fog, in tens: 0 the wallpaper is sharp behind the cards, 100 the most blurred. |
| `@wpglass` | PC to deck | Switch to the Frosted glass theme. |
| `@wpdel <slot>` | PC to deck | Remove the user's picture. The deck answers as for `@wpget`. |
| `@wpv slot=<0-5> id=<picture id> n=456 \| <name>` | PC to deck | A picture follows: 480x320 RGB565, little-endian, USB only. |
| `@wpd <i> <base64>` | PC to deck | Piece i: 675 bytes, one line every 15 ms. |
| `@wpe id=<picture id>` | PC to deck | That was all of it. |
| `!wpmiss <picture id> <i,i,...>` | deck to PC | Pieces that got lost (the first ones); send them and `@wpe` again. |
| `!wpok <slot> <1/0>` | deck to PC | Saved in flash, or not. |
