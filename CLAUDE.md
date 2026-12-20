# ESP32 status display for Claude Code

## Goal
Claude Code hooks send a status to an ESP32, which shows it on an LED or display.

## My setup (fill in)
- Board: Adafruit Feather ESP32-S3 Reverse TFT (PlatformIO)
- Display/LED and pins: built-in 240x135 ST7789, pins from the board variant (TFT_*)
- Computer OS: Windows 11

## Design
- Event -> hook runs curl -> HTTP GET http://<esp32-ip>/status?s=<state>
- ESP32: Arduino framework, WiFi.h + WebServer.h (both built in)
- States:
  - working: UserPromptSubmit, PostToolUse
  - waiting: Notification
  - done: Stop
- curl uses `-s -m 1`, output to /dev/null and `|| true`, so an offline
  ESP32 never blocks Claude Code
- Send only simple state words, never prompts or code (no authentication)

## Rules
- Wi-Fi credentials go in include/secrets.h, listed in .gitignore
- Merge hooks into existing settings, never overwrite them

## Steps
1. Serial "hello" works
2. Wi-Fi connects and prints the IP
3. /status?s=test works from a browser, then from curl
4. Add hooks, check with /hooks
5. Add LED or display

## Docs
- https://code.claude.com/docs/en/hooks-guide
- https://code.claude.com/docs/en/hooks