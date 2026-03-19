#include <ETH.h>
#include <SPI.h>
#include <NetworkServer.h>
#include <NetworkClient.h>
#include <WebServer.h>
#include <DHT.h>
#include <LiquidCrystal_I2C.h>

#define W5500_CS    5
#define W5500_SCK   18
#define W5500_MISO  19
#define W5500_MOSI  23
#define W5500_INT   -1

#define DHT_PIN     4
#define DHT_TYPE    DHT22
#define RELAY1      16
#define RELAY2      17
#define RELAY3      25
#define RELAY4      26

#define MODBUS_PORT 1234
#define HTTP_PORT   1111

DHT dht(DHT_PIN, DHT_TYPE);
LiquidCrystal_I2C lcd(0x27, 16, 2);
NetworkServer modbusServer(MODBUS_PORT);
WebServer httpServer(HTTP_PORT);

uint16_t holdingRegisters[10] = {0};
bool relayStates[4] = {false, false, false, false};
int relayPins[4] = {RELAY1, RELAY2, RELAY3, RELAY4};

unsigned long lastDHTRead = 0;
unsigned long lastLCDUpdate = 0;
int modbusClientCount = 0;
bool ethConnected = false;

void onEthEvent(arduino_event_id_t event) {
  switch (event) {
    case ARDUINO_EVENT_ETH_START:
      Serial.println("ETH started");
      break;
    case ARDUINO_EVENT_ETH_CONNECTED:
      Serial.println("ETH link up");
      break;
    case ARDUINO_EVENT_ETH_GOT_IP:
      Serial.print("IP: ");
      Serial.println(ETH.localIP());
      ethConnected = true;

      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("IP:");
      lcd.print(ETH.localIP());

      modbusServer.begin();
      Serial.print("Modbus TCP on port ");
      Serial.println(MODBUS_PORT);

      httpServer.on("/", handleRoot);
      httpServer.on("/relay", handleRelay);
      httpServer.begin();
      Serial.print("HTTP on port ");
      Serial.println(HTTP_PORT);

      Serial.println("Ready!");
      break;
    case ARDUINO_EVENT_ETH_DISCONNECTED:
      Serial.println("ETH link down");
      ethConnected = false;
      break;
    default:
      break;
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println("ESP32 OT Simulator starting...");

  for (int i = 0; i < 4; i++) {
    pinMode(relayPins[i], OUTPUT);
    digitalWrite(relayPins[i], HIGH);
  }

  dht.begin();

  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("OT-Sim Starting");
  lcd.setCursor(0, 1);
  lcd.print("ETH connecting..");

  Network.onEvent(onEthEvent);

  SPI.begin(W5500_SCK, W5500_MISO, W5500_MOSI, W5500_CS);
  ETH.begin(ETH_PHY_W5500, 1, W5500_CS, W5500_INT, -1, SPI, ETH_CLOCK_GPIO0_IN);
}

void loop() {
  if (millis() - lastDHTRead > 2000) {
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t)) holdingRegisters[0] = (uint16_t)(t * 10);
    if (!isnan(h)) holdingRegisters[1] = (uint16_t)(h * 10);

    uint16_t relayMask = 0;
    for (int i = 0; i < 4; i++) {
      if (relayStates[i]) relayMask |= (1 << i);
    }
    holdingRegisters[2] = relayMask;
    lastDHTRead = millis();
  }

  if (millis() - lastLCDUpdate > 3000) {
    lcd.setCursor(0, 0);
    lcd.print("T:");
    lcd.print(holdingRegisters[0] / 10.0, 1);
    lcd.print("C H:");
    lcd.print(holdingRegisters[1] / 10.0, 1);
    lcd.print("% ");

    lcd.setCursor(0, 1);
    lcd.print("R:");
    for (int i = 0; i < 4; i++) lcd.print(relayStates[i] ? "1" : "0");
    lcd.print(" MC:");
    lcd.print(modbusClientCount);
    lcd.print("  ");
    lastLCDUpdate = millis();
  }

  if (ethConnected) {
    handleModbusTCP();
    httpServer.handleClient();
  }
}

void handleModbusTCP() {
  NetworkClient client = modbusServer.accept();
  if (!client) return;

  modbusClientCount++;
  unsigned long timeout = millis() + 5000;

  while (client.connected() && millis() < timeout) {
    if (client.available() >= 12) {
      timeout = millis() + 5000;
      uint8_t req[256];
      int len = client.read(req, sizeof(req));
      if (len < 12) continue;

      uint8_t unitId = req[6];
      uint8_t funcCode = req[7];

      if (funcCode == 0x03) {
        uint16_t startAddr = (req[8] << 8) | req[9];
        uint16_t quantity = (req[10] << 8) | req[11];
        if (quantity > 10) quantity = 10;

        uint8_t resp[256];
        resp[0] = req[0]; resp[1] = req[1];
        resp[2] = 0; resp[3] = 0;
        uint16_t respLen = 3 + quantity * 2;
        resp[4] = respLen >> 8; resp[5] = respLen & 0xFF;
        resp[6] = unitId;
        resp[7] = funcCode;
        resp[8] = quantity * 2;

        for (int i = 0; i < quantity; i++) {
          uint16_t val = (startAddr + i < 10) ? holdingRegisters[startAddr + i] : 0;
          resp[9 + i*2] = val >> 8;
          resp[10 + i*2] = val & 0xFF;
        }
        client.write(resp, 9 + quantity * 2);

      } else if (funcCode == 0x01) {
        uint16_t startAddr = (req[8] << 8) | req[9];
        uint16_t quantity = (req[10] << 8) | req[11];

        uint8_t coilByte = 0;
        for (int i = 0; i < quantity && i < 4; i++) {
          if (relayStates[startAddr + i]) coilByte |= (1 << i);
        }

        uint8_t resp[16];
        resp[0] = req[0]; resp[1] = req[1];
        resp[2] = 0; resp[3] = 0;
        resp[4] = 0; resp[5] = 4;
        resp[6] = unitId;
        resp[7] = funcCode;
        resp[8] = 1;
        resp[9] = coilByte;
        client.write(resp, 10);

      } else if (funcCode == 0x05) {
        uint16_t coilAddr = (req[8] << 8) | req[9];
        uint16_t coilVal = (req[10] << 8) | req[11];

        if (coilAddr < 4) {
          relayStates[coilAddr] = (coilVal == 0xFF00);
          digitalWrite(relayPins[coilAddr], relayStates[coilAddr] ? LOW : HIGH);
        }
        client.write(req, len);

      } else if (funcCode == 0x2B) {
        // MEI - Read Device Identification (fc 0x2B / 0x0E)
        // Objects: 0x00=VendorName, 0x01=ProductCode, 0x02=MajorMinorRevision
        const char* vendorName = "ESP32-OT-Sim";
        const char* productCode = "ESP32-IoT-Controller";
        const char* revision = "1.0.0";
        uint8_t vLen = strlen(vendorName);
        uint8_t pLen = strlen(productCode);
        uint8_t rLen = strlen(revision);

        uint8_t resp[256];
        resp[0] = req[0]; resp[1] = req[1]; // trans ID
        resp[2] = 0; resp[3] = 0;           // protocol
        resp[6] = unitId;
        resp[7] = 0x2B;  // MEI
        resp[8] = 0x0E;  // MEI type
        resp[9] = 0x01;  // conformity level: basic
        resp[10] = 0x00; // more follows: no
        resp[11] = 0x00; // next object id
        resp[12] = 0x03; // number of objects

        int pos = 13;
        // Object 0x00: VendorName
        resp[pos++] = 0x00; resp[pos++] = vLen;
        memcpy(&resp[pos], vendorName, vLen); pos += vLen;
        // Object 0x01: ProductCode
        resp[pos++] = 0x01; resp[pos++] = pLen;
        memcpy(&resp[pos], productCode, pLen); pos += pLen;
        // Object 0x02: MajorMinorRevision
        resp[pos++] = 0x02; resp[pos++] = rLen;
        memcpy(&resp[pos], revision, rLen); pos += rLen;

        uint16_t respLen = pos - 6;
        resp[4] = respLen >> 8; resp[5] = respLen & 0xFF;
        client.write(resp, pos);

      } else if (funcCode == 0x11) {
        // Report Slave ID (fc 0x11)
        const char* slaveId = "ESP32-IoT-Controller-v1.0.0";
        uint8_t idLen = strlen(slaveId);

        uint8_t resp[256];
        resp[0] = req[0]; resp[1] = req[1]; // trans ID
        resp[2] = 0; resp[3] = 0;           // protocol
        resp[6] = unitId;
        resp[7] = 0x11;        // fc
        resp[8] = idLen + 2;   // byte count
        resp[9] = 0xFF;        // slave id (device specific)
        resp[10] = 0xFF;       // run indicator: ON
        memcpy(&resp[11], slaveId, idLen);

        uint16_t respLen = 5 + idLen;
        resp[4] = respLen >> 8; resp[5] = respLen & 0xFF;
        client.write(resp, 11 + idLen);

      } else {
        // Unsupported function code - send exception response
        uint8_t resp[12];
        resp[0] = req[0]; resp[1] = req[1];
        resp[2] = 0; resp[3] = 0;
        resp[4] = 0; resp[5] = 3;
        resp[6] = unitId;
        resp[7] = funcCode | 0x80; // error flag
        resp[8] = 0x01;            // illegal function
        client.write(resp, 9);
      }
    }
    delay(1);
  }
  client.stop();
}

void handleRoot() {
  String html = "<html><head><title>ESP32 OT Simulator</title>";
  html += "<meta http-equiv='refresh' content='5'>";
  html += "<style>body{font-family:monospace;margin:20px;}table{border-collapse:collapse;}td,th{border:1px solid #333;padding:8px;}</style></head><body>";
  html += "<h1>ESP32 OT Simulator</h1>";
  html += "<h2>Device Info</h2>";
  html += "<table><tr><td>Device</td><td>ESP32 DevKitC V4 WROOM-32D</td></tr>";
  html += "<tr><td>Firmware</td><td>OT-Sim v1.0.0</td></tr>";
  html += "<tr><td>MAC</td><td>" + ETH.macAddress() + "</td></tr>";
  html += "<tr><td>IP</td><td>" + ETH.localIP().toString() + "</td></tr></table>";
  html += "<h2>Sensors (DHT22)</h2>";
  html += "<table><tr><td>Temperature</td><td>" + String(holdingRegisters[0] / 10.0, 1) + " C</td></tr>";
  html += "<tr><td>Humidity</td><td>" + String(holdingRegisters[1] / 10.0, 1) + " %</td></tr></table>";
  html += "<h2>Relays</h2><table><tr><th>Relay</th><th>State</th><th>Action</th></tr>";
  for (int i = 0; i < 4; i++) {
    html += "<tr><td>Relay " + String(i+1) + "</td><td>" + String(relayStates[i] ? "ON" : "OFF") + "</td>";
    html += "<td><a href='/relay?ch=" + String(i) + "&state=" + String(relayStates[i] ? 0 : 1) + "'>" + String(relayStates[i] ? "Turn OFF" : "Turn ON") + "</a></td></tr>";
  }
  html += "</table>";
  html += "<h2>Modbus TCP</h2><p>Port " + String(MODBUS_PORT) + " | Connections: " + String(modbusClientCount) + "</p>";
  html += "</body></html>";
  httpServer.send(200, "text/html", html);
}

void handleRelay() {
  if (httpServer.hasArg("ch") && httpServer.hasArg("state")) {
    int ch = httpServer.arg("ch").toInt();
    int state = httpServer.arg("state").toInt();
    if (ch >= 0 && ch < 4) {
      relayStates[ch] = (state == 1);
      digitalWrite(relayPins[ch], relayStates[ch] ? LOW : HIGH);
    }
  }
  httpServer.sendHeader("Location", "/");
  httpServer.send(302, "text/plain", "Redirecting...");
}
