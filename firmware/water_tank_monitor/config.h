/*
 * config.h - every setting you need to change lives in this one file.
 *
 * The values below are PLACEHOLDERS so the sketch compiles out of the box.
 * Fill in your own before you upload, and never commit real credentials to a
 * public repository.
 */

#ifndef CONFIG_H
#define CONFIG_H

// ---------------------------------------------------------------- WiFi
// 2.4 GHz networks only - the ESP32 cannot see 5 GHz.
#define WIFI_SSID       "YOUR_WIFI_NAME"
#define WIFI_PASSWORD   "YOUR_WIFI_PASSWORD"

// Name the board answers to on the local network: http://watertank.local
#define MDNS_HOSTNAME   "watertank"

// ---------------------------------------------------------------- Telegram
// Leave both empty ("") to turn Telegram alerts off.
// Bot token from @BotFather, chat id from https://api.telegram.org/bot<TOKEN>/getUpdates
#define TELEGRAM_BOT_TOKEN  ""
#define TELEGRAM_CHAT_ID    ""

// ---------------------------------------------------------------- Calibration
// Distance in cm from the sensor face to the WATER, measured with the tank
// empty (CAL_EMPTY_CM) and with the tank full (CAL_FULL_CM).
// CAL_EMPTY_CM must always be the BIGGER number.
// Use http://<esp32-ip>/api/raw to read these off.
#define CAL_EMPTY_CM    150.0f
#define CAL_FULL_CM      20.0f

// ---------------------------------------------------------------- Tank
// Only used for the litre estimate; percentage works without it.
#define TANK_CAPACITY_LITERS   500.0f

// Alert when the level falls to or below this percentage.
#define LOW_LEVEL_PERCENT      20.0f
// Clear the alert once the level is this many points above the threshold
// (stops it flapping when the water surface moves a little).
#define ALERT_CLEAR_MARGIN      5.0f
// While the tank stays low, repeat the Telegram message this often.
#define ALERT_REPEAT_MINUTES   60

// ---------------------------------------------------------------- Timing
#define SENSOR_SAMPLES       7     // readings per measurement (median is used)
#define READ_INTERVAL_MS     2000  // how often to measure

// ---------------------------------------------------------------- Pins
#define TRIG_PIN     5
#define ECHO_PIN     18
#define LED_PIN      4
#define BUZZER_PIN   16    // set to -1 if you did not wire a buzzer

#endif  // CONFIG_H
