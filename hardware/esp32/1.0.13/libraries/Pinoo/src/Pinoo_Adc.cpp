/**
 * @file Pinoo_Adc.cpp
 * @brief ESP32: keeps track of the ADC read resolution so analog modules always return 0-1023.
 *
 * Analog modules (LDR, potentiometer, soil moisture, water level, joystick, line tracker)
 * normalise readings to 10 bits through PINOO_ANALOG_READ. The ESP32 core has no way to ask
 * which resolution is active, and the old macro assumed 12 bits. If a sketch called
 * analogReadResolution(10) (Pinoo Studio and older Pinoo examples do), every module read
 * 0-255 instead of 0-1023: the light level never passed 25 %.
 *
 * The ESP32 core declares analogReadResolution() as a weak alias of __analogReadResolution(),
 * which is meant to be overridden. This override records the requested resolution and then
 * calls the core implementation, so the behaviour of analogRead() itself does not change.
 *
 * TR: ESP32'de analog okuma çözünürlüğünü takip eder; analog modüller her zaman 0-1023 verir.
 */

#include <Arduino.h>

#if defined(ARDUINO_ARCH_ESP32)

extern "C" void __analogReadResolution(uint8_t bits);

namespace Pinoo {
    uint8_t adcBits = 12;  // ESP32 core default
}

extern "C" void analogReadResolution(uint8_t bits) {
    if (bits >= 1 && bits <= 16) {
        Pinoo::adcBits = bits;  // same range the core accepts
    }
    __analogReadResolution(bits);
}

#endif
