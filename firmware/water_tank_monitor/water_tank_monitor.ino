/*
 * ============================================================================
 *  Smart Water Tank Monitor - ESP32 + HC-SR04
 * ============================================================================
 *
 *  What it does
 *    - Pulses an HC-SR04 ultrasonic sensor mounted above the tank and times the
 *      echo to get the distance down to the water surface.
 *    - Converts that distance into a percentage of the tank, using two
 *      calibrated distances (empty and full).
 *    - Serves a small web page and a JSON API on the local network.
 *    - Sends a Telegram message, and beeps/lights an LED, when the tank is low.
 *
 *  Wiring (see README.md for the table and the divider diagram)
 *    HC-SR04 VCC  -> VIN (5V)        HC-SR04 TRIG -> GPIO 5
 *    HC-SR04 GND  -> GND             HC-SR04 ECHO -> GPIO 18 via 1k/2k divider
 *    LED (+220R)  -> GPIO 4          Buzzer +     -> GPIO 16
 *
 *  Settings
 *    config.h    - pins, calibration, timings (safe to commit)
 *    secrets.h   - WiFi name/password and Telegram bot token (gitignored;
 *                  copy secrets.example.h to secrets.h and fill it in)
 *    Telegram alerts are off until TELEGRAM_ENABLED is set to 1 in config.h,
 *    and are then sent over HTTPS with the server certificate verified.
 *
 *  Libraries: none beyond what the ESP32 board package installs.
 *  Compiles with esp32 board package 4.0.0 in Arduino IDE 2.x: about 79% of the
 *  default app partition, so if you add libraries switch Tools > Partition
 *  Scheme to "Huge APP (3MB No OTA/1MB SPIFFS)".
 * ============================================================================
 */

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

#include "config.h"

WebServer server(80);

// ---------------------------------------------------------------- state
float         g_distanceCm  = -1.0f;   // raw sensor distance to the water, cm
float         g_waterCm     = -1.0f;   // water height above the tank floor, cm
float         g_percent     = -1.0f;   // 0..100, or -1 when the sensor failed
float         g_liters      = 0.0f;    // rough litres left
bool          g_low         = false;   // below the threshold right now
bool          g_alertSent   = false;   // alert latched until the tank recovers
unsigned long g_lastAlertMs = 0;
unsigned long g_lastReadMs  = 0;
unsigned long g_bootMs      = 0;

// ============================================================ sensor
// One ultrasonic ping. Returns cm, or -1 if no echo came back.
float readDistanceOnce() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(3);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);              // 10 us pulse starts the measurement
  digitalWrite(TRIG_PIN, LOW);

  // Echo stays high for the round-trip flight time. 30 ms timeout is ~5 m.
  unsigned long us = pulseIn(ECHO_PIN, HIGH, 30000UL);
  if (us == 0) return -1.0f;

  // Sound travels ~343 m/s, i.e. 58 us per cm for the round trip.
  return us / 58.0f;
}

// Median of SENSOR_SAMPLES pings. The median throws away the odd wild reading
// caused by a ripple or a bit of foam, which a plain average would keep.
float readDistanceMedian() {
  float s[SENSOR_SAMPLES];
  int   n = 0;

  for (int i = 0; i < SENSOR_SAMPLES; i++) {
    float d = readDistanceOnce();
    if (d >= 2.0f && d <= 400.0f) s[n++] = d;   // 2 cm is the sensor's dead zone
    delay(30);
  }
  if (n == 0) return -1.0f;

  for (int i = 1; i < n; i++) {                 // insertion sort, n is tiny
    float key = s[i];
    int   j   = i - 1;
    while (j >= 0 && s[j] > key) { s[j + 1] = s[j]; j--; }
    s[j + 1] = key;
  }
  return s[n / 2];
}

// Distance -> percentage, linearly between the two calibrated distances.
// Empty tank gives CAL_EMPTY_CM (0 %), full tank gives CAL_FULL_CM (100 %).
float distanceToPercent(float d) {
  if (d < 0) return -1.0f;
  float span = CAL_EMPTY_CM - CAL_FULL_CM;
  if (span < 1.0f) return -1.0f;                // calibration not set up yet

  float p = (CAL_EMPTY_CM - d) / span * 100.0f;
  if (p < 0.0f)   p = 0.0f;
  if (p > 100.0f) p = 100.0f;
  return p;
}

// ============================================================ telegram
String urlEncode(const String &s) {
  String out;
  char   buf[4];
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += c;
    } else if (c == ' ') {
      out += "%20";
    } else {
      snprintf(buf, sizeof(buf), "%%%02X", (unsigned char)c);
      out += buf;
    }
  }
  return out;
}

#if TELEGRAM_ENABLED
// The certificates api.telegram.org is served with: the GoDaddy TLS Root CA R1
// (which signs the intermediate the server sends) and the Go Daddy G2 root that
// anchors it. Pinning the root is what makes the TLS check real - no
// setInsecure(), so a man-in-the-middle cannot read the bot token.
// Valid until 2037. If Telegram ever changes CA, the Serial Monitor prints
// "certificate verify failed" and this block needs the new root.
const char TELEGRAM_ROOT_CA[] PROGMEM = R"PEM(
-----BEGIN CERTIFICATE-----
MIIFhjCCBG6gAwIBAgIRAJDebH+ztQs8BhdyT8E0Aq0wDQYJKoZIhvcNAQELBQAw
gYMxCzAJBgNVBAYTAlVTMRAwDgYDVQQIEwdBcml6b25hMRMwEQYDVQQHEwpTY290
dHNkYWxlMRowGAYDVQQKExFHb0RhZGR5LmNvbSwgSW5jLjExMC8GA1UEAxMoR28g
RGFkZHkgUm9vdCBDZXJ0aWZpY2F0ZSBBdXRob3JpdHkgLSBHMjAeFw0yNTA5MjQx
MjAwMDBaFw0zNzEyMzEyMzU5NTlaMEYxCzAJBgNVBAYTAlVTMRQwEgYDVQQKEwtH
b0RhZGR5LmNvbTEhMB8GA1UEAxMYR29EYWRkeSBUTFMgUm9vdCBDQSAtIFIxMIIC
IjANBgkqhkiG9w0BAQEFAAOCAg8AMIICCgKCAgEAwutyndeeSeRO9j0jUjOxADwr
++nlMlGJiwJlYyK1fEYf7IPX50+4LmdXO7oEuVdZnx/sTtyzuUYFR7KB5vYKysRL
HW4W0HxHclHhQ4Aw0T8quVgXAcHJ0XUmFy20wQSSiMGq30h/4qzwajYF7isgCPj3
nIXMCsA9zwDHaTIaCp/1KXRLVJRvGS681Giaxve42D6txJaDjNRWLFCKMhmbYAgH
E1b2DNqCGzp2eiDquCrAFgqTtY2Fk58BOSr8YdT2CWeaKIwx4U8raSqj1g1aTXs3
MRiasGnoQsnAzCG66lcuJ+ag4AvZrG+Q7VyLrpYoHE8Hk4+DLlZ92FinuXYDPx30
wMpYJjA9OlGPB/jUCAYqGvAyMQn4f+0b7C7u9YfQGT4F+XaAG03IaO85sYkcyAm6
w8BINtZOEFrDg+sDqwpM09pAJi1UJiLqH8lcHf0/aKVOLF4L2GIQWY+TCmWCN/+3
/sK8XpegJEgWRTa9Rg3lZD26kthFMxkhWsc7Ec5zF6+9sPaNK4jPZnJ1ZZ3BLOhB
vyDn9uaF+tfAs+UIBmGHH4TmWMz84uWRrJKiLfmYYTgxU5+V33gnubXVR5jvq3jd
EgZbQcXt/CbnnoLe2F3vRFncpbBKI4ElAbMMzONj5HneQmdSWM9KVKoN6ZQTV+wb
t684+CtlJdzys/ZZMDECAwEAAaOCAS8wggErMA4GA1UdDwEB/wQEAwIBhjATBgNV
HSUEDDAKBggrBgEFBQcDATAPBgNVHRMBAf8EBTADAQH/MB0GA1UdDgQWBBTsUhGV
cHMZyN7KSEOXSxw1JCJDUDAfBgNVHSMEGDAWgBQ6moUHEGcotu/2vQVBbiDBlNoP
3jBUBggrBgEFBQcBAQRIMEYwRAYIKwYBBQUHMAKGOGh0dHA6Ly9jZXJ0aWZpY2F0
ZXMuZ29kYWRkeS5jb20vcmVwb3NpdG9yeS9nZHJvb3QtZzIuY3J0MCYGA1UdIAQf
MB0wCAYGZ4EMAQIBMAgGBmeBDAECAjAHBgVngQwBATA1BgNVHR8ELjAsMCqgKKAm
hiRodHRwOi8vY3JsLmdvZGFkZHkuY29tL2dkcm9vdC1nMi5jcmwwDQYJKoZIhvcN
AQELBQADggEBAEhbCwX1uaC5L9mJ+D6X4P/VH6Q2+zfX+dXnEBNNoE/xqboBmdFg
4SPi0+cRl1DBGELmn7L3wXdzuTh+e4bHIgvbzoZL8UJjQbTfE5w/EUU9tn0vsPxh
MgN2uWpme0gEGNTwUoX9D36vh1cDardevHaSbNYXRPR40Hrv5dHgoP0FVeaCZ09u
q2mtRVg6PSIQE5ycT2gPrbFxfo+lF/zxCy6BXkf46toy8AVz30rAYkVBNSqGANO0
rAeYLisohAJC59e+sjjxyFL9i8iYuD1PjUUYTNtQPPeOQKAhAmEphJ0iWPt98lrI
NaewsVVCcxYIgvifrn/Ptta4PPW7Z35c+Yc=
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIDxTCCAq2gAwIBAgIBADANBgkqhkiG9w0BAQsFADCBgzELMAkGA1UEBhMCVVMx
EDAOBgNVBAgTB0FyaXpvbmExEzARBgNVBAcTClNjb3R0c2RhbGUxGjAYBgNVBAoT
EUdvRGFkZHkuY29tLCBJbmMuMTEwLwYDVQQDEyhHbyBEYWRkeSBSb290IENlcnRp
ZmljYXRlIEF1dGhvcml0eSAtIEcyMB4XDTA5MDkwMTAwMDAwMFoXDTM3MTIzMTIz
NTk1OVowgYMxCzAJBgNVBAYTAlVTMRAwDgYDVQQIEwdBcml6b25hMRMwEQYDVQQH
EwpTY290dHNkYWxlMRowGAYDVQQKExFHb0RhZGR5LmNvbSwgSW5jLjExMC8GA1UE
AxMoR28gRGFkZHkgUm9vdCBDZXJ0aWZpY2F0ZSBBdXRob3JpdHkgLSBHMjCCASIw
DQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBAL9xYgjx+lk09xvJGKP3gElY6SKD
E6bFIEMBO4Tx5oVJnyfq9oQbTqC023CYxzIBsQU+B07u9PpPL1kwIuerGVZr4oAH
/PMWdYA5UXvl+TW2dE6pjYIT5LY/qQOD+qK+ihVqf94Lw7YZFAXK6sOoBJQ7Rnwy
DfMAZiLIjWltNowRGLfTshxgtDj6AozO091GB94KPutdfMh8+7ArU6SSYmlRJQVh
GkSBjCypQ5Yj36w6gZoOKcUcqeldHraenjAKOc7xiID7S13MMuyFYkMlNAJWJwGR
tDtwKj9useiciAF9n9T521NtYJ2/LOdYq7hfRvzOxBsDPAnrSTFcaUaz4EcCAwEA
AaNCMEAwDwYDVR0TAQH/BAUwAwEB/zAOBgNVHQ8BAf8EBAMCAQYwHQYDVR0OBBYE
FDqahQcQZyi27/a9BUFuIMGU2g/eMA0GCSqGSIb3DQEBCwUAA4IBAQCZ21151fmX
WWcDYfF+OwYxdS2hII5PZYe096acvNjpL9DbWu7PdIxztDhC2gV7+AJ1uP2lsdeu
9tfeE8tTEH6KRtGX+rcuKxGrkLAngPnon1rpN5+r5N9ss4UXnT3ZJE95kTXWXwTr
gIOrmgIttRD02JDHBHNA7XIloKmf7J6raBKZV8aPEjoJpL1E/QYVN8Gb5DKj7Tjo
2GTzLH4U/ALqn83/B2gX2yKQOC16jdFU8WnjXzPKej17CuPKf1855eJ1usV2GDPO
LPAvTK33sefOT6jEm0pUBsV/fdUID+Ic/n4XuKxe9tQWskMJDE32p2u0mYRlynqI
4uJEvlz36hz1
-----END CERTIFICATE-----
)PEM";
#endif

// TLS checks the server's certificate against the clock, so the board needs the
// right time before the first message. Called from setup() when Telegram is on.
void syncClock() {
  configTime(0, 0, "pool.ntp.org", "time.google.com");
  Serial.print("[time] waiting for NTP");
  unsigned long start = millis();
  while (time(nullptr) < 1700000000UL && millis() - start < 15000UL) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  if (time(nullptr) < 1700000000UL) {
    Serial.println("[time] no NTP reply - certificate checks will fail. "
                   "Allow outbound UDP 123 or set the time another way.");
  } else {
    Serial.printf("[time] clock ok (%lu)\n", (unsigned long)time(nullptr));
  }
}

// Fire-and-forget Telegram message.
//   TELEGRAM_ENABLED 0 (default): does nothing at all.
//   TELEGRAM_ENABLED 1: sends over HTTPS with the certificate verified.
void sendTelegram(const String &text) {
#if TELEGRAM_ENABLED
  if (strlen(TELEGRAM_BOT_TOKEN) == 0 || strlen(TELEGRAM_CHAT_ID) == 0) {
    Serial.println("[telegram] enabled but secrets.h has no token/chat id, skipping");
    return;
  }
  if (WiFi.status() != WL_CONNECTED) return;
  if (time(nullptr) < 1700000000UL) {
    Serial.println("[telegram] clock not set yet - skipping, TLS cannot be verified");
    return;
  }

  WiFiClientSecure client;
  client.setCACert(TELEGRAM_ROOT_CA);   // verify the certificate, do not trust blindly
  client.setTimeout(10);

  HTTPClient https;
  String url = String("https://api.telegram.org/bot") + TELEGRAM_BOT_TOKEN + "/sendMessage";
  if (!https.begin(client, url)) {
    Serial.println("[telegram] begin failed");
    return;
  }
  https.addHeader("Content-Type", "application/x-www-form-urlencoded");

  String body = String("chat_id=") + TELEGRAM_CHAT_ID +
                "&text=" + urlEncode(text);

  int code = https.POST(body);
  if (code <= 0) {
    Serial.printf("[telegram] failed (%d) - certificate or network problem\n", code);
  } else {
    Serial.printf("[telegram] HTTP %d\n", code);
  }
  https.end();
#else
  (void)text;   // Telegram alerts are off; see TELEGRAM_ENABLED in config.h
#endif
}

// ============================================================ alerts
void evaluateAlert() {
  if (g_percent < 0) return;                    // no reading, nothing to judge

  if (!g_alertSent && g_percent <= LOW_LEVEL_PERCENT) {
    // First time it drops below the line.
    g_alertSent   = true;
    g_lastAlertMs = millis();

    char msg[220];
    snprintf(msg, sizeof(msg),
             "Water tank LOW: %.0f%% left (~%.0f L of %.0f L). Water depth %.0f cm.",
             g_percent, g_liters, (float)TANK_CAPACITY_LITERS, g_waterCm);
    sendTelegram(msg);

  } else if (g_alertSent && g_percent > LOW_LEVEL_PERCENT + ALERT_CLEAR_MARGIN) {
    // Recovered. Unlatch so the next drop alerts again.
    g_alertSent = false;
    sendTelegram("Water tank is above the low-level mark again.");

  } else if (g_alertSent &&
             millis() - g_lastAlertMs > (unsigned long)ALERT_REPEAT_MINUTES * 60000UL) {
    // Still low, remind at the configured interval.
    g_lastAlertMs = millis();
    char msg[220];
    snprintf(msg, sizeof(msg),
             "Still low: water tank at %.0f%% (~%.0f L left).", g_percent, g_liters);
    sendTelegram(msg);
  }
}

// LED on and buzzer beeping while the tank is low. Non-blocking on purpose.
void updateIndicators() {
  if (LED_PIN >= 0) digitalWrite(LED_PIN, g_low ? HIGH : LOW);

  if (BUZZER_PIN >= 0) {
    if (g_low) {
      // 150 ms beep every 5 s - audible, not annoying.
      digitalWrite(BUZZER_PIN, (millis() % 5000UL) < 150UL ? HIGH : LOW);
    } else {
      digitalWrite(BUZZER_PIN, LOW);
    }
  }
}

// ============================================================ web server
void addCorsHeaders() {
  // Lets a dashboard opened as a local file (http://localhost or file://) read
  // the API from a different origin.
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
  server.sendHeader("Cache-Control", "no-store");
}

void handleOptions() {
  addCorsHeaders();
  server.send(204);
}

void handleLevel() {
  char json[320];
  snprintf(json, sizeof(json),
           "{\"percent\":%.1f,\"distance_cm\":%.1f,\"water_cm\":%.1f,"
           "\"liters\":%.1f,\"capacity_liters\":%.0f,\"low\":%s,"
           "\"low_threshold\":%.0f,\"rssi\":%d,\"uptime_s\":%lu}",
           g_percent, g_distanceCm, g_waterCm,
           g_liters, (float)TANK_CAPACITY_LITERS,
           g_low ? "true" : "false",
           (float)LOW_LEVEL_PERCENT,
           WiFi.RSSI(),
           (millis() - g_bootMs) / 1000UL);

  addCorsHeaders();
  server.send(200, "application/json", json);
}

// Ten raw readings, for calibration. Open this in a browser and read the
// middle value with the tank empty, then again with the tank full.
void handleRaw() {
  String out = "{\"samples\":[";
  for (int i = 0; i < 10; i++) {
    float d = readDistanceOnce();
    if (i) out += ",";
    out += String(d, 1);
    delay(60);
  }
  out += "],\"unit\":\"cm\",\"note\":\"distance from sensor to water\"}";

  addCorsHeaders();
  server.send(200, "application/json", out);
}

// A small built-in page, so a phone on the same WiFi needs no other file.
const char INDEX_HTML[] PROGMEM = R"HTML(
<!doctype html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Water Tank</title>
<style>
 :root{color-scheme:dark}
 body{margin:0;min-height:100vh;display:grid;place-items:center;background:#0b1220;color:#e6edf7;
      font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
 .card{width:min(92vw,380px);background:#131c2e;border:1px solid #22304a;border-radius:18px;padding:22px}
 h1{font-size:15px;letter-spacing:.14em;text-transform:uppercase;color:#8aa0c0;margin:0 0 18px}
 .big{font-size:64px;font-weight:700;line-height:1;font-variant-numeric:tabular-nums}
 .big small{font-size:22px;color:#8aa0c0;margin-left:4px}
 .bar{height:14px;border-radius:7px;background:#1c2740;margin:18px 0 10px;overflow:hidden}
 .fill{height:100%;width:0;border-radius:7px;background:linear-gradient(90deg,#1e7f8c,#37d4c4);transition:width .6s}
 .row{display:flex;justify-content:space-between;font-size:13px;color:#8aa0c0;margin-top:6px}
 .low{color:#ff8f6b;font-weight:600}
</style></head>
<body><div class="card">
  <h1>Water tank</h1>
  <div class="big"><span id="p">--</span><small>%</small></div>
  <div class="bar"><div class="fill" id="f"></div></div>
  <div class="row"><span id="l">-- L</span><span id="s">connecting</span></div>
  <div class="row"><span id="d">--</span><span id="u">--</span></div>
</div>
<script>
async function tick(){
  try{
    const r = await fetch('/api/level',{cache:'no-store'});
    const j = await r.json();
    const pct = j.percent < 0 ? 0 : j.percent;
    document.getElementById('p').textContent = j.percent < 0 ? '--' : pct.toFixed(0);
    document.getElementById('f').style.width = pct + '%';
    document.getElementById('l').textContent = j.liters.toFixed(0) + ' L of ' + j.capacity_liters + ' L';
    const s = document.getElementById('s');
    s.textContent = j.percent < 0 ? 'sensor error' : (j.low ? 'LOW' : 'OK');
    s.className = j.low ? 'low' : '';
    document.getElementById('d').textContent = 'depth ' + (j.water_cm < 0 ? '--' : j.water_cm.toFixed(0)) + ' cm';
    document.getElementById('u').textContent = j.rssi + ' dBm';
  }catch(e){
    document.getElementById('s').textContent = 'offline';
  }
}
tick(); setInterval(tick, 2000);
</script></body></html>
)HTML";

// ============================================================ setup
void connectWiFi() {
  Serial.printf("[wifi] connecting to %s", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(MDNS_HOSTNAME);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000UL) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("[wifi] connected, IP: ");
    Serial.println(WiFi.localIP());
    Serial.printf("[wifi] open http://%s/ or http://%s.local/\n",
                  WiFi.localIP().toString().c_str(), MDNS_HOSTNAME);
  } else {
    Serial.println("[wifi] failed - check the SSID/password (2.4 GHz only). Restarting in 10 s.");
    delay(10000);
    ESP.restart();
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n=== Smart Water Tank Monitor ===");
  g_bootMs = millis();

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  if (LED_PIN >= 0)    pinMode(LED_PIN, OUTPUT);
  if (BUZZER_PIN >= 0) pinMode(BUZZER_PIN, OUTPUT);

  connectWiFi();

#if TELEGRAM_ENABLED
  syncClock();   // TLS certificate checks need the real time
#endif

  if (MDNS.begin(MDNS_HOSTNAME)) {
    Serial.printf("[mdns] http://%s.local/\n", MDNS_HOSTNAME);
  }

  server.on("/",              HTTP_GET,     handleRoot);
  server.on("/api/level",     HTTP_GET,     handleLevel);
  server.on("/api/raw",       HTTP_GET,     handleRaw);
  server.on("/api/level",     HTTP_OPTIONS, handleOptions);
  server.on("/api/raw",       HTTP_OPTIONS, handleOptions);
  server.onNotFound([]() {
    addCorsHeaders();
    server.send(404, "application/json", "{\"error\":\"not found\"}");
  });
  server.begin();
  Serial.println("[http] server started on port 80");

  // First measurement right away so the page has something to show.
  g_lastReadMs = millis() - READ_INTERVAL_MS;
}

void handleRoot() {
  addCorsHeaders();
  server.send_P(200, "text/html", INDEX_HTML);
}

// ============================================================ loop
void loop() {
  server.handleClient();   // answer requests first

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[wifi] lost, reconnecting...");
    WiFi.disconnect();
    connectWiFi();
    return;
  }

  unsigned long now = millis();
  if (now - g_lastReadMs >= READ_INTERVAL_MS) {
    g_lastReadMs = now;

    float d = readDistanceMedian();

    if (d < 0) {
      Serial.println("[sensor] no echo - check wiring and that the sensor has 5V");
      g_distanceCm = -1.0f;
      g_percent    = -1.0f;
      g_waterCm    = -1.0f;
      g_liters     = 0.0f;
      g_low        = false;
    } else {
      g_distanceCm = d;
      g_percent    = distanceToPercent(d);
      g_waterCm    = CAL_EMPTY_CM - d;
      g_liters     = g_percent < 0 ? 0.0f : g_percent / 100.0f * TANK_CAPACITY_LITERS;
      g_low        = (g_percent >= 0 && g_percent <= LOW_LEVEL_PERCENT);

      Serial.printf("[sensor] %.1f cm  ->  %.1f %%  (%.0f L)  %s\n",
                    g_distanceCm, g_percent, g_liters, g_low ? "LOW" : "ok");
    }

    evaluateAlert();
  }

  updateIndicators();
  server.handleClient();   // keep serving while the sensor is idle
}
