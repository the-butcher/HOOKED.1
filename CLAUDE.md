# ESP32 status display for Claude Code

## Goal
Claude Code hooks send a status to an ESP32, which shows it on its display.
Working and in daily use. Setup and usage for other people: README.md

## Setup
- Board: Adafruit Feather ESP32-S3 Reverse TFT, PlatformIO, Arduino framework
- Display: built-in 240x135 ST7789, pins from the board variant (TFT_*),
  rotation 1, so the buttons are on the right (D2 top, D0 bottom)
- Battery: gauge chip MAX17048 built into the board, I2C 0x36
- Computer OS: Windows 11, hooks run in Git Bash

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
- `pio run -t upload`, on this PC pio is in ~/.platformio/penv/Scripts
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
