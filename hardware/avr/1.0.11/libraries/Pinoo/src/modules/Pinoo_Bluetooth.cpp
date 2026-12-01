/**
 * @file Pinoo_Bluetooth.cpp
 * @brief Bluetooth source implementation.
 *
 * AVR boards (ONE / Shield / Bricky / Moto): a JDY-23 / HM-10 compatible module on the hardware Serial.
 * Pinoo ESP32: the ESP32's own Bluetooth (Bluetooth Classic, BluetoothSerial). Before this, the ESP32
 * build also used Serial, so everything went to the USB port instead of Bluetooth.
 * TR: ESP32'de kartın kendi Bluetooth'u kullanılır (telefonda "Pinoo ESP32" adıyla görünür).
 *
 * @author Semih Aydın <semih@mobilitysoftware.net>
 * @copyright Copyright (c) 2026 Pinoo Robotics & Mobility Software
 */

#include "Pinoo_Bluetooth.h"

#if defined(ARDUINO_ARCH_ESP32)
  #include <BluetoothSerial.h>
  static BluetoothSerial* pinooBt = nullptr;
  static Stream& pinooBtStream() {
      if (!pinooBt) {
          pinooBt = new BluetoothSerial();
      }
      return *pinooBt;
  }
#else
  static Stream& pinooBtStream() {
      return Serial;
  }
#endif

Pinoo_Bluetooth::Pinoo_Bluetooth() {}

void Pinoo_Bluetooth::begin(long baud) {
#if defined(ARDUINO_ARCH_ESP32)
    (void)baud;  // Bluetooth Classic has no baud rate
    pinooBtStream();
    pinooBt->begin("Pinoo ESP32");
#else
    Serial.begin(baud);
#endif
}

int Pinoo_Bluetooth::available() {
    return pinooBtStream().available();
}

int Pinoo_Bluetooth::read() {
    return pinooBtStream().read();
}

String Pinoo_Bluetooth::readString() {
    String str = pinooBtStream().readStringUntil('\n');
    str.trim();
    return str;
}

size_t Pinoo_Bluetooth::write(uint8_t val) {
    return pinooBtStream().write(val);
}

void Pinoo_Bluetooth::print(const char* str) {
    pinooBtStream().print(str);
}

void Pinoo_Bluetooth::print(const String& str) {
    pinooBtStream().print(str);
}

void Pinoo_Bluetooth::println(const String& str) {
    pinooBtStream().println(str);
}
