// ESP2_receiver_ap_full.ino
#include <WiFi.h>
#include <esp_now.h>
#include <WebServer.h>

#define RELAY_PIN 5

// SoftAP credentials
const char* ap_ssid = "Irrigation-ESP2";
const char* ap_pass = "12345678"; // min 8 chars

// If your relay module is active LOW (many modules are), set true.
// If relay turns ON when digitalWrite(RELAY_PIN, HIGH), set false.
const bool RELAY_ACTIVE_LOW = true;

WebServer server(80);

// mode: false = AUTO, true = MANUAL  (chose boolean for simplicity)
bool manualMode = false;

bool pumpState = false;       // logical state (true = ON, false = OFF)
int soilValue = 0;
int soilStatus = 0;   // 1 = DRY, 0 = WET

typedef struct {
  int soil;
  int status;
} Packet;

Packet incoming;

// helper to set relay pin correctly considering active-low/high
void setPumpHardware(bool on) {
  pumpState = on;
  if (RELAY_ACTIVE_LOW) {
    // active low: LOW = ON, HIGH = OFF
    digitalWrite(RELAY_PIN, on ? LOW : HIGH);
  } else {
    // active high: HIGH = ON, LOW = OFF
    digitalWrite(RELAY_PIN, on ? HIGH : LOW);
  }
}

// ESP-NOW receive callback
void onReceive(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  if (len != sizeof(incoming)) {
    Serial.print("Received unexpected len: ");
    Serial.println(len);
    return;
  }
  memcpy(&incoming, data, sizeof(incoming));
  soilValue = incoming.soil;
  soilStatus = incoming.status;

  Serial.print("Received soil: "); Serial.print(soilValue);
  Serial.print(" status: "); Serial.println(soilStatus ? "DRY" : "WET");

  // Auto control only if NOT manual
  if (!manualMode) {
    if (soilStatus == 1) {
      // DRY -> pump ON
      setPumpHardware(true);
    } else {
      // WET -> pump OFF
      setPumpHardware(false);
    }
  } else {
    Serial.println("Manual mode active - ignoring sensor for pump state.");
  }
}

// HTML + JS page: uses fetch to poll /status every 1s
String htmlPage() {
  String page =
  "<!doctype html><html><head><meta charset='utf-8'><title>Smart Irrigation</title>"
  "<meta name='viewport' content='width=device-width,initial-scale=1'/>"
  "<style>body{font-family:Arial;background:#f2f2f2;padding:18px} .box{max-width:480px;margin:auto;background:#fff;padding:18px;border-radius:10px;box-shadow:0 2px 8px rgba(0,0,0,0.05)} button{padding:10px 14px;margin:6px;font-size:15px}</style>"
  "</head><body><div class='box'>"
  "<h2>🌱 Smart Irrigation</h2>"
  "<p><b>Mode:</b> <span id='modeTxt'>--</span></p>"
  "<p><b>Soil Value:</b> <span id='soilVal'>--</span></p>"
  "<p><b>Soil Status:</b> <span id='soilStat'>--</span></p>"
  "<p><b>Pump:</b> <span id='pumpTxt'>--</span></p>"
  "<div style='margin-top:12px'><b>Mode Controls:</b><br>"
  "<button onclick=\"goAuto()\">AUTO Mode</button>"
  "<button onclick=\"goManual()\">MANUAL Mode</button></div>"
  "<div style='margin-top:12px'><b>Manual Controls:</b><br>"
  "<button onclick=\"pumpOn()\">Turn ON</button>"
  "<button onclick=\"pumpOff()\">Turn OFF</button></div>"
  "<p style='font-size:12px;color:gray;margin-top:12px'>Connect to SSID: <b>" + String(ap_ssid) + "</b> (password: " + String(ap_pass) + ") and open http://192.168.4.1</p>"
  "</div>"

  // JavaScript: poll /status, update DOM, and provide functions to call endpoints
  "<script>"
  "async function fetchStatus(){"
    "try{"
      "const r=await fetch('/status');"
      "const j=await r.json();"
      "document.getElementById('modeTxt').innerText = j.mode;"
      "document.getElementById('soilVal').innerText = j.soil;"
      "document.getElementById('soilStat').innerText = j.soilStatus;"
      "document.getElementById('pumpTxt').innerText = j.pump;"
    "}catch(e){ console.log('fetch status err',e); }"
  "}"
  "function goAuto(){ fetch('/auto').then(()=>setTimeout(fetchStatus,200)); }"
  "function goManual(){ fetch('/manual').then(()=>setTimeout(fetchStatus,200)); }"
  "function pumpOn(){ fetch('/on').then(()=>setTimeout(fetchStatus,200)); }"
  "function pumpOff(){ fetch('/off').then(()=>setTimeout(fetchStatus,200)); }"
  "setInterval(fetchStatus,1000);"
  "fetchStatus();"
  "</script>"

  "</body></html>";
  return page;
}

// HTTP handlers
void handleRoot() { server.send(200, "text/html", htmlPage()); }

// manual on/off always set manualMode true and change pump accordingly
void handleOn() {
  manualMode = true;
  setPumpHardware(true);
  server.sendHeader("Location", "/"); server.send(302, "text/plain", "");
}
void handleOff() {
  manualMode = true;
  setPumpHardware(false);
  server.sendHeader("Location", "/"); server.send(302, "text/plain", "");
}
void handleAuto() {
  manualMode = false;
  // apply last sensor reading immediately
  if (soilStatus == 1) setPumpHardware(true); else setPumpHardware(false);
  server.sendHeader("Location", "/"); server.send(302, "text/plain", "");
}
void handleManual() {
  manualMode = true;
  server.sendHeader("Location", "/"); server.send(302, "text/plain", "");
}

// JSON status endpoint used by the page
void handleStatus() {
  String modeStr = manualMode ? "MANUAL" : "AUTO";
  String pumpStr = pumpState ? "ON" : "OFF";
  String soilStr = soilStatus ? "DRY" : "WET";

  String json = "{";
  json += "\"mode\":\"" + modeStr + "\",";
  json += "\"soil\":" + String(soilValue) + ",";
  json += "\"soilStatus\":\"" + soilStr + "\",";
  json += "\"pump\":\"" + pumpStr + "\"";
  json += "}";
  server.send(200, "application/json", json);
}

void setup() {
  Serial.begin(115200);
  delay(100);

  pinMode(RELAY_PIN, OUTPUT);
  // default OFF at start
  if (RELAY_ACTIVE_LOW) digitalWrite(RELAY_PIN, HIGH); else digitalWrite(RELAY_PIN, LOW);
  pumpState = false;

  // WiFi mode: AP+STA (safe)
  WiFi.mode(WIFI_AP_STA);
  bool apok = WiFi.softAP(ap_ssid, ap_pass);
  if (!apok) {
    Serial.println("Failed to start AP!");
  } else {
    IPAddress myIP = WiFi.softAPIP();
    Serial.print("AP started. Connect to SSID: ");
    Serial.println(ap_ssid);
    Serial.print("AP IP: ");
    Serial.println(myIP); // typically 192.168.4.1
    Serial.print("ESP2 MAC: ");
    Serial.println(WiFi.softAPmacAddress()); // copy this MAC to ESP1 esp2MAC
  }

  // Web server routes
  server.on("/", handleRoot);
  server.on("/on", handleOn);
  server.on("/off", handleOff);
  server.on("/auto", handleAuto);
  server.on("/manual", handleManual);
  server.on("/status", handleStatus);
  server.begin();

  // ESP-NOW init
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW Init Failed!");
    while (true) delay(1000);
  }
  esp_now_register_recv_cb(onReceive);

  Serial.println("Setup complete.");
}

void loop() {
  server.handleClient();
}