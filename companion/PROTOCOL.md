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
| `@s cpu=38 cput=62 cpumhz=4200 gpu=72 gput=81 gpumhz=1890 gpuw=168 ram=58 ramu=18.6 ramt=32 down=12.0 up=1.0 \| NVIDIA GeForce RTX 3060` | PC to deck | Stats. Percentages are 0-100, temperatures in Celsius, network in MB/s, RAM in GB. A value the PC can't read is `-`. The GPU's name follows the `\|`. |
| `!batt 78` | deck to PC | Battery, every 10 s while connected. |
