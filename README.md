# Claude Code status display

A tiny desk display that shows what [Claude Code](https://code.claude.com) is doing, so you notice when it needs you.

![Status display on an ESP32-S3 Feather board with a battery](docs/display.jpg)

| Display | Meaning | Claude Code hook |
|---|---|---|
| Blue, laptop: `working` | busy with your prompt | `UserPromptSubmit`, `PostToolUse` |
| Orange, speech bubble: `waiting` | needs you, for example for a permission or a multiple-choice question | `Notification`, only the types that need an answer, and `PreToolUse` for `AskUserQuestion` |
| Green, check mark: `done` | the reply is finished or was interrupted | `Stop`, `Interrupt`, `StopFailure` |

With several Claude Code sessions, the display shows the most urgent one: `waiting`, then `working`, then `done`. A red badge on the icon counts the sessions in that state, from two on.

It also has a timer for the current turn, a countdown to sleep when no turn is running, a battery indicator and a help screen. Without a running turn, the board goes into energy saving after 5 minutes (screen dimmed, Wi-Fi power saving, still reachable) and into deep sleep after 30 minutes. Both times can be changed in the Wi-Fi setup. Press D0 to send it to sleep right away, and D0, D1 or D2 to wake it.

## How it works

Claude Code runs a [hook](https://code.claude.com/docs/en/hooks-guide) on each event. The hook calls `curl`, which sends a single word to the board over your local network:

```
http://<esp32-ip>/status?s=working&id=354b9485
```

The `id` is the start of Claude Code's session ID, so the board can tell sessions apart. `SessionEnd` sends `end`, which removes the session. Closing a session does not count as activity, so the sleep countdown goes on, and if it was the last session and it was done, the done screen stays.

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
- The page also has the minutes until energy saving and until deep sleep, 1 to 720 each, filled with the current values. To change only these, leave the Wi-Fi fields empty and save. The board restarts with the new values.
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
| `GET /status?s=<word>&id=<id>` | Sets the status of a session. The word has 1 to 12 lowercase letters, words other than the three above show a robot, `end` removes the session. The `id` is optional, up to 16 lowercase letters and digits. |
| `GET /battery` | Charge, voltage and charging rate |
| `GET /power` | Power state (`awake`, `saving` or `busy` during a turn), both delays, seconds until deep sleep, CPU clock |

`/battery` and `/power` don't count as activity, so asking doesn't keep the board awake.

These requests have no authentication, so anyone on your network can change the status. Don't expose the board to the internet.

## Customizing

- **Pixel art:** `include/sprites.h` holds each animation frame as a 16x16 text grid, one letter per pixel.
- **Energy saving and deep sleep times:** in the Wi-Fi setup, the defaults are at the top of `src/main.cpp`.
- **Colors, layout, brightness, CPU clock:** see the constants at the top of `src/main.cpp`.

## Power

Measured at 3.7 V on the battery connector:

| State | Current |
|---|---|
| Awake, during a turn and up to the energy saving | about 120 mA |
| Energy saving | about 51 mA |
| Deep sleep | about 0.02 mA |

A workday of about 8 hours with the default times uses roughly 900 mAh, so plan on charging daily. The night in deep sleep costs almost nothing.

## Known limits

- Wi-Fi is off in deep sleep, so a new prompt does not wake the board. Until you press a button, each hook waits up to one second for it.
- In energy saving the board usually answers within 30 to 150 ms, but now and then later than the hooks wait. Then the first status after a break is lost; the next hook, usually within seconds, shows the right one again.
- The board remembers up to 8 sessions. A session that sends nothing for 30 minutes while `working` counts as done, deep sleep forgets all of them.
- After you approve a permission, the display stays on `waiting` until that tool has finished.

## License

[MIT](LICENSE)
