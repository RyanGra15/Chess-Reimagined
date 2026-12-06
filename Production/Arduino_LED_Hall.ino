// ESP32: online chess engine bridge for the Mega board (button + OLED are on the Mega).
//   Receives:  FEN <id> <depth> <fen>
//   Sends:     BEST <id> <move> | ERR <id> <reason> | WIFI 1/0

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

const char* WIFI_SSID = "Hurts when IP";
const char* WIFI_PASS = "Cheyenneryan21#";
const char* API_URL   = "https://chess-api.com/v1";

#define MEGA_RX_PIN  16    // ESP32 RX2 <- Mega TX1 (through a 5V->3.3V divider)
#define MEGA_TX_PIN  17    // ESP32 TX2 -> Mega RX1

void sendLine(const String& s) { Serial2.print(s + "\n"); }

bool extractMove(const String& body, String& mv) {
  int k = body.indexOf("\"move\"");
  if (k < 0) return false;
  int c  = body.indexOf(':', k);
  if (c < 0) return false;
  int q1 = body.indexOf('"', c);
  if (q1 < 0) return false;
  int q2 = body.indexOf('"', q1 + 1);
  if (q2 < 0) return false;
  mv = body.substring(q1 + 1, q2);
  return mv.length() >= 4 && mv.length() <= 5;
}

bool askEngine(const String& fen, int depth, String& mv, String& err) {
  if (WiFi.status() != WL_CONNECTED) { err = "wifi"; return false; }
  WiFiClientSecure client;
  client.setInsecure();                          // skips certificate checking
  HTTPClient http;
  http.setConnectTimeout(4000);
  http.setTimeout(6000);
  if (!http.begin(client, API_URL)) { err = "begin"; return false; }
  http.addHeader("Content-Type", "application/json");
  String body = "{\"fen\":\"" + fen + "\",\"depth\":" + String(depth) + ",\"variants\":1}";
  int code = http.POST(body);
  if (code != 200) { err = "http" + String(code); http.end(); return false; }
  String resp = http.getString();
  http.end();
  if (!extractMove(resp, mv)) { err = "parse"; return false; }
  return true;
}

void handleLine(const String& l) {
  if (l.startsWith("FEN ")) {
    int s1 = l.indexOf(' ', 4);                        // end of id
    int s2 = (s1 > 0) ? l.indexOf(' ', s1 + 1) : -1;   // end of depth
    if (s1 < 0 || s2 < 0) { sendLine("ERR 0 format"); return; }
    String id  = l.substring(4, s1);
    int depth  = constrain(l.substring(s1 + 1, s2).toInt(), 1, 18);
    String fen = l.substring(s2 + 1);
    fen.trim();
    Serial.println("Ask d" + String(depth) + ": " + fen);

    String mv, err;
    bool ok = askEngine(fen, depth, mv, err);
    if (!ok) { delay(300); ok = askEngine(fen, depth, mv, err); }   // one retry
    if (ok) { sendLine("BEST " + id + " " + mv); Serial.println("BEST " + mv); }
    else    { sendLine("ERR "  + id + " " + err); Serial.println("ERR " + err); }
  } else {
    Serial.println("Mega: " + l);                // YOU / CPU / RESULT / NEWGAME log lines
  }
}

void setup() {
  Serial.begin(115200);
  Serial2.begin(115200, SERIAL_8N1, MEGA_RX_PIN, MEGA_TX_PIN);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
}

String line;

void loop() {
  static uint32_t lastTry = 0, nextStatus = 0;
  if (WiFi.status() != WL_CONNECTED && millis() - lastTry > 10000) {
    lastTry = millis();
    WiFi.reconnect();
  }
  if (millis() >= nextStatus) {                        // WiFi status for the OLED header
    nextStatus = millis() + 3000;
    sendLine(WiFi.status() == WL_CONNECTED ? "WIFI 1" : "WIFI 0");
  }
  while (Serial2.available()) {
    char c = Serial2.read();
    if (c == '\n') { line.trim(); if (line.length()) handleLine(line); line = ""; }
    else if (line.length() < 160) line += c;
  }
}
