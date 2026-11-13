# Testing to-do

Things built but not yet checked on the real hardware, newest first. Tick them off as they pass;
note anything odd next to the item.

## From anywhere (internet relay)

Set-up (PC app, Options → Use the deck from anywhere):

- [ ] Make a free HiveMQ Cloud Serverless cluster and a username and password under Access Management
- [ ] Type address, port 8883, username and password in the PC app; Save
- [ ] Test the relay says "Relay answered"; a wrong password says "Relay refused"
- [ ] Deck on USB: Send to the deck; the deck's Settings row reads "On, using the cable"

Away from the PC (deck on a charger or power bank, on Wi-Fi):

- [ ] Within about 10 s the status bar shows a blue globe where "PC" was
- [ ] Settings → From anywhere shows Connected, the relay address and a round-trip time
- [ ] Home and Monitor show live stats from the PC; the game card works while a game runs
- [ ] Keys work on the PC: a shortcut (Copy/Paste), a media key, a text key, a key set for the app in front
- [ ] Knobs: PC volume, app volume, scroll, zoom, tracks, and their presses (mute, play)
- [ ] Sounds play on the PC from the deck
- [ ] Now playing shows the song (no cover over the relay, by design)
- [ ] The PC app's Deck page says "Connected over the internet"; Inside the deck shows numbers
- [ ] Quit the PC app: the globe turns red and the screen says "PC not reached"; restart it: blue again
- [ ] Plug the deck back into the PC: it switches to the cable (globe gone, "PC" back) within a few seconds
- [ ] Turn off in the PC app: the deck stops using the relay
- [ ] New key while the deck is away: the deck can no longer connect; plug in and send: it works again
- [ ] Leave it connected for an hour: still connected, fast mem ('H' over serial) not falling
- [ ] On another network (phone hotspot) to be sure it works from outside the home network

## Game frame rate (PresentMon, through the admin helper)

- [ ] A second game, and one that runs in a borderless window
- [ ] A game on a second monitor shows that monitor's refresh rate
- [ ] Minimised game: the deck goes back to Network, then returns to the game
- [ ] 1% low and frame time look sensible against the game's own counter
- [ ] PresentMon stops when the PC app quits (no PresentMon-2.3.1 left in Task Manager)

## PC app start-up

- [ ] No tray crash over the next days (crash.log in %APPDATA%\StreamdeckV2 stays as it is)

## CPU temperature

- [ ] After a full PC restart, the temperature comes back with no permission prompt
- [ ] "Ask every time instead": Windows asks at each start; "Turn off" removes the task

## Memory and HTTPS

- [ ] Calendar link: events load (HTTPS now uses PSRAM)
- [ ] Bluetooth pairing with a phone or laptop still works (Bluetooth host now in PSRAM)
- [ ] Page switching and the robot face don't feel slower (draw buffers halved)

## Keys over Bluetooth

- [ ] Deck on battery or a charger, paired to the PC over Bluetooth: keys work once each
