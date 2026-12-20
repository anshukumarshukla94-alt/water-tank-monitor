/*
 * config.h - project settings that are safe to commit.
 *
 * WiFi and Telegram credentials are NOT in this file. They live in secrets.h,
 * which is gitignored. Make your own copy once:
 *
 *     cp secrets.example.h secrets.h
 *
 * then fill in the WiFi name/password and (optionally) the bot token there.
 */

#ifndef CONFIG_H
#define CONFIG_H

// ---------------------------------------------------------------- secrets
// WiFi name/password and the Telegram bot token/chat id come from secrets.h,
// which you create from secrets.example.h. It is never committed.
#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Missing secrets.h: copy firmware/water_tank_monitor/secrets.example.h to secrets.h and fill in your WiFi details. See README.md."
#endif

// Name the board answers to on the local network: http://watertank.local
#define MDNS_HOSTNAME   "watertank"

// ---------------------------------------------------------------- Telegram
// Telegram alerts are OFF by default. Set this to 1 only after you have put a
// real bot token and chat id in secrets.h and the board has synced its clock
// over NTP (see README). The code verifies Telegram's TLS certificate, so a
// wrong clock or a blocked NTP port shows up as an error in the Serial Monitor.
#define TELEGRAM_ENABLED   0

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
