#pragma once

#include "OpenKNX.h"

#if !defined(LEDMODULE_DIMMER_PCA9685) & !defined(LEDMODULE_DIMMMER_RP2040) & !defined(LEDMODULE_DIMMMER_WS) & !defined(LEDMODULE_DIMMER_KP18068)
    #warning Define LEDMODULE_DIMMER_PCA9685, LEDMODULE_DIMMMER_RP2040, LEDMODULE_DIMMMER_WS or LEDMODULE_DIMMER_KP18068 in LedModuleHWConfig.h
    #define LEDMODULE_PWMDRIVER "Not Configured!"
#endif

#ifndef LEDMODULE_MAX_LIGHT_CHANNELS
    #define LEDMODULE_MAX_LIGHT_CHANNELS 1
    #warning LEDMODULE_MAX_LIGHT_CHANNELS not defined, using default value (1)
#endif

#ifndef LEDMODULE_WIRE
    #define LEDMODULE_WIRE Wire1
    #ifdef LEDMODULE_DIMMER_PCA9685 // only show warning when using PCA dimmer
        #warning LEDMODULE_WIRE not defined, using default value (Wire1)
    #endif
#endif

#if !defined(LEDMODULE_PWM_PINS) & (defined(LEDMODULE_DIMMER_PCA9685) | defined(LEDMODULE_DIMMER_KP18068))
    #define LEDMODULE_PWM_PINS 0 // dummy value to define pins arry for compiler
#endif

#define LEDMODULE_HARDWARE_NAME "OFM-LedModule"

/**
 * @brief HW dimming is based on I2C PWM driver IC PCA9685PW
 */
#ifdef LEDMODULE_DIMMER_PCA9685
    #define LEDMODULE_PWMDRIVER "PCA9685PW"
    #define LEDMODULE_FLASH_SIZE 128 // TODO: find proper values
    #define LEDMODULE_FLASH_OFFSET 128

    #ifndef LEDMODULE_WIRE_CLOCK_FREQ
        #define LEDMODULE_WIRE_CLOCK_FREQ 100000 // default to 100kHz to support all devices
        #warning LEDMODULE_WIRE_CLOCK_FREQ not defined, using default value (100kHz)
    #endif
#endif

/**
 * @brief HW dimming is based on RP2040 PWM peripheral
 */
#ifdef LEDMODULE_DIMMMER_RP2040
    #define LEDMODULE_PWMDRIVER "RP2040"
    #define LEDMODULE_FLASH_SIZE 128 // TODO: find proper values
    #define LEDMODULE_FLASH_OFFSET 128

extern uint8_t dimPins[LEDMODULE_MAX_LIGHT_CHANNELS];
#endif

/**
 * @brief HW dimming is based on the 5-channel constant current LED driver KP18068 / KP18058 (bit-banged 2-wire bus)
 *
 *   LEDMODULE_KP18068_SDA_PIN / _SCL_PIN   GPIOs of the bus
 *   LEDMODULE_KP18068_OUTPUTS              one bit mask of driver outputs per hardware channel (bit 0 = OUT1), e.g.
 *                                          0x02, 0x04, 0x01, 0x18 (R = OUT2, G = OUT3, B = OUT1, W = OUT4 + OUT5)
 *   LEDMODULE_KP18068_RGB_CURRENT          optional, OUT1-3 current code ((code + 1) * 1.5 mA), default 5
 *   LEDMODULE_KP18068_CW_CURRENT           optional, OUT4-5 current code (code * 2.5 mA), default 11
 *   LEDMODULE_KP18068_RGB_CHOP             optional, OUT1-3: 0 analog dimming (default), 1 chopping
 *   LEDMODULE_KP18068_CHOP_FREQUENCY       optional, 0 4 kHz (default), 1 2 kHz, 2 1 kHz, 3 500 Hz
 *   LEDMODULE_KP18068_IGNORE_ACK           optional, do not check the ACK of the chip
 */
#ifdef LEDMODULE_DIMMER_KP18068
    #define LEDMODULE_PWMDRIVER "KP18068"
    #define LEDMODULE_FLASH_SIZE 128 // TODO: find proper values
    #define LEDMODULE_FLASH_OFFSET 128
#endif

/**
 * @brief Colour temperatures of RGBW channels with a white output (optional, hardware with one white LED)
 *
 *   LEDMODULE_RGBW_CT_TABLE      calibration points {kelvin, R, G, B, W}, ... sorted by kelvin, levels 0..LEDMODULE_RGBW_CT_TABLE_MAX.
 *                                With it, a colour temperature (absolute or relative) drives R, G, B and W from the table
 *                                (linear between the points, times the brightness) instead of mixing it from RGB only; a
 *                                colour command switches back to RGB with W off. Without it RGBW channels drive only RGB.
 *   LEDMODULE_RGBW_CT_TABLE_MAX  full level of the table (default 1023)
 *   LEDMODULE_RGBW_RGB_GAINS     optional white balance of the RGB mode, factors for R, G, B (e.g. 0.856f, 0.701f, 0.749f)
 */
#if defined(LEDMODULE_RGBW_CT_TABLE) && !defined(LEDMODULE_RGBW_CT_TABLE_MAX)
    #define LEDMODULE_RGBW_CT_TABLE_MAX 1023
#endif
