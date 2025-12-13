// ESP1_sender.ino
#include <WiFi.h>
#include <esp_now.h>

#define SOIL_PIN 35

int dryLimit = 3000;
int wetLimit = 1500;

// ====== CHANGE THIS: set ESP2 MAC (from ESP2 Serial Monitor "ESP2 MAC: xx:xx:...") ======
uint8_t esp2MAC[] = {0x78, 0x1c, 0x3c, 0xca, 0x65, 0xac};  // example
// ======================================================================================

typedef struct {
  int soil;
  int status;   // 1 = DRY, 0 = WET
} Packet;

Packet data;

// New send callback signature for recent esp-idf/arduino cores
void OnDataSent(const wifi_tx_info_t *info, esp_now_send_status_t status) {
  Serial.print("Last Packet Send Status: ");
  Serial.println(status == ESP_NOW_SEND_SUCCESS ? "Success" : "Fail");
}

void setup() {
  Serial.begin(115200);
  delay(100);

  WiFi.mode(WIFI_STA); // ESP-NOW works with STA/AP; using STA here for sender
  Serial.print("ESP1 MAC: ");
  Serial.println(WiFi.macAddress());

  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW Init Failed!");
    while (true) delay(1000);
  }

  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, esp2MAC, 6);
  peer.channel = 0;
  peer.encrypt = false;
  if (esp_now_add_peer(&peer) != ESP_OK) {
    Serial.println("Failed to add peer");
  } else {
    Serial.println("Peer added");
  }

  esp_err_t cbres = esp_now_register_send_cb(OnDataSent);
  if (cbres != ESP_OK) {
    Serial.print("Register send cb failed: ");
    Serial.println(cbres);
  } else {
    Serial.println("Send callback registered");
  }
}

void loop() {
  int raw = analogRead(SOIL_PIN);
  data.soil = raw;
  data.status = (raw > dryLimit) ? 1 : 0;

  esp_err_t res = esp_now_send(esp2MAC, (uint8_t*)&data, sizeof(data));
  if (res != ESP_OK) {
    Serial.print("Send error: ");
    Serial.println(res);
  }

  Serial.print("Soil: ");
  Serial.print(raw);
  Serial.print(" | Status: ");
  Serial.println(data.status ? "DRY" : "WET");

  delay(800);
}
