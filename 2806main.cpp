// ==========================================
// Supernova M99 Pro (Greyp OEM) - CAN Controller
// Version: 1.0
// Features: Software-Automatik (Hysterese), Taster-Flankenerkennung (0x80)
// ==========================================
#include <Arduino.h>
#include <driver/twai.h>

// ESP32-C3 interner TWAI-Controller -> WCMCU-230 (SN65HVD230)
// GPIO21 (TWAI TX) -> CTX, GPIO20 (TWAI RX) <- CRX
// Die serielle Diagnose läuft über natives USB (siehe platformio.ini).
constexpr gpio_num_t CAN_TX_PIN = GPIO_NUM_21;
constexpr gpio_num_t CAN_RX_PIN = GPIO_NUM_20;
constexpr uint32_t BUTTON_STATUS_ID = 0x170;
constexpr uint32_t FRONT_LIGHT_ID = 0x167;
constexpr byte BUTTON_MASK = 0x80;

// Funktionsprototypen
void sendLightState(unsigned long now, bool heartbeatDue);
void handleLampStatus(const twai_message_t &message, unsigned long now);
bool sendCANFrame(uint32_t id, const byte *data, byte length);
void maintainCAN();
void printCANError();

unsigned long lastSendTime = 0;
unsigned long lastCANHealthCheck = 0;
bool canOperational = false;
bool canRecoveryStarted = false;
bool isDark = false;
int lightMode = 1; // 1: Standlicht, 2: Abblendlicht, 3: Fernlicht

// Timer für die automatische Lichterkennung (Hysterese-Verzögerung)
unsigned long lightTimerStart = 0;
bool isTimingLight = false;

// Taster Short/Long-Press Handling
unsigned long buttonPressStart = 0;
bool isLongPressHandled = false;
bool useSmartAuto = true; // ESP-Software-Automatik aktiv?

// Visuelles Feedback
unsigned long flickerStartTime = 0;
bool flickerActive = false;
unsigned long lastManualReleaseTime = 0; // Timer für Double-Click Erkennung
bool currentButtonState = false;

void setup() {
  delay(3000);
  Serial.begin(115200);
  Serial.println("\n\nSketch auf ESP32-C3 gestartet.\n");

  twai_general_config_t generalConfig =
      TWAI_GENERAL_CONFIG_DEFAULT(CAN_TX_PIN, CAN_RX_PIN, TWAI_MODE_NORMAL);
  generalConfig.rx_queue_len = 32;
  twai_timing_config_t timingConfig = TWAI_TIMING_CONFIG_500KBITS();
  twai_filter_config_t filterConfig = TWAI_FILTER_CONFIG_ACCEPT_ALL();

  if (twai_driver_install(&generalConfig, &timingConfig, &filterConfig) != ESP_OK) {
    Serial.println("TWAI-Treiber konnte nicht installiert werden.");
    return;
  }
  if (twai_start() != ESP_OK) {
    Serial.println("TWAI-Controller konnte nicht gestartet werden.");
    return;
  }
  canOperational = true;
  Serial.printf("TWAI aktiv: 500 kBit/s, TX GPIO%d, RX GPIO%d.\n",
                static_cast<int>(CAN_TX_PIN), static_cast<int>(CAN_RX_PIN));
}

void loop() {
  unsigned long currentMillis = millis();

  maintainCAN();
  if (!canOperational) return;

  // Mehrere Frames pro Durchlauf verarbeiten, damit kurze Tasterimpulse
  // auch bei laufendem CAN-Verkehr aus der Empfangsqueue gelesen werden.
  twai_message_t rxMessage = {};
  for (int count = 0; count < 32 && twai_receive(&rxMessage, 0) == ESP_OK; ++count) {
    if (rxMessage.identifier == BUTTON_STATUS_ID && !rxMessage.extd &&
        !rxMessage.rtr && rxMessage.data_length_code >= 1) {
      handleLampStatus(rxMessage, currentMillis);
      sendLightState(currentMillis, false);
    }
  }

  // Zyklisches Senden der CAN-Nachrichten alle 100ms (Heartbeat wichtig!)
  const bool heartbeatDue = currentMillis - lastSendTime >= 100;
  if (heartbeatDue) {
    lastSendTime = currentMillis;

    // Batterie-Status (falls die Lampe prüft, ob das Fahrrad an ist)
    byte batteryData[8] = {100, 0, 0, 0, 0, 0, 0, 0};
    sendCANFrame(0x402, batteryData, 8);

    // Geschwindigkeitssignal (30 km/h)
    byte speedData[8] = {0xB8, 0x0B, 0, 0, 0, 0, 0, 0};
    sendCANFrame(0x201, speedData, 8);

    // Bremslicht aus.
    const byte brakeData[8] = {};
    sendLightState(currentMillis, true);
    sendCANFrame(0x177, brakeData, 8);
  }
}

void handleLampStatus(const twai_message_t &message, unsigned long now) {
  if (message.data_length_code >= 2) {
    const byte sensorValue = message.data[1];
    if (sensorValue > 40 && isDark) {
      if (!isTimingLight) {
        isTimingLight = true;
        lightTimerStart = now;
      } else if (now - lightTimerStart >= 1000) {
        isDark = false;
        isTimingLight = false;
        if (lightMode == 3) lightMode = 2;
      }
    } else {
      isTimingLight = false;
    }

    if (sensorValue < 20 && !isDark) {
      isDark = true;
      if (lightMode == 1) lightMode = 2;
    }
  }

  const bool wasPressed = currentButtonState;
  currentButtonState = (message.data[0] & BUTTON_MASK) != 0;
  if (currentButtonState != wasPressed) {
    Serial.print(currentButtonState ? "RX 0x170: Taster gedrueckt, Byte 0 = 0x"
                                    : "RX 0x170: Taster losgelassen, Byte 0 = 0x");
    Serial.println(message.data[0], HEX);
  }

  if (currentButtonState) {
    if (!wasPressed) {
      buttonPressStart = now;
      isLongPressHandled = false;
    } else if (!isLongPressHandled && now - buttonPressStart >= 3000) {
      isLongPressHandled = true;
      useSmartAuto = !useSmartAuto;
      lightMode = useSmartAuto ? 1 : 2;
      flickerStartTime = now;
      flickerActive = true;
      Serial.println(useSmartAuto ? "SMART-AUTO AKTIVIERT" : "REIN MANUELLER MODUS");
    }
    return;
  }

  if (!wasPressed || isLongPressHandled) return;

  if (useSmartAuto) {
    if (isDark) lightMode = lightMode == 2 ? 3 : 2;
    else lightMode = lightMode == 1 ? 2 : 1;
  } else {
    if (now - lastManualReleaseTime < 500) {
      lightMode = 1;
      Serial.println("Manual: Double-Click -> Standlicht (1)");
    } else {
      lightMode = lightMode == 2 ? 3 : 2;
    }
    lastManualReleaseTime = now;
  }
}

void sendLightState(unsigned long now, bool heartbeatDue) {
  byte mode = lightMode;
  byte brightness = 4;
  const unsigned long flickerElapsed = now - flickerStartTime;
  if (flickerActive && flickerElapsed >= 600) flickerActive = false;
  if (flickerActive) {
    mode = ((600 - flickerElapsed) / 100) % 2 == 1 ? 3 : 0;
    brightness = mode == 3 ? 1 : 0;
  } else if (currentButtonState && !isLongPressHandled) {
    mode = 3;
    brightness = 1;
  } else if (useSmartAuto) {
    if (isDark) mode = lightMode == 3 ? 3 : 2;
    else mode = lightMode == 2 ? 2 : 1;
  } else if (mode == 3) {
    brightness = 1;
  }

  static byte lastMode = 0xFF;
  static byte lastBrightness = 0xFF;
  const bool changed = mode != lastMode || brightness != lastBrightness;
  if (!changed && !heartbeatDue) return;

  const byte frontLightData[8] = {mode, brightness};
  if (sendCANFrame(FRONT_LIGHT_ID, frontLightData, sizeof(frontLightData))) {
    if (changed) {
      Serial.printf("TX-Queue 0x167: %02X %02X 00 00 00 00 00 00\n", mode, brightness);
    }
    lastMode = mode;
    lastBrightness = brightness;
  } else if (heartbeatDue) {
    Serial.println("Fehler beim Einreihen des Frontlicht-Frames");
    printCANError();
  }
}

bool sendCANFrame(uint32_t id, const byte *data, byte length) {
  if (length > 8 || !canOperational) return false;

  twai_message_t message = {};
  message.identifier = id;
  message.data_length_code = length;
  memcpy(message.data, data, length);
  return twai_transmit(&message, pdMS_TO_TICKS(10)) == ESP_OK;
}

void maintainCAN() {
  unsigned long now = millis();
  if (now - lastCANHealthCheck < 100) return;
  lastCANHealthCheck = now;

  twai_status_info_t status = {};
  if (twai_get_status_info(&status) != ESP_OK) {
    canOperational = false;
    return;
  }

  if (status.state == TWAI_STATE_RUNNING) {
    canOperational = true;
    return;
  }

  canOperational = false;

  if (status.state == TWAI_STATE_BUS_OFF) {
    if (!canRecoveryStarted && twai_initiate_recovery() == ESP_OK) {
      canRecoveryStarted = true;
      Serial.println("TWAI Bus-Off: Wiederherstellung gestartet.");
    }
    return;
  }

  // Nach erfolgreicher Bus-Recovery wechselt der Treiber in STOPPED.
  // Er muss danach explizit erneut gestartet werden.
  if (status.state == TWAI_STATE_STOPPED && canRecoveryStarted) {
    if (twai_start() == ESP_OK) {
      canRecoveryStarted = false;
      canOperational = true;
      Serial.println("TWAI nach Bus-Off neu gestartet.");
    }
  }
}

void printCANError() {
  twai_status_info_t status = {};
  if (twai_get_status_info(&status) != ESP_OK) {
    Serial.println("TWAI-Fehlerstatus nicht verfügbar.");
    return;
  }

  Serial.print("TWAI-Status: ");
  Serial.print(status.state);
  Serial.print(", TX-Fehler: ");
  Serial.print(status.tx_error_counter);
  Serial.print(", RX-Fehler: ");
  Serial.print(status.rx_error_counter);
  Serial.print(", Bus-Fehler: ");
  Serial.println(status.bus_error_count);
}
