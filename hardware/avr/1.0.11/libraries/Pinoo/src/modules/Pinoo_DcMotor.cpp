/**
 * @file Pinoo_DcMotor.cpp
 * @brief DC Motor module source implementation.
 * 
 * @author Semih Aydın <semih@mobilitysoftware.net>
 * @copyright Copyright (c) 2026 Pinoo Robotics & Mobility Software
 */

#include "Pinoo_DcMotor.h"

#if defined(PINOO_BOARD_MOTO)
// Pinoo_Config.h (included via Pinoo_DcMotor.h) has already resolved
// ARDUINO_PINOO_MOTO → PINOO_BOARD_MOTO. Safe to include driver here.
#include "../boards/Pinoo_MOTO_PCA9685.h"
#endif

Pinoo_DcMotor::Pinoo_DcMotor(MotorChannel channel) {
#if defined(PINOO_BOARD_MOTO)
    _isRight = false;
    // _in1 = yön (direction) pini  → IN1 (LOW = ileri, HIGH = geri)
    // _in2 = hız (speed)    pini  → IN2 (PWM duty cycle)
    // _in1 = direction pin → IN1 (LOW = forward, HIGH = backward)
    // _in2 = speed pin     → IN2 (PWM duty cycle)
    switch (channel) {
        case MOTOR1:
        case LEFT_MOTOR:  _in1 = 0;  _in2 = 1;  break;
        case MOTOR2:
        case RIGHT_MOTOR: _in1 = 2;  _in2 = 3;  break;
        case MOTOR3:      _in1 = 4;  _in2 = 5;  break;
        case MOTOR4:      _in1 = 6;  _in2 = 7;  break;
        case MOTOR5:      _in1 = 8;  _in2 = 9;  break;
        case MOTOR6:      _in1 = 10; _in2 = 11; break;
        case MOTOR7:      _in1 = 12; _in2 = 13; break;
        case MOTOR8:      _in1 = 14; _in2 = 15; break;
        default:          _in1 = 0;  _in2 = 1;  break;
    }
#elif defined(PINOO_BOARD_ESP32)
    // Pinoo ESP32 has two on-board motor outputs (L293D). LEFT_MOTOR / MOTOR1 is Motor 1,
    // every other channel is Motor 2. Before this, the ONE pin numbers below (10, 11, 5, 6)
    // were used here too: GPIO 10/11 are the ESP32 flash pins, so the board crashed.
    _isRight = false;  // same wiring as Pinoo_DcMotor(PINOO_ESP32_MOTORx_A, PINOO_ESP32_MOTORx_B)
    if (channel == LEFT_MOTOR || channel == MOTOR1) {
        _in1 = PINOO_ESP32_MOTOR1_A;
        _in2 = PINOO_ESP32_MOTOR1_B;
    } else {
        _in1 = PINOO_ESP32_MOTOR2_A;
        _in2 = PINOO_ESP32_MOTOR2_B;
    }
#else
    if (channel == LEFT_MOTOR) {
        _in1 = 11;
        _in2 = 10;
        _isRight = false;
    } else {
        _in1 = 5;
        _in2 = 6;
        _isRight = true;
    }
#endif
}

Pinoo_DcMotor::Pinoo_DcMotor(uint8_t in1, uint8_t in2) 
    : _in1(in1), _in2(in2), _isRight(false) {}

void Pinoo_DcMotor::begin() {
#if defined(PINOO_BOARD_MOTO)
    PinooMotoDriver::begin();
    stop();
#else
    pinMode(_in1, OUTPUT);
    pinMode(_in2, OUTPUT);
    stop();
#endif
}

void Pinoo_DcMotor::setSpeed(int speed) {
    speed = constrain(speed, -255, 255);

    if (speed == 0) {
        stop();
        return;
    }

#if defined(PINOO_BOARD_MOTO)
    // TB6612FNG H-bridge logic (verified against BUTUNLESIK_TEST.ino):
    //
    //   İleri / Forward  → IN1 = 0    (LOW constant),  IN2 = duty (0..4095)
    //   Geri  / Backward → IN1 = 4095 (HIGH constant), IN2 = duty (0..4095)
    //
    // Direction is controlled by IN1 only.
    // Speed (duty cycle) is ALWAYS written to IN2 regardless of direction.
    // Writing "4095 - val" to IN2 was WRONG — it inverted the duty cycle.

    uint16_t duty = (uint16_t)map(abs(speed), 0, 255, 0, 4095);

    if (speed > 0) {
        // İleri / Forward
        PinooMotoDriver::setPWM(_in1, 0, 0);     // IN1 = LOW  (direction)
        PinooMotoDriver::setPWM(_in2, 0, duty);   // IN2 = duty (speed)
    } else {
        // Geri / Backward
        PinooMotoDriver::setPWM(_in1, 0, 4095);   // IN1 = HIGH (direction)
        PinooMotoDriver::setPWM(_in2, 0, duty);   // IN2 = duty (speed) — same as forward!
    }
#else
    if (_isRight) {
        if (speed > 0) {
            PINOO_PREPARE_GPIO(_in1);
            digitalWrite(_in1, LOW);
            analogWrite(_in2, speed);
        } else {
            PINOO_PREPARE_GPIO(_in2);
            analogWrite(_in1, -speed);
            digitalWrite(_in2, LOW);
        }
    } else {
        if (speed > 0) {
            PINOO_PREPARE_GPIO(_in2);
            analogWrite(_in1, speed);
            digitalWrite(_in2, LOW);
        } else {
            PINOO_PREPARE_GPIO(_in1);
            digitalWrite(_in1, LOW);
            analogWrite(_in2, -speed);
        }
    }
#endif
}

void Pinoo_DcMotor::stop() {
#if defined(PINOO_BOARD_MOTO)
    // Tüm kanalları sıfırla / Clear all channels
    PinooMotoDriver::setPWM(_in1, 0, 0);
    PinooMotoDriver::setPWM(_in2, 0, 0);
#else
    PINOO_PREPARE_GPIO(_in1);
    PINOO_PREPARE_GPIO(_in2);
    digitalWrite(_in1, LOW);
    digitalWrite(_in2, LOW);
#endif
}

void Pinoo_DcMotor::brake() {
#if defined(PINOO_BOARD_MOTO)
    // Pinoo Moto's driver runs in phase/enable mode: _in1 = direction, _in2 = speed
    // (see setSpeed: reverse is IN1 HIGH + IN2 duty). Setting both HIGH therefore meant
    // "full speed backward", not a brake. In this mode, speed (enable) = 0 shorts the
    // motor outputs, which is the brake.
    // TR: Moto sürücüsü yön/hız modunda; ikisini birden HIGH yapmak tam hız geri demekti.
    PinooMotoDriver::setPWM(_in1, 0, 0);
    PinooMotoDriver::setPWM(_in2, 0, 0);
#else
    PINOO_PREPARE_GPIO(_in1);
    PINOO_PREPARE_GPIO(_in2);
    digitalWrite(_in1, HIGH);
    digitalWrite(_in2, HIGH);
#endif
}
