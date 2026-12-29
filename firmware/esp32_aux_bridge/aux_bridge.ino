// Optional ESP32-S3 Auxiliary Telemetry / XYZ Fixture Motion Bridge
// Note: Precision ADC metrology runs ONLY on the STM32G474 main controller.
#include <Arduino.h>

static const uint32_t BAUD_RATE = 115200;

void setup() {
    Serial.begin(BAUD_RATE);
    Serial.println("MAHDI_AUX_BRIDGE_V1 READY");
}

void loop() {
    if (Serial.available()) {
        String cmd = Serial.readStringUntil('\n');
        cmd.trim();
        if (cmd == "*IDN?") {
            Serial.println("MAHDI_ESP32S3_AUX,V1.0");
        } else {
            Serial.println("ERR:UNSUPPORTED_CMD");
        }
    }
    delay(5);
}
