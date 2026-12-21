# ESP32 status display for Claude Code

## Goal
Claude Code hooks send a status to an ESP32, which shows it on its display.
Working and in daily use. Overview and usage: README.md

## Setup
- Board: Adafruit Feather ESP32-S3 Reverse TFT, PlatformIO, Arduino framework
- Display: built-in 240x135 ST7789, pins from the board variant (TFT_*),
  rotation 1, so the buttons are on the right (D2 top, D0 bottom)
- Battery: gauge chip MAX17048 built into the board, I2C 0x36
- Developed on Windows 11, hooks run in Git Bash there. Not tested on macOS or Linux

## First setup on a new computer
If the user asks to set up the board, go through these steps in order.
(User) marks what only the user can do: ask, then wait. Never ask for passwords in
the chat, and never read or print ota_password.txt
1. Check for pio (see Flashing). If it is missing, offer to install it, for example
   with `pip install platformio`
2. (User) Connect the board with a USB data cable
3. `pio run -t upload`, the first build downloads the toolchain and takes a while.
   Port problems: see Flashing
4. (User) The display shows "Wi-Fi setup": join the network shown on it with a phone,
   choose the Wi-Fi (2.4 GHz), enter its password and an update password, save
5. (User) Create ota_password.txt in the project folder with the same update password.
   Check it without reading it: `grep -cE '^[A-Za-z0-9]{8,32}\s*$' ota_password.txt`
   should give 1
6. (User) Press D2 and read the IP address from the display. If it can't connect,
   the setup opens again after a minute
7. Test with `curl -m 3 "http://<esp32-ip>/status?s=waiting"`, then ask the user
   whether the display shows it
8. Hooks: show the user what will be added to ~/.claude/settings.json and ask first.
   Back the file up if it exists, merge examples/settings.json with the real IP,
   keep everything else, and check that the result is valid JSON
9. (User) Run `/hooks` to check them, then send a prompt and watch the display
10. Recommend reserving the IP address for the board in the router

The IP goes only into the user settings, not into files in this repo.
Before a used board is given away: `pio run -t erase` over USB, then flash it.
That removes the saved Wi-Fi and update password. Firmware files contain no passwords.

## Design
- Event -> hook runs curl -> HTTP GET http://<esp32-ip>/status?s=<state>&id=<id>
- id: first 8 hex digits of the hook's session_id, read with a bash regex
  (no jq in Git Bash). Up to 8 sessions; shown is the most urgent (waiting,
  working, done, newest among equals), a red badge counts sessions in that state
  from two on. A working session without news for 30 minutes counts as done
- Hooks are in the user settings (~/.claude/settings.json), for all projects.
  The real IP is only there, the repo has a copy with a placeholder in
  examples/settings.json
- States:
  - working: UserPromptSubmit, PostToolUse
  - waiting: Notification, only types that need an answer (not idle_prompt,
    the reminder a minute after done), PreToolUse for AskUserQuestion
  - done: Stop, Interrupt (Esc), StopFailure (API error)
  - end: SessionEnd, removes the session. Not an activity: the sleep countdown goes on,
    and when the last session closes after done, done stays on the screen
  - any other word of 1 to 12 lowercase letters shows the robot
- curl uses `-s -m 1`, output to /dev/null and `|| true`, so an offline
  ESP32 never blocks Claude Code
- Wi-Fi setup (WiFiManager, non-blocking): opens without saved Wi-Fi, when connecting
  fails for 60 seconds after start, or by holding D1 for 3 seconds. Asks for the Wi-Fi,
  the update password and the two power delays (minutes, 1 to 720, filled with the
  current values), restarts after saving. Saved with empty Wi-Fi fields, WiFiManager
  keeps its portal open: the save callback checks arg "s" and stepSetup() closes it. No separate settings page: setParamsPage()
  would bring back WiFiManager's default menu with the upload page. Its menu has no firmware upload,
  that page has no password. Wi-Fi details, update password and the random setup
  network password and the power delays are kept in flash (NVS) and survive updates
- GET /battery returns charge, voltage and charging rate
- GET /power returns awake, saving or busy, both delays, seconds until deep sleep and
  the CPU clock. Neither of these two counts as activity
- Timer: runs through working and waiting, otherwise it counts down to deep sleep
- D0 goes to deep sleep right away, after the button is released
- D2 opens the help (IP, legend, battery), closes after 8 seconds
- Idle means no running turn and no help shown, counted from the last status or
  button press: energy saving after 5 minutes (dimmed, not off, so it does not look
  asleep, and WiFi.setSleep(true)), deep sleep after 30 minutes (shutdown animation
  first), D0, D1 or D2 wakes it (startup animation). Both delays come from the setup
- CPU at 80 MHz, the lowest clock for Wi-Fi. Measured with a PPK2 at 3.7 V: awake
  120 mA, energy saving 51 mA, deep sleep 0.022 mA

## Code
- src/main.cpp: everything else, settings are constants at the top
- include/sprites.h: animation frames as 16x16 text grids, palette in spriteColor
- include/battery.h: battery gauge
- The loop must not block: each feature has a step...() function using millis()
- Answer HTTP requests before drawing
- Draw off-screen or overwrite in place, so nothing flickers

## Rules
- No passwords in the code: Wi-Fi and update password come from the Wi-Fi setup,
  the PC keeps the update password in ota_password.txt, listed in .gitignore
- The repo may be published: no IPs, credentials or email addresses in files
- Send only simple state words and a short session ID, never prompts or code
  (no authentication)
- Merge hooks into existing settings, never overwrite them
- Keep README.md in step with changes to behavior

## Flashing
- `pio run -t upload`, if pio is not on the PATH, look in ~/.platformio/penv/Scripts
  (Windows) or ~/.platformio/penv/bin (macOS, Linux)
- Over Wi-Fi: `pio run -e ota -t upload`, the board must be awake. Uses the password
  in ota_password.txt (scripts/ota_password.py), never print it
- Do not use `-t nobuild`, the upload then fails
- In deep sleep the USB port is off, press a button first
- If the port can't be opened: replug USB, hold BOOT (D0), tap RESET, release BOOT
- Claude can't see the display: test with curl, then ask the user to look

## Known limits
- Wi-Fi can't wake the board from deep sleep, each hook then waits up to 1 second
- In energy saving a request now and then takes longer than curl's 1 second, the
  first status after a break is then lost. A longer timeout would slow every tool
  call while the board is off, so it stays at 1 second
- While testing, Claude's own session sends working with each tool call and keeps
  the board awake: send done for its id first
- SessionEnd may not run when a window is closed, the session then stays until
  deep sleep

## Ideas for later
- Automatic light sleep (esp_pm) could lower the 45 mA floor in energy saving

## Docs
- https://code.claude.com/docs/en/hooks-guide
- https://code.claude.com/docs/en/hooks
