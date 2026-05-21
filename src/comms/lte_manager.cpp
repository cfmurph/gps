#include "lte_manager.h"
#include "../../include/config.h"
#include "../../include/pins.h"
#include <ArduinoJson.h>
#include <esp_task_wdt.h>

// UART1 — wired to SIM7600
static HardwareSerial LteSerial(1);

// ---------------------------------------------------------------------------

LteManager::LteManager()
    : _modem(LteSerial),
      _gsmClient(_modem)
{}

// ---------------------------------------------------------------------------

bool LteManager::begin() {
    LteSerial.begin(LTE_BAUD, SERIAL_8N1, PIN_LTE_RX, PIN_LTE_TX);

    pinMode(PIN_LTE_PWR, OUTPUT);
    pinMode(PIN_LTE_RST, OUTPUT);
    digitalWrite(PIN_LTE_RST, HIGH);  // Deassert reset

    if (!_powerOn()) {
        Serial.println(F("[LTE] Modem power-on failed"));
        return false;
    }

    // Give the modem time to register
    Serial.println(F("[LTE] Waiting for network registration..."));
    if (!_modem.waitForNetwork(LTE_CONNECT_TIMEOUT_MS)) {
        Serial.println(F("[LTE] Network registration timeout"));
        return false;
    }

    return _connectBearer();
}

// ---------------------------------------------------------------------------

bool LteManager::isConnected() {
    return _modem.isNetworkConnected() && _modem.isGprsConnected();
}

// ---------------------------------------------------------------------------

bool LteManager::reconnect() {
    if (isConnected()) return true;

    Serial.println(F("[LTE] Attempting bearer reconnect..."));

    // Pat the watchdog: waitForNetwork can block for LTE_CONNECT_TIMEOUT_MS
    esp_task_wdt_reset();
    if (!_modem.isNetworkConnected()) {
        if (!_modem.waitForNetwork(LTE_CONNECT_TIMEOUT_MS)) return false;
    }
    esp_task_wdt_reset();

    return _connectBearer();
}

// ---------------------------------------------------------------------------

RetryResult LteManager::postRecord(const GPSRecord& rec) {
    if (!isConnected()) {
        if (!reconnect()) return RetryResult::TRANSIENT_FAIL;
    }

    // Serialise to JSON — use native numeric types to avoid String heap churn
    JsonDocument doc;
    doc["device_id"] = DEVICE_ID;
    doc["ts"]        = rec.timestamp;
    doc["lat"]       = rec.latitude;
    doc["lon"]       = rec.longitude;
    doc["alt_m"]     = rec.altitude_m;
    doc["speed_kmh"] = rec.speed_kmh;
    doc["heading"]   = rec.heading_deg;
    doc["hdop"]      = rec.hdop;
    doc["sats"]      = rec.satellites;
    doc["batt_pct"]  = rec.battery_pct;

    // Measure required size before serialising to catch truncation
    const size_t needed = measureJson(doc) + 1;
    if (needed > 512) {
        Serial.println(F("[LTE] JSON payload too large — discarding record"));
        return RetryResult::PERMANENT_FAIL;
    }
    char body[512];
    size_t written = serializeJson(doc, body, sizeof(body));
    if (written == 0 || written >= sizeof(body)) {
        Serial.println(F("[LTE] JSON serialisation failed"));
        return RetryResult::PERMANENT_FAIL;
    }

    // HttpClient constructor expects bare hostname (no scheme/path) + port
    HttpClient http(_gsmClient, SERVER_HOST, SERVER_PORT);
    http.setTimeout(HTTP_TIMEOUT_MS);
    http.connectionKeepAlive();

    // Pat WDT around the blocking POST; the full round-trip (reconnect + POST)
    // can exceed WATCHDOG_TIMEOUT_MS without these resets.
    esp_task_wdt_reset();
    int err = http.post(SERVER_PATH,
                        "application/json",
                        body);
    esp_task_wdt_reset();

    if (err != 0) {
        Serial.printf("[LTE] HTTP POST error: %d\n", err);
        http.stop();
        return RetryResult::TRANSIENT_FAIL;
    }

    int status = http.responseStatusCode();
    esp_task_wdt_reset();
    http.skipResponseHeaders();
    http.stop();

    Serial.printf("[LTE] HTTP status: %d\n", status);

    if (status >= 200 && status < 300) return RetryResult::SUCCESS;
    if (status >= 400 && status < 500) return RetryResult::PERMANENT_FAIL;
    return RetryResult::TRANSIENT_FAIL;
}

// ---------------------------------------------------------------------------

void LteManager::fillStatus(ModemStatus& out, uint8_t pendingRecords) {
    out.registered      = isConnected();
    out.pending_records = pendingRecords;

    // TinyGSM returns CSQ (AT+CSQ), not dBm. Convert per 3GPP TS 27.007:
    //   dBm = -113 + (csq * 2)  for CSQ 0–30
    //   CSQ 31 → -51 dBm (max)
    //   CSQ 99 → unknown
    const int csq = _modem.getSignalQuality();
    out.csq = static_cast<uint8_t>(csq);
    if (csq >= 0 && csq <= 31) {
        out.rssi_dbm = static_cast<int8_t>(-113 + csq * 2);
    } else {
        out.rssi_dbm = 0;  // unknown
    }
}

// ---------------------------------------------------------------------------

void LteManager::disconnectBearer() {
    Serial.println(F("[LTE] Dropping GPRS bearer (power save)"));
    _modem.gprsDisconnect();
}

// ---------------------------------------------------------------------------

void LteManager::shutdown() {
    Serial.println(F("[LTE] Shutting down modem"));
    _modem.gprsDisconnect();
    _modem.radioOff();
    _powerOff();
}

// ---------------------------------------------------------------------------

bool LteManager::_powerOn() {
    // SIM7600 requires a PWRKEY pulse of ≥500 ms to power on
    Serial.println(F("[LTE] Asserting PWRKEY"));
    digitalWrite(PIN_LTE_PWR, HIGH);
    delay(600);
    digitalWrite(PIN_LTE_PWR, LOW);
    delay(3000);  // Boot time

    return _modem.restart();  // Sends AT, checks echo
}

// ---------------------------------------------------------------------------

bool LteManager::_connectBearer() {
    if (!_modem.gprsConnect(LTE_APN, LTE_USER, LTE_PASS)) {
        Serial.println(F("[LTE] GPRS bearer connect failed"));
        return false;
    }
    Serial.printf("[LTE] Bearer connected. IP: %s\n",
                  _modem.localIP().toString().c_str());

    // Configure modem-side SSL (TLS 1.2) so HTTPS POSTs are encrypted.
    // TinyGsmClientSecure is not available for SIM7600 in TinyGSM v0.11.x;
    // instead the SIM7600 modem handles TLS natively via these AT commands.
    _modem.sendAT(GF("+CSSL=1"));       // Enable SSL context 1
    _modem.sendAT(GF("+CSSLCFG=\"sslversion\",1,4"));  // TLS 1.2
    _modem.sendAT(GF("+CSSLCFG=\"ignorertctime\",1,1")); // Allow if RTC unsynced

    return true;
}

// ---------------------------------------------------------------------------

void LteManager::_powerOff() {
    digitalWrite(PIN_LTE_PWR, HIGH);
    delay(600);
    digitalWrite(PIN_LTE_PWR, LOW);
}
