#pragma once

#if defined(BOARD_CROWPANEL21)

#include <cstdint>

/**
 * CrowPanel 2.1" board I/O: the PCF8574 expander on I2C (LCD power/reset,
 * knob push switch) and the rotary encoder. Pin roles follow Elecrow's
 * factory firmware.
 */
namespace crowpanel {

/** Start I2C and put the PCF8574 in its power-on state (all pins high). */
void ioInit();
/** Drive one PCF8574 pin (high = weak pull-up / input, low = sink). */
bool setPcfBit(uint8_t bit, bool high);
/** Read one PCF8574 pin. Returns false on an I2C error. */
bool readPcfBit(uint8_t bit, bool* high);

/** Start the 2 ms sampling task for the encoder and knob switch. */
void inputStart();
/** Debounced knob switch state (true while held). */
bool knobPressed();
/** True once per short press (released before the reset hold time, with no
 *  rotation during the press). */
bool knobConsumeTap();
/** Detents turned since the last call: + clockwise, - counter-clockwise. */
int knobConsumeSteps();

}  // namespace crowpanel

#endif  // BOARD_CROWPANEL21
