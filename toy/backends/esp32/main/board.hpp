// The Waveshare ESP32-S3-Touch-AMOLED-1.75 as the front end needs it:
// the 466x466 round AMOLED (CO5300, QSPI), ES8311 speaker and ES7210 mics on
// one I2S port at 16 kHz full duplex, the CST9217 touch panel, the BOOT key,
// the chip's temperature sensor and an optional hobby servo on a header pin.
//
// Everything above this file is portable (toy/front, toy/core). The pins and
// codec setup come from the board's BSP, the same one the voice bench uses.
#pragma once

#include <cstddef>
#include <cstdint>

#include "toy/hal/hal.hpp"

namespace board {

constexpr uint32_t kSampleRate = 16000;
constexpr toy::hal::DisplayInfo kPanel{466, 466, toy::hal::DisplayShape::Round};

bool init();

// ---- display
// Sends a frame drawn at panel/scale; each pixel becomes scale x scale.
// Blocks until the last strip is queued (about 25 ms for a full frame).
void present(const uint16_t* fb, int width, int height, int scale);
void setBrightness(int percent);

// ---- audio (16 kHz mono PCM16)
// Reads one block of microphone samples (first mic). Blocks for ~n/16 ms.
size_t micRead(int16_t* out, size_t n);
// Writes samples to the speaker. Blocks until the I2S DMA takes them.
void speakerWrite(const int16_t* pcm, size_t n);
void setVolume(int percent);

// ---- inputs and sensors
bool touchPressed();
// Last touch position in panel pixels (0..465), valid after touchPressed() returned true.
void touchPoint(int& x, int& y);
bool bootPressed();
float temperatureC();  // < -273 when unavailable

// ---- mechanics: one hobby servo (0..180 deg) if a pin is configured
bool hasServo();
void servoDegrees(float deg);
void servoOff();

}  // namespace board
