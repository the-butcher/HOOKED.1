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
If include/secrets.h is missing, or the user asks to set up the board, go through
these steps in order. (User) marks what only the user can do: ask, then wait.
1. Check for pio (see Flashing). If it is missing, offer to install it, for example
   with `pip install platformio`
2. If include/secrets.h is missing, copy it from include/secrets.h.example
3. (User) Fill in include/secrets.h in an editor: Wi-Fi name and password (2.4 GHz),
   and a new OTA password, letters and digits only. Never ask for these in the chat,
   never read or print the file. To check for leftovers, only count the placeholders:
   `grep -cE 'your-ssid|your-password|chooseYourOwn' include/secrets.h` should give 0
4. (User) Connect the board with a USB data cable
5. `pio run -t upload`, the first build downloads the toolchain and takes a while.
   Port problems: see Flashing
6. (User) Press D2 and read the IP address from the display. "no wifi" at the top
   left means it is not connected: check secrets.h and that the network is 2.4 GHz
7. Test with `curl -m 3 "http://<esp32-ip>/status?s=waiting"`, then ask the user
   whether the display shows it
8. Hooks: show the user what will be added to ~/.claude/settings.json and ask first.
   Back the file up if it exists, merge examples/settings.json with the real IP,
   keep everything else, and check that the result is valid JSON
9. (User) Run `/hooks` to check them, then send a prompt and watch the display
10. Recommend reserving the IP address for the board in the router

The IP goes only into the user settings, not into files in this repo.
Before a used board is given away: `pio run -t erase` over USB. Flashing alone can
leave old passwords in the second firmware slot. Never share .pio or a built
firmware file, they contain the passwords.

## Design
- Event -> hook runs curl -> HTTP GET http://<esp32-ip>/status?s=<state>
- Hooks are in the user settings (~/.claude/settings.json), for all projects.
  The real IP is only there, the repo has a copy with a placeholder in
  examples/settings.json
- States:
  - working: UserPromptSubmit, PostToolUse
  - waiting: Notification, only types that need an answer (not idle_prompt,
    the reminder a minute after done), PreToolUse for AskUserQuestion
  - done: Stop
  - any other word of 1 to 12 lowercase letters shows the robot
- curl uses `-s -m 1`, output to /dev/null and `|| true`, so an offline
  ESP32 never blocks Claude Code
- GET /battery returns charge, voltage and charging rate
- Timer: runs through working and waiting, otherwise it counts down to deep sleep
- D0 goes to deep sleep right away, after the button is released
- D2 opens the help (IP, legend, battery), closes after 8 seconds
- Idle means no running turn and no help shown: dims after 60 seconds, deep
  sleep after 30 minutes (shutdown animation first), D0, D1 or D2 wakes it
  (startup animation)

## Code
- src/main.cpp: everything else, settings are constants at the top
- include/sprites.h: animation frames as 16x16 text grids, palette in spriteColor
- include/battery.h: battery gauge
- The loop must not block: each feature has a step...() function using millis()
- Answer HTTP requests before drawing
- Draw off-screen or overwrite in place, so nothing flickers

## Rules
- Wi-Fi credentials and the OTA password go in include/secrets.h, listed in .gitignore
- The repo may be published: no IPs, credentials or email addresses in files
- Send only simple state words, never prompts or code (no authentication)
- Merge hooks into existing settings, never overwrite them
- Keep README.md in step with changes to behavior

## Flashing
- `pio run -t upload`, if pio is not on the PATH, look in ~/.platformio/penv/Scripts
  (Windows) or ~/.platformio/penv/bin (macOS, Linux)
- Over Wi-Fi: `pio run -e ota -t upload`, the board must be awake. Uses OTA_PASSWORD
  from include/secrets.h (scripts/ota_password.py), never print it
- Do not use `-t nobuild`, the upload then fails
- In deep sleep the USB port is off, press a button first
- If the port can't be opened: replug USB, hold BOOT (D0), tap RESET, release BOOT
- Claude can't see the display: test with curl, then ask the user to look

## Known limits
- Several Claude Code sessions: the last status wins
- Wi-Fi can't wake the board from deep sleep, each hook then waits up to 1 second
- An interrupted turn may send no done, the board then stays on working and awake

## Ideas for later
- Session tracking: send a short session ID, show the most urgent status
  (waiting, then working, then done) and a count
- Instead of deep sleep: screen off with Wi-Fi power saving, so a new prompt
  wakes the display

## Docs
- https://code.claude.com/docs/en/hooks-guide
- https://code.claude.com/docs/en/hooks
