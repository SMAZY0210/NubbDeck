# Testing to-do

Things built but not yet checked on the real hardware, newest first. Tick them off as they pass;
note anything odd next to the item.

## New name: NubbDeck

- [x] First start of the new app: settings, sounds, wallpapers and reminders are all there (%APPDATA%\NubbDeck; 31 Dec, the old folder is gone)
- [x] CPU temperature still works, through the old Windows task (31 Dec)
- [ ] Bluetooth devices still connect (they may show the old name until paired again)
- [x] Deck: About page (31 Dec)
- [ ] Deck: http://nubbdeck.local, the NubbDeck-Setup Wi-Fi

## PC app installer (companion/installer.iss, Inno Setup)

- [x] It compiles and installs to the user's own Programs folder (31 Dec)
- [ ] NubbDeck is in the Start menu
- [ ] Opening it again while it's in the tray shows the window (no second copy)
- [ ] Setup and Uninstall ask for the app to be quit when it's running
- [ ] Installing over an older version keeps the settings
- [ ] Uninstall removes the app, its Start with Windows entry and its CPU temperature task

## PC app as an .exe (companion/NubbDeck.spec)

- [x] Starts and connects to the deck (31 Dec)
- [ ] Window and tray icon show
- [ ] Sounds, Spotify info, notifications, knobs and CPU temperature work from the .exe
- [ ] Start with Windows (off, then on, from the .exe) starts the .exe

## App logo

- [ ] The tray, window and taskbar show the logo; grey with closed eyes while the deck is unplugged
- [ ] Options, Look: another logo or colour changes all three at once, and is still there after a restart of the app

## Focus starting by itself

- [ ] A few days of normal use with music: focus doesn't start by itself (if it does, companion.log says what did it: "timer: focus start")
- [ ] The finish card: a tap on its button starts the next one, a tap anywhere else just closes it

## Reminders

- [ ] Add one in the PC app (Notifications, Reminders): it shows in the deck's Settings, Reminders with its next time
- [ ] A real one comes at its time; Done, In 10 min and Skip each do what they say
- [ ] During a game it's the small card, and Knob 4 (or a tap) on Done answers it
- [ ] No answer for 2 minutes: the card goes and it's in the notifications
- [ ] Pause for today: quiet, and they come back the next day with the counts at zero
- [ ] A set-time one (Workout) comes at its time
- [ ] The deck restarts: the list, next times and today's counts are still there
- [ ] Nothing comes during night sleep

## Night screen with more info, and the headset's sounds

Seen on the deck (Dec 20): clock, date, tomorrow's weather, "20 new", closed eyes and "z"s; Knob 4 wakes it to Home.
The sound fix was tried with silent audio on the real headset and cable.

- [ ] Overnight: the line changes to "today" after midnight, and new notifications add to the count
- [ ] With a calendar event coming up: its time and title fit on the line
- [ ] No Wi-Fi: the line says so
- [ ] A key or Knobs 1-3 while asleep: one eye peeks
- [ ] Other themes and fonts: the clock and the robot don't touch at 10:00 to 12:59
- [x] Play a sound: heard in the headset (Dec 20)
- [ ] Move the headset to another USB port: still heard
- [ ] PC app started from F:, also at Windows sign-in, and the CPU temperature still works

## Fog, and clearing notifications

Seen on the deck (Dec 3): Home at opacity 0% and fog 0%; Clear all and clearing one by Knob 4, with made-up notifications.

- [ ] Settings, Fog: the cards change as Knob 4 turns; press keeps it, hold goes back; kept after a restart
- [ ] Opacity 0% and Fog 0%: really clear, text still readable on your wallpaper
- [ ] PC app, Screen, Wallpapers: the Fog slider and the deck follow each other
- [x] Notifications on the deck: turn left from the first to Clear all; it asks once more
- [ ] Clear all and "Press: clear it" by touch
- [x] Open one, press Knob 4: it's cleared and the list shows again; a quick double press only opens it
- [ ] PC app, Notifications: the count follows the deck; Clear all empties the deck's list

## Card opacity and the shorter side menu

The PC app's pages were tried in a browser with made-up data (Dec 3).
Seen on the deck (Dec 3): the Settings row, the list changing the cards, hold going back, Home at 0% and 100%.
USB dropped twice during screenshots ("Port Reset Failed" on a hub port): try a port on the PC itself.

- [ ] Settings, Card opacity: the cards change as Knob 4 turns; press keeps it, hold goes back to the old one
- [ ] 0% and 100%: text is readable on every wallpaper
- [ ] PC app, Screen, Wallpapers: move the slider, the deck follows; change it on the deck, the slider follows
- [x] Restart the deck: the opacity is kept
- [ ] The Card opacity list with the Retro LED font: the page dots don't touch the clock
- [ ] PC app: all six entries and their tabs open the right page; an entry opens the tab you were last on

## Frosted glass, wallpapers and fonts

Seen in screenshots from the deck (Dec 3): Home, Monitor, Settings, the Wallpaper list, the page switcher.
A picture was sent to the deck, used and removed.
The user confirmed that the PC app's Wallpapers page works with the real deck (Dec 3); the single steps below are not confirmed one by one.

- [ ] Lock screen in the daytime (not the robot): the wallpaper shows, the weather sits in a glass pill, the date is easy to read
- [ ] Lock screen with music, with a timer running, and with two clocks
- [ ] Swipe between pages: the old page slides off the new one without stutter
- [ ] Timer, Sounds (music playing, sound pictures, a tile highlighted), notifications, weather forecast, detail views
- [ ] Settings, Font: each font shows as Knob 4 turns; hold goes back to the old one; no long text badly cut off
- [ ] Settings, Wallpaper: the picture changes as Knob 4 turns; hold goes back to the old one
- [ ] PC app, Wallpapers: click a picture, the deck changes; change it on the deck, the page follows
- [ ] PC app: Add a picture and drop a file on the page; framing, Zoom, Darken; about 10 s, then the deck shows it
- [ ] Remove your picture while it's in use: the deck goes back to Soft glow
- [ ] Restart the deck with the PC off: your picture is still there
- [ ] Pop-ups (volume, toasts, alerts) are readable on every wallpaper

## Deck layout (drag and drop)

- [ ] Home, Monitor, Sounds and Timer look right with the original layout (they're all drawn from blocks now)
- [ ] PC app, Deck layout: move, resize, add and remove a block, Save to the deck: the deck changes at once
- [ ] Restart the deck: the layout is still there
- [ ] A tap on a block opens its details, also on another page (CPU on Home, Weather on Monitor)
- [ ] Knob 4: the highlighter goes over the blocks in reading order; on Home it still locks
- [ ] Every block at every size: nothing overlaps or is cut off; also in other themes
- [ ] Sounds without music: the tiles take the song's room
- [ ] Timer page: timer title, buttons and world clocks work; the small timer on Home opens the Timer page
- [ ] Settings tab: drag a row; each row on the deck still opens its own setting
- [ ] Reset this page, then Save: the original page comes back

## Sounds page and sound pictures

- [ ] Sounds: 12 tiles; a tap plays, a tap on the playing one stops it
- [ ] Music playing: song strip on top with buttons; tiles in two rows of six
- [ ] Knob 4: press shows the highlighter, turn moves it, press plays
- [ ] PC app closed: tiles dim, "Sounds play on the PC" card
- [ ] PC app, Sounds: click a picture square (or drop an image), frame it, Save to the deck: the tile shows it within a few seconds
- [ ] Remove picture: the plain tile comes back
- [ ] Restart the deck: pictures are still there

## Monitor, redesigned

- [x] Monitor: round gauges for CPU, GPU and RAM with the name in the gap; no graph
- [x] CPU lines: Clock, Power; GPU lines: Clock, Power, VRAM; temperatures top right
- [x] RAM: "DDR5, 16 GB" under the gauge; Speed 4800 MT/s, In use, Free
- [x] Network and frame rate side by side; no game: "No game running" and "165 Hz screen"
- [ ] A game running: its name, fps, "of 165 Hz", 1% low and frame time on the card
- [ ] Knob 4 highlighter goes CPU, GPU, RAM, Network, Frame rate; a press opens each one's detail (Frame rate: the game view)
- [ ] PC app closed: values show "--", names say "Not connected"
- [ ] Other themes (Flight deck, Retro LED...): nothing overlaps

## Home, notification hub, About

- [x] Home: Notifications card (newest two, "2 new") and Calendar card in place of CPU / GPU / RAM
- [x] Tap the Notifications card, or the bell in the status bar: the hub opens
- [x] Hub: Knob 4 turns through the list, a press (or tap) opens one; it's marked read and the count drops
- [x] Reading one: Knob 4 turns to the next; hold goes back to the list; hold again goes back to Home
- [x] Clear all empties the hub
- [x] Restart the deck: the notifications are still there
- [x] Settings, Notifications opens the hub; Settings, About shows firmware, PC app version, the QR (opens smazy0210.tech)
- [x] Calendar card: next event, "in 28 min", amber when it's under 10 min; with no calendar linked it says how to link one

## Key icons

- [x] Controls overlay (hold Knob 4): SpeedDown, SpeedUP and Unlock show the dial and padlock icons
- [ ] PC app, Deck keys: the icon grid; clicking one and saving changes the deck's tile
- [ ] Upload a PNG with a clear background, and a JPG: both look right on the deck
- [ ] An uploaded icon on a Keys per app key works while that app is in front
- [ ] Remove an uploaded icon (the x): keys that used it show no icon
- [ ] Restart the deck: uploaded icons are still there

## Sounds: also play on

- [x] Play through CABLE Input and Also play on the headset: friends hear the sounds in the call, you hear them, not your own voice
- [x] After restarting the PC app, deck sound presses play again
- [ ] After a full PC restart, the first deck sound press plays (the app re-reads the sound devices before playing)

## Deck keys page (PC app)

- [x] A key set to Play a sound plays it (and the Sounds page shows it playing); also on a Keys per app key and from the phone page
- [x] Drag Copy onto Undo: the two keys swap action, label and icon on the deck
- [x] A text key with 
abcd
 types Enter, abcd, Enter (also 	 for Tab), over USB, Bluetooth and from anywhere. Passed over USB with the pauses; Bluetooth and from anywhere not tried
- [ ] Deck keys page shows the 14 keys as the deck has them
- [ ] Change a key, Save to the deck: the deck's tile changes at once, and it stays after a deck restart
- [ ] Try it on the PC presses the action without saving it
- [ ] Reset all keys asks first, then puts the original layout back (key sets for apps unchanged)
- [ ] A key saved on the phone page shows on the PC app's page after switching away and back

## Knob on recent apps

- [x] PC app, Knobs: a knob on "Recent apps' volume"; the list shows the apps with sound, marked playing / in front / minutes ago
- [x] Music in Spotify, a silent browser in front: the knob turns Spotify ("Playing in the background")
- [x] A video playing in the browser in front: the knob turns the browser ("In front, playing")
- [x] Press: the next app (dots move); turning keeps that app for 20 s, then back to the automatic pick
- [ ] Press set to Mute it: mutes the picked app
- [ ] Nothing with sound open: "No app is making sound"
- [x] A knob on "Background app's volume": music behind the app in front turns ("Playing behind <app>"); bring the music app to the front and the knob moves to the next app playing behind it
- [ ] Background app, press: the next app playing in the background
- [ ] App switch card: Opera GX to another app says "Switched to <app>", not "Usual keys again"

## App switches and scheduled keys

- [ ] Switch apps (deck awake, not in night sleep): "Switched to <app>" for 1.5 s; Alt+Tab, the taskbar and Start don't show a card
- [ ] An app with its own keys (Opera GX): only "Keys switched" shows, not both
- [ ] Notifications page, App switches unticked: no more cards
- [ ] PC app, Scheduled keys: add one a couple of minutes ahead; the deck counts down 5 s, presses it, says "Pressed ..."
- [ ] Cancel during the countdown (tap the card): nothing pressed
- [ ] Countdown off: pressed straight away
- [ ] A typed text, a media key, and "one of the deck's keys"
- [ ] Record keys fills Ctrl / Shift / Alt and the key
- [ ] Try now presses it at once
- [ ] With the PC app closed (deck on USB): it still runs
- [ ] Deck not connected to anything at that time: "Scheduled key missed"; the PC app shows "missed" next to it later
- [ ] Deck Settings, Scheduled keys: the list; a tap turns one on or off and the PC app's list follows
- [ ] Restart the deck: the list is still there

## Music controls, cover cache, notifications, mic light, song line on Home

- [x] Sounds page with music playing: Previous, Play/Pause and Next work, on the app the deck shows
- [x] Lock screen song line: its three buttons work without unlocking; a tap elsewhere still unlocks
- [x] Paused song stays on the lock screen for 10 minutes, so Play can be pressed
- [ ] Without the PC app: the buttons send media keys (USB, or Bluetooth on battery)
- [x] Home: the song line shows in the status bar; a tap opens Sounds
- [x] Cover cache: play song A, then B, then A again: A's cover shows at once ("from the cache" in the deck log)
  - Note: a cover sometimes arrives glitched the first time; switching away and back shows it clean from the cache
- [ ] Mic off: mute the mic in Windows: "Mic off" shows on every page and the lock screen; unmute: it goes
- [ ] Mic off from the knob (a knob set to Microphone, pressed): the light follows within a second
- [ ] Notifications page: Discord appears in the list after it sends a notification; tick it: the next one shows on the deck
- [ ] A download finishing in the browser shows a card (not while it's still .crdownload)
- [ ] Calendar reminder 10 min before an event (calendar linked on the deck); 5 / 15 / Off change it
- [ ] Quiet while a game is in front: cards wait, a bell with the count shows, they arrive after the game
- [ ] Quiet at night: no cards during the night sleep hours when ticked
- [ ] A tap on a card closes it
- [ ] The PC app runs for an hour with no crash (the mic reading once crashed it; now kept open)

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

- [ ] PC app runs for a day with the window opened now and then: crash.log in %APPDATA%\NubbDeck stays as it is (window-script crash fixed 27 Nov)
- [ ] No tray crash over the next days (crash.log in %APPDATA%\NubbDeck stays as it is)

## CPU temperature

- [ ] After a full PC restart, the temperature comes back with no permission prompt
- [ ] "Ask every time instead": Windows asks at each start; "Turn off" removes the task

## Memory and HTTPS

- [ ] Calendar link: events load (HTTPS now uses PSRAM)
- [ ] Bluetooth pairing with a phone or laptop still works (Bluetooth host now in PSRAM)
- [ ] Page switching and the robot face don't feel slower (draw buffers halved)

## Keys over Bluetooth

- [ ] Deck on battery or a charger, paired to the PC over Bluetooth: keys work once each
