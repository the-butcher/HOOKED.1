#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <Arduino.h>
#include <ArduinoOTA.h>
#include <SPI.h>
#include <WebServer.h>
#include <WiFi.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>

#include "battery.h"
#include "secrets.h"
#include "sprites.h"

const uint16_t PANEL__WIDTH = 135;  // native panel dimensions, before rotation
const uint16_t PANEL_HEIGHT = 240;
const uint8_t STATE_MAX_LENGTH = 12;
const char* const HOSTNAME = "claude-status";  // .local, same name as upload_port in platformio.ini

const uint8_t SPRITE_SCALE = 5;  // 16x16 -> 80x80 pixels on the display
const uint8_t SPRITE_EXTENT = SPRITE_SIZE * SPRITE_SCALE;
const uint8_t SPRITE______Y = 26;
const uint8_t STATE_______Y = 2;
const uint8_t TIMER_______Y = 116;

const uint32_t BUTTON_DEBOUNCE_MS = 50;
const uint32_t HELP___DURATION_MS = 8000;
const uint32_t BATTERY_INTERVAL_MS = 5000;
const uint8_t BATTERY_LOW_PERCENT = 20;

const uint32_t DIM_DELAY_MS = 60000;  // time without a running turn until the screen dims
const uint32_t SLEEP_DELAY_MS = 30 * 60000;  // same, until deep sleep
const uint8_t BRIGHTNESS_FULL = 255;
const uint8_t BRIGHTNESS__DIM = 20;
const uint8_t BRIGHTNESS__OFF = 100;  // during the shutdown animation

const uint16_t COLOR_WORKING = 0x0339;  // blue
const uint16_t COLOR_WAITING = 0xFD20;  // orange
const uint16_t COLOR____DONE = 0x0648;  // green
const uint16_t COLOR_UNKNOWN = 0x4208;  // dark gray
const uint16_t COLOR____HELP = 0x18E3;  // near black
const uint16_t COLOR_BATTERY = 0xDEFB;  // light gray

struct button_t {
    uint8_t pin;
    uint8_t pressedLevel;
    bool wasPressed;  // starts as true, so a button still held from waking the board does not count
    uint32_t lastChangeMillis;
};
button_t buttonSleep = { 0, LOW, true, 0 };   // D0
button_t button_Help = { 2, HIGH, true, 0 };  // D2

Adafruit_ST7789 display(TFT_CS, TFT_DC, TFT_RST);
GFXcanvas16 spriteCanvas(SPRITE_EXTENT, SPRITE_EXTENT);
WebServer server(80);

String state = "ready";
bool isConnected = false;

// look of the current state
uint16_t background = COLOR_UNKNOWN;
uint16_t foreground = ST77XX_WHITE;
const animation_t* animation = &ANIMATION_UNKNOWN;
uint8_t frameIndex = 0;
uint32_t lastFrameMillis = 0;

// timer, counts up through a whole turn (working and any waiting in between), otherwise it counts down to deep sleep
bool isTimerVisible = false;
bool isTimerRunning = false;
bool isTurnActive = false;
uint32_t timerStartMillis = 0;
uint32_t timerSeconds = 0;
uint8_t timerTextLength = 0;

bool isHelpVisible = false;
uint32_t helpStartMillis = 0;

battery_t battery = { false, 0, 0, 0 };
uint32_t lastBatteryMillis = 0;

bool isDimmed = false;
uint32_t lastActivityMillis = 0;  // last status change or button press

/**
 * draws the current animation frame, composed off-screen first so it does not flicker
 */
void drawFrame() {
    spriteCanvas.fillScreen(background);
    const sprite_t& sprite = animation->frames[frameIndex];
    for (uint8_t row = 0; row < SPRITE_SIZE; row++) {
        for (uint8_t col = 0; col < SPRITE_SIZE; col++) {
            char pixel = sprite[row][col];
            if (pixel != '.') {
                spriteCanvas.fillRect(col * SPRITE_SCALE, row * SPRITE_SCALE, SPRITE_SCALE, SPRITE_SCALE, spriteColor(pixel));
            }
        }
    }
    display.drawRGBBitmap((display.width() - SPRITE_EXTENT) / 2, SPRITE______Y + animation->offsetY, spriteCanvas.getBuffer(), SPRITE_EXTENT, SPRITE_EXTENT);
    lastFrameMillis = millis();
}

/**
 * m:ss, or h:mm:ss from one hour on
 */
void drawTimer() {

    char text[16];
    uint32_t hours = timerSeconds / 3600;
    uint32_t minutes = timerSeconds / 60 % 60;
    uint32_t seconds = timerSeconds % 60;
    if (hours > 0) {
        snprintf(text, sizeof(text), "%lu:%02lu:%02lu", (unsigned long)hours, (unsigned long)minutes, (unsigned long)seconds);
    } else {
        snprintf(text, sizeof(text), "%lu:%02lu", (unsigned long)minutes, (unsigned long)seconds);
    }

    const uint8_t textSize = 2;
    uint8_t length = strlen(text);
    if (length != timerTextLength) {  // text moves when its length changes, remove the old one
        display.fillRect(60, TIMER_______Y, display.width() - 120, 8 * textSize, background);
        timerTextLength = length;
    }
    display.setTextColor(foreground, background);  // overwrites the previous digits without flicker
    display.setTextSize(textSize);
    display.setCursor((display.width() - length * 6 * textSize) / 2, TIMER_______Y);
    display.print(text);

}

/**
 * progress of an update over wifi, in the place of the timer
 */
void drawProgress(uint8_t percent) {
    char text[8];
    snprintf(text, sizeof(text), "%3u%%", percent);  // fixed length, overwrites the previous one
    const uint8_t textSize = 2;
    display.setTextColor(foreground, background);
    display.setTextSize(textSize);
    display.setCursor((display.width() - strlen(text) * 6 * textSize) / 2, TIMER_______Y);
    display.print(text);
}

/**
 * battery symbol with percentage above, a bolt next to its plus end while charging, nothing if there is no reading
 */
void drawBattery() {

    const int16_t x = 4;
    const int16_t y = display.height() - 18;  // top of the symbol
    display.fillRect(x, y - 19, 54, 35, background);
    if (!battery.isValid) {
        return;
    }

    uint16_t color = foreground == ST77XX_WHITE ? COLOR_BATTERY : foreground;  // less prominent than the status
    uint8_t percent = battery.shownPercent();
    display.drawRect(x, y, 34, 16, color);
    display.drawRect(x + 1, y + 1, 32, 14, color);
    display.fillRect(x + 34, y + 5, 3, 6, color);
    display.fillRect(x + 3, y + 3, (percent * 28 + 50) / 100, 10, percent <= BATTERY_LOW_PERCENT ? ST77XX_RED : color);

    if (battery.isCharging()) {
        display.fillTriangle(x + 46, y, x + 39, y + 8, x + 45, y + 8, color);
        display.fillTriangle(x + 42, y + 7, x + 48, y + 7, x + 41, y + 15, color);
    }

    String text = String(percent) + "%";
    display.setTextColor(color);
    display.setTextSize(2);
    display.setCursor(x, y - 19);
    display.print(text);

}

/**
 * power symbol, a circle that is open at the top with a line in the gap
 */
void drawPowerSymbol(int16_t centerX, int16_t centerY) {
    display.drawCircle(centerX, centerY, 6, foreground);
    display.drawCircle(centerX, centerY, 5, foreground);
    display.fillRect(centerX - 3, centerY - 7, 7, 5, background);
    display.fillRect(centerX - 1, centerY - 8, 2, 8, foreground);
}

void drawMain() {

    display.fillScreen(background);
    drawFrame();

    if (isTimerVisible) {
        timerTextLength = 0;
        drawTimer();
    }

    // default font is 6x8 pixels per character, multiplied by text size
    const uint8_t textSize = state.length() <= 7 ? 3 : 2;  // longer words would run into the corners
    display.setTextColor(foreground);
    display.setTextSize(textSize);
    display.setCursor((display.width() - state.length() * 6 * textSize) / 2, STATE_______Y);
    display.print(state);

    // hint for the help button, which is right next to this corner
    display.setTextSize(2);
    display.setCursor(display.width() - 14, 5);
    display.print("?");

    // same for the sleep button
    drawPowerSymbol(display.width() - 9, display.height() - 11);

    drawBattery();

    if (!isConnected) {
        display.setTextSize(1);
        display.setCursor(4, 5);
        display.print("no wifi");
    }

}

/**
 * small box in the status color, keeps the status visible while the help is shown
 */
void drawHelpIndicator() {
    display.fillRect(display.width() - 30, 8, 22, 22, background);
    display.drawRect(display.width() - 30, 8, 22, 22, ST77XX_WHITE);
}

void drawHelpLegend(int16_t y, uint16_t color, const char* text) {
    display.fillRect(8, y, 8, 8, color);
    display.setCursor(22, y);
    display.print(text);
}

void drawHelp() {

    display.fillScreen(COLOR____HELP);
    display.setTextColor(ST77XX_WHITE);

    display.setTextSize(2);
    display.setCursor(8, 11);
    display.print("Claude status");
    display.setCursor(8, 33);
    display.print(isConnected ? WiFi.localIP().toString() : String("no wifi"));

    display.setTextSize(1);
    display.setCursor(8, 53);
    if (battery.isValid) {
        display.printf("battery %u%%, %.2f V%s", battery.shownPercent(), battery.voltage, battery.isCharging() ? ", charging" : "");
    } else {
        display.print("no battery reading");
    }
    display.setCursor(8, 67);
    display.print("Shows what Claude Code is doing:");
    drawHelpLegend(81, COLOR_WORKING, "working on your prompt");
    drawHelpLegend(94, COLOR_WAITING, "waiting for you");
    drawHelpLegend(107, COLOR____DONE, "done, counts down to sleep");
    display.setCursor(8, 122);
    display.print("D0: sleep now, any button wakes");

    drawHelpIndicator();

}

uint32_t currentTimerSeconds() {
    if (isTimerRunning) {
        return (millis() - timerStartMillis) / 1000;
    }
    uint32_t idleMillis = millis() - lastActivityMillis;
    return idleMillis < SLEEP_DELAY_MS ? (SLEEP_DELAY_MS - idleMillis + 999) / 1000 : 0;
}

void updateTimer() {

    bool isWorking = state == "working";
    bool isWaiting = state == "waiting";

    if (isWorking || isWaiting) {
        // a reminder to the user after "done" is also "waiting", but not part of a turn,
        // so the timer restarts there and once more when the next turn begins
        if (!isTurnActive) {
            timerStartMillis = millis();
        }
        isTurnActive = isTurnActive || isWorking;
        isTimerVisible = true;
        isTimerRunning = true;
    } else {
        isTimerVisible = state != "updating";  // the progress is shown there
        isTimerRunning = false;
        isTurnActive = false;
    }
    timerSeconds = currentTimerSeconds();

}

void applyState(const String& value) {

    state = value;
    lastActivityMillis = millis();

    background = COLOR_UNKNOWN;
    foreground = ST77XX_WHITE;
    animation = &ANIMATION_UNKNOWN;
    if (state == "working") {
        background = COLOR_WORKING;
        animation = &ANIMATION_WORKING;
    } else if (state == "waiting") {
        background = COLOR_WAITING;
        foreground = ST77XX_BLACK;
        animation = &ANIMATION_WAITING;
    } else if (state == "done") {
        background = COLOR____DONE;
        foreground = ST77XX_BLACK;
        animation = &ANIMATION____DONE;
    }
    frameIndex = 0;

    updateTimer();

    if (isHelpVisible) {
        drawHelpIndicator();
    } else {
        drawMain();
    }

}

/**
 * only short lowercase words are accepted, there is no authentication on this endpoint
 */
bool isValidState(const String& value) {
    if (value.length() == 0 || value.length() > STATE_MAX_LENGTH) {
        return false;
    }
    for (char c : value) {
        if (c < 'a' || c > 'z') {
            return false;
        }
    }
    return true;
}

void handleStatus() {

    String value = server.arg("s");
    if (!isValidState(value)) {
        server.send(400, "text/plain", "expected /status?s=<lowercase word>\n");
        return;
    }

    server.send(200, "text/plain", value + "\n");  // respond first, so drawing never delays the caller

    if (value != state) {  // PostToolUse fires often, only redraw on actual changes
        Serial.print("state: ");
        Serial.println(value);
        applyState(value);
    }

}

void handleBattery() {
    if (!battery.isValid) {
        server.send(503, "text/plain", "no battery reading\n");
        return;
    }
    char text[64];
    snprintf(text, sizeof(text), "%.1f %%, %.3f V, %.1f %%/h\n", battery.percent, battery.voltage, battery.rate);
    server.send(200, "text/plain", text);
}

/**
 * flashing over wifi, only with a password; the loop stands still during an update, so the board can not fall asleep
 */
void setupUpdate() {
#ifdef OTA_PASSWORD
    ArduinoOTA.setHostname(HOSTNAME);
    ArduinoOTA.setPassword(OTA_PASSWORD);
    ArduinoOTA.onStart([]() {
        isHelpVisible = false;
        isDimmed = false;
        analogWrite(TFT_BACKLITE, BRIGHTNESS_FULL);
        applyState("updating");
    });
    ArduinoOTA.onProgress([](unsigned int written, unsigned int total) {
        static int16_t shownPercent = -1;
        int16_t percent = total > 0 ? (uint64_t)written * 100 / total : 0;
        if (percent != shownPercent) {
            shownPercent = percent;
            drawProgress(percent);
        }
    });
    ArduinoOTA.onError([](ota_error_t error) {
        Serial.printf("update failed: %d\n", error);
        if (state == "updating") {  // not for a wrong password, nothing has started then
            applyState("ready");
        }
    });
#endif
}

void startUpdateService() {
#ifdef OTA_PASSWORD
    static bool isStarted = false;
    if (!isStarted) {
        isStarted = true;
        ArduinoOTA.begin();
    }
#endif
}

void stepUpdate() {
#ifdef OTA_PASSWORD
    ArduinoOTA.handle();  // does nothing before begin()
#endif
}

void stepConnection() {
    bool isConnectedNow = WiFi.status() == WL_CONNECTED;
    if (isConnectedNow != isConnected) {
        isConnected = isConnectedNow;
        Serial.println(isConnected ? "wifi connected, ip: " + WiFi.localIP().toString() : String("wifi disconnected"));
        if (isConnected) {
            startUpdateService();
        }
        if (isHelpVisible) {
            drawHelp();
        } else {
            drawMain();
        }
    }
}

/**
 * true once per press
 */
bool isNewPress(button_t& button) {
    bool isPressed = digitalRead(button.pin) == button.pressedLevel;
    if (isPressed == button.wasPressed || millis() - button.lastChangeMillis < BUTTON_DEBOUNCE_MS) {
        return false;
    }
    button.wasPressed = isPressed;
    button.lastChangeMillis = millis();
    lastActivityMillis = millis();
    return isPressed;
}

/**
 * the help button toggles the help, which also closes by itself after a few seconds
 */
void stepHelp() {

    bool isToggled = isNewPress(button_Help);

    if (isHelpVisible && (isToggled || millis() - helpStartMillis >= HELP___DURATION_MS)) {
        isHelpVisible = false;
        drawMain();
    } else if (isToggled) {
        isHelpVisible = true;
        helpStartMillis = millis();
        drawHelp();
    }

}

void stepBattery() {
    if (millis() - lastBatteryMillis >= BATTERY_INTERVAL_MS) {
        lastBatteryMillis = millis();
        battery_t previous = battery;
        battery = readBattery();
        bool isChanged = battery.isValid != previous.isValid || battery.shownPercent() != previous.shownPercent() || battery.isCharging() != previous.isCharging();
        if (isChanged && !isHelpVisible) {
            drawBattery();
        }
    }
}

/**
 * never idle during a turn, also not while waiting for a permission, nor as long as the help is shown
 */
bool isIdleFor(uint32_t duration) {
    return !isTurnActive && !isHelpVisible && millis() - lastActivityMillis >= duration;
}

void stepBacklight() {
    bool isDimmedNow = isIdleFor(DIM_DELAY_MS);
    if (isDimmedNow != isDimmed) {
        isDimmed = isDimmedNow;
        analogWrite(TFT_BACKLITE, isDimmed ? BRIGHTNESS__DIM : BRIGHTNESS_FULL);
    }
}

/**
 * the shutdown in reverse, a dot grows to a line, which then opens up to the main screen
 */
void drawStartup() {

    const int16_t centerX = display.width() / 2;
    const int16_t centerY = display.height() / 2;
    const uint8_t step = 4;

    display.fillRect(centerX - 2, centerY - 2, 5, 5, ST77XX_WHITE);
    delay(150);
    for (int16_t x = centerX - step; x > -step; x -= step) {
        display.fillRect(x, centerY - 1, step, 3, ST77XX_WHITE);
        display.fillRect(display.width() - x - step, centerY - 1, step, 3, ST77XX_WHITE);
        delay(10);
    }
    for (int16_t y = centerY - step; y > -step; y -= step) {
        display.fillRect(0, y, display.width(), step, background);
        display.fillRect(0, display.height() - y - step, display.width(), step, background);
        delay(12);
    }
    drawMain();

}

/**
 * the picture collapses to a line, then to a dot, like an old tv
 */
void drawShutdown() {

    const int16_t centerX = display.width() / 2;
    const int16_t centerY = display.height() / 2;
    const uint8_t step = 4;
    analogWrite(TFT_BACKLITE, BRIGHTNESS__OFF);

    for (int16_t y = 0; y < centerY; y += step) {
        display.fillRect(0, y, display.width(), step, ST77XX_BLACK);
        display.fillRect(0, display.height() - y - step, display.width(), step, ST77XX_BLACK);
        display.fillRect(0, centerY - 1, display.width(), 3, ST77XX_WHITE);
        delay(12);
    }
    display.fillScreen(ST77XX_BLACK);
    display.fillRect(0, centerY - 1, display.width(), 3, ST77XX_WHITE);
    for (int16_t x = 0; x < centerX - 2; x += step) {
        display.fillRect(x, centerY - 1, step, 3, ST77XX_BLACK);
        display.fillRect(display.width() - x - step, centerY - 1, step, 3, ST77XX_BLACK);
        display.fillRect(centerX - 2, centerY - 2, 5, 5, ST77XX_WHITE);
        delay(10);
    }
    delay(150);

}

/**
 * the radio is off in deep sleep, so only the buttons can wake the board, which then starts from setup()
 */
void goToSleep() {

    Serial.println("going to deep sleep");
    drawShutdown();
    analogWrite(TFT_BACKLITE, 0);
    display.enableSleep(true);
    WiFi.disconnect(true);
    digitalWrite(TFT_I2C_POWER, LOW);

    // a button that is still held would wake the board again right away
    while (digitalRead(0) == LOW || digitalRead(1) == HIGH || digitalRead(2) == HIGH) {
        delay(10);
    }
    delay(BUTTON_DEBOUNCE_MS);

    // D0 is LOW when pressed, D1 and D2 are HIGH, the pulls need the RTC peripherals to stay on
    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
    rtc_gpio_pulldown_dis(GPIO_NUM_0);
    rtc_gpio_pullup_en(GPIO_NUM_0);
    esp_sleep_enable_ext0_wakeup(GPIO_NUM_0, 0);
    for (gpio_num_t pin : { GPIO_NUM_1, GPIO_NUM_2 }) {
        rtc_gpio_pullup_dis(pin);
        rtc_gpio_pulldown_en(pin);
    }
    esp_sleep_enable_ext1_wakeup((1ULL << GPIO_NUM_1) | (1ULL << GPIO_NUM_2), ESP_EXT1_WAKEUP_ANY_HIGH);
    esp_deep_sleep_start();

}

void stepSleep() {
    if (isNewPress(buttonSleep) || isIdleFor(SLEEP_DELAY_MS)) {
        goToSleep();
    }
}

void stepTimer() {
    if (isTimerVisible) {
        uint32_t seconds = currentTimerSeconds();
        if (seconds != timerSeconds) {
            timerSeconds = seconds;
            if (!isHelpVisible) {
                drawTimer();
            }
        }
    }
}

void stepAnimation() {
    uint16_t duration = frameIndex == 0 ? animation->firstFrameMillis : animation->frameMillis;
    if (!isHelpVisible && millis() - lastFrameMillis >= duration) {
        frameIndex = (frameIndex + 1) % animation->frameCount;
        drawFrame();
    }
}

void setup() {

    Serial.begin(115200);
    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_UNDEFINED) {
        delay(2000);  // give the USB serial port time to enumerate, not needed when woken by a button
    }
    Serial.println("hello");

    // hand the wake-up pins back from deep sleep
    for (gpio_num_t pin : { GPIO_NUM_0, GPIO_NUM_1, GPIO_NUM_2 }) {
        rtc_gpio_deinit(pin);
    }
    pinMode(0, INPUT_PULLUP);
    pinMode(1, INPUT_PULLDOWN);
    pinMode(2, INPUT_PULLDOWN);

    pinMode(TFT_BACKLITE, OUTPUT);
    analogWrite(TFT_BACKLITE, 0);  // dark until there is something to show
    pinMode(TFT_I2C_POWER, OUTPUT);
    digitalWrite(TFT_I2C_POWER, HIGH);
    delay(10);

    display.init(PANEL__WIDTH, PANEL_HEIGHT);
    display.setRotation(1);  // landscape, buttons on the right
    display.setTextWrap(false);

    Wire.begin();  // the gauge shares the power pin of the display
    battery = readBattery();

    display.fillScreen(ST77XX_BLACK);
    analogWrite(TFT_BACKLITE, BRIGHTNESS_FULL);

    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);  // keeps response times well below curl's 1s timeout
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    server.on("/status", HTTP_GET, handleStatus);
    server.on("/battery", HTTP_GET, handleBattery);
    server.begin();
    setupUpdate();

    updateTimer();
    drawStartup();  // last, so the wifi already connects in the background

}

void loop() {

    stepConnection();
    server.handleClient();
    stepUpdate();
    stepHelp();
    stepBattery();
    stepBacklight();
    stepSleep();
    stepTimer();
    stepAnimation();
    delay(2);

}
