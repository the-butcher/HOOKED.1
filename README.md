# Claude Code status display

A tiny desk display that shows what [Claude Code](https://code.claude.com) is doing, so you notice when it needs you.

![Status display on an ESP32-S3 Feather board with a battery](docs/display.jpg)

| Display | Meaning | Claude Code hook |
|---|---|---|
| Blue, laptop: `working` | busy with your prompt | `UserPromptSubmit`, `PostToolUse` |
| Orange, speech bubble: `waiting` | needs you, for example for a permission or a multiple-choice question | `Notification`, only the types that need an answer, and `PreToolUse` for `AskUserQuestion` |
| Green, check mark: `done` | the reply is finished | `Stop` |

It also has a timer for the current turn, a countdown to sleep when no turn is running, a battery indicator and a help screen. Without a running turn, the screen dims after 60 seconds and the board goes to deep sleep after 30 minutes. Press D0 to send it to sleep right away, and D0, D1 or D2 to wake it.

## How it works

Claude Code runs a [hook](https://code.claude.com/docs/en/hooks-guide) on each event. The hook calls `curl`, which sends a single word to the board over your local network:

```
http://<esp32-ip>/status?s=working
```

Prompts and code are never sent. If the board is offline, `curl` gives up after one second and Claude Code carries on.

## Hardware

- [Adafruit Feather ESP32-S3 Reverse TFT](https://www.adafruit.com/product/5691), display and battery gauge are built in
- USB data cable
- Optional: 3.7 V LiPo or Li-ion battery

## Setup

You need [PlatformIO](https://platformio.org/) and a 2.4 GHz Wi-Fi network. No passwords go into the code.

1. Connect the board and flash it:

   ```
   pio run -t upload
   ```

   If the port is missing or can't be opened, hold BOOT (D0), tap RESET, release BOOT and try again.
2. The board shows `Wi-Fi setup` with a network name and password. Join that network on your phone. A setup page opens, otherwise open `http://192.168.4.1`.
3. Choose your Wi-Fi, enter its password and choose an update password, see [Updating over Wi-Fi](#updating-over-wi-fi). Save, and the board restarts and connects.
4. Press D2, next to the `?` on the display, to see the IP address. Reserve it for the board in your router, because the hooks need a fixed address.
5. Test it:

   ```
   curl "http://<esp32-ip>/status?s=done"
   ```

6. Merge the hooks from `examples/settings.json` into your Claude Code user settings, `~/.claude/settings.json`, and replace `<esp32-ip>`. Keep any settings you already have. The commands need a bash shell, on Windows that is Git Bash.
7. Run `/hooks` in Claude Code to check them.

## Wi-Fi setup

- It opens by itself when no Wi-Fi is saved, or when the board can't connect within a minute after starting. Hold D1 for 3 seconds to open or close it yourself.
- It closes after 10 minutes without use. While it is open, the board shows no status.
- The setup network's password is made at random on the first start and only shown on the display.
- The Wi-Fi details and the update password stay through firmware updates. `pio run -t erase` removes them, for example before you give the board away. Flash it again afterwards.

## Updating over Wi-Fi

Once the board has been flashed over USB, later versions can go over Wi-Fi:

```
pio run -e ota -t upload
```

- The board must be awake, so press a button first if the screen is off. It shows `updating` with the progress, then restarts.
- Put the update password from the Wi-Fi setup into a file `ota_password.txt` in the project folder. Git ignores it. Without an update password, updates over Wi-Fi are turned off. To change it, open the Wi-Fi setup again.
- If `claude-status.local` is not found, add `--upload-port <esp32-ip>`.
- Your computer's firewall must let Python accept connections from the board.

## Endpoints

| Request | Response |
|---|---|
| `GET /status?s=<word>` | Sets the status. Accepts 1 to 12 lowercase letters. Words other than the three above show a robot. |
| `GET /battery` | Charge, voltage and charging rate |

These requests have no authentication, so anyone on your network can change the status. Don't expose the board to the internet.

## Customizing

- **Pixel art:** `include/sprites.h` holds each animation frame as a 16x16 text grid, one letter per pixel.
- **Colors, layout, dimming, deep sleep:** see the constants at the top of `src/main.cpp`.

## Known limits

- Wi-Fi is off in deep sleep, so a new prompt does not wake the board. Until you press a button, each hook waits up to one second for it.
- With several Claude Code sessions, the last status sent wins. One session can hide that another is waiting.
- After you approve a permission, the display stays on `waiting` until that tool has finished.
- If you interrupt Claude, `done` may not be sent, so the display can stay on `working` until your next prompt.

## License

[MIT](LICENSE)
