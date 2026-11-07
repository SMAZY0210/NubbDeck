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

## Phase 1: hello and stats

| Line | Direction | Meaning |
|---|---|---|
| `@hi 1` | PC to deck | Hello, protocol version 1. Sent on connect and every 10 s. |
| `!deck 1 fw=<build> batt=<0-100, or -1 on USB only>` | deck to PC | Answer to `@hi`. |
| `@s cpu=38 cput=62 cpumhz=4200 gpu=72 gput=81 gpumhz=1890 gpuw=168 ram=58 ramu=18.6 ramt=32 down=12.0 up=1.0 vramu=1.9 vramt=12` | PC to deck | Stats, every second. Percentages are 0-100, temperatures in Celsius, network in MB/s, RAM and VRAM in GB. A value the PC can't read is `-`. |
| `@n \| <cpu> \| <gpu> \| <cpu short> \| <gpu short>` | PC to deck | The chips' names, full and shortened ("Ryzen 7 7700", "RTX 3060"). On connect and every 10 s. |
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
