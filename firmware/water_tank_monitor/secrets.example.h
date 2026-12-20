/*
 * secrets.example.h - template for the settings that must never be committed.
 *
 * Copy this file to secrets.h in the same folder, then fill in your own values:
 *
 *     cp secrets.example.h secrets.h
 *
 * secrets.h is listed in .gitignore, so it stays on your computer and never
 * reaches GitHub. config.h includes it automatically once it exists.
 */

#ifndef SECRETS_H
#define SECRETS_H

// ---------------------------------------------------------------- WiFi
// 2.4 GHz networks only - the ESP32 cannot see 5 GHz.
#define WIFI_SSID       "YOUR_WIFI_NAME"
#define WIFI_PASSWORD   "YOUR_WIFI_PASSWORD"

// ---------------------------------------------------------------- Telegram
// Bot token from @BotFather, chat id from
// https://api.telegram.org/bot<TOKEN>/getUpdates
// Leave both empty ("") while you are not using Telegram. Telegram stays off
// until you set TELEGRAM_ENABLED to 1 in config.h.
#define TELEGRAM_BOT_TOKEN  ""
#define TELEGRAM_CHAT_ID    ""

#endif  // SECRETS_H
