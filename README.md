# OFM-LedModule

## Hardware support

At the moment we support following PWM hardware:

- PCA9685
- RP2040 PWM
- KP18068 / KP18058 (5-channel constant current LED driver, e.g. Shelly Multicolor Bulb Gen3)

You need to add some definitions in `hardware.h` for your hardware setup.

### PCA9685

`include\hardware.h`:

```cpp
// e.g.: "LED-UP1-6x24V"
#define LEDMODULE_DIMMER_PCA9685                            // Use PCA9685 dimmer implementation
#define LEDMODULE_WIRE                  Wire1               // I2C interface to talk to PCA9685
#define LEDMODULE_WIRE_SDA              14u                 // Use GPIO14 as I2C1 SDA | UP1 RP2040
#define LEDMODULE_WIRE_SCL              15u                 // Use GPIO15 as I2C1 SCL | UP1 RP2040
#define LEDMODULE_WIRE_CLOCK_FREQ       1000000             // I2C clock speed to be used after initialization
#define LEDMODULE_MAX_LIGHT_CHANNELS    6                   // Defines how many channels the hardware has
```

### RP2040 PWM

`include\hardware.h`:

```cpp
// e.g. "LED-UP1-4x24V"
#define LEDMODULE_DIMMMER_RP2040                            // Use RP2040 dimmer implementation
#define LEDMODULE_MAX_LIGHT_CHANNELS    4                   // Defines how many channels the hardware has
#define LEDMODULE_PWM_PINS              10, 11, 12, 13      // GPIO pins to be used for PWM
```

To use RP2040 PWM peripherals for dimming, OFM-LedModule defines an array with your GPIO pins to be used as dim channels in `LedModuleConfig.cpp`:

```cpp
// e.g. "LED-UP1-4x24V"
uint8_t dimPins[LEDMODULE_MAX_LIGHT_CHANNELS] = {LEDMODULE_PWM_PINS};
```

These GPIOs are then automatically initialized and used for dimming.

Only the driver selected in `hardware.h` is built (each driver file is guarded by its define), so the drivers of other
platforms do not have to compile (RP2040 PWM, `Wire1` of the PCA9685 on a single I2C chip such as the ESP32-C3).

### KP18068 / KP18058

5 constant current outputs with 10 bit each on a 2-wire bus that looks like I2C, but carries a parity bit in every byte
and has no real address, so it is bit-banged on two GPIOs (protocol as in the Espressif `lightbulb_driver` and
`oxynatOr/esphome-kp18058`). One frame sets mode, currents and all outputs; it is sent from the loop after a level
changed, all levels 0 = standby.

`include\hardware.h`:

```cpp
// e.g. Shelly Multicolor Bulb Gen3: hardware channels R, G, B, W
#define LEDMODULE_DIMMER_KP18068                            // Use KP18068 dimmer implementation
#define LEDMODULE_MAX_LIGHT_CHANNELS    4                   // Defines how many channels the hardware has
#define LEDMODULE_KP18068_SDA_PIN       4                   // GPIO of DAT
#define LEDMODULE_KP18068_SCL_PIN       5                   // GPIO of CLK
#define LEDMODULE_KP18068_OUTPUTS       0x02, 0x04, 0x01, 0x18 // driver outputs per hardware channel (bit 0 = OUT1), here W = OUT4 + OUT5
#define LEDMODULE_KP18068_RGB_CURRENT   5                   // optional: OUT1-3 current code ((code + 1) * 1.5 mA), default 5
#define LEDMODULE_KP18068_CW_CURRENT    11                  // optional: OUT4-5 current code (code * 2.5 mA), default 11
#define LEDMODULE_KP18068_RGB_CHOP      0                   // optional: OUT1-3 0 analog dimming (default), 1 chopping
#define LEDMODULE_KP18068_CHOP_FREQUENCY 0                  // optional: 0 4 kHz (default), 1 2 kHz, 2 1 kHz, 3 500 Hz
// #define LEDMODULE_KP18068_IGNORE_ACK                     // optional: do not check the ACK of the chip
```

The console command `led test mode` switches each output on for 2 s.

## RGBW: white output for colour temperatures

An RGBW light drives R, G and B from the colour (RGB, HSV, hue/saturation). Its white output is used only if the hardware
defines a calibration table for colour temperatures, typically lamps with one white LED that mix the other colour
temperatures with RGB:

```cpp
// {kelvin, {R, G, B, W}}, sorted by kelvin, levels 0..LEDMODULE_RGBW_CT_TABLE_MAX
#define LEDMODULE_RGBW_CT_TABLE {2700, {0, 0, 0, 1023}}, {4000, {361, 511, 182, 451}}, {6500, {0, 659, 366, 425}}
#define LEDMODULE_RGBW_CT_TABLE_MAX 1023          // optional, default 1023
#define LEDMODULE_RGBW_RGB_GAINS 0.856f, 0.701f, 0.749f // optional: white balance of R, G, B in the RGB mode
```

With the table, an absolute or relative colour temperature switches the light into the colour temperature mode: R, G, B
and W come from the table (linear between the points, times the brightness; the dimming curve applies to the brightness
only, so the mix of the channels stays as calibrated, like in the TW channel), the colour temperature fades with the
dimming time, the range is limited to the table and the colour temperature status is the value set. A colour command
(RGB, HSV, hue, saturation, colour scene, colour selection) switches back to RGB with W off. "Last value" at switch on
also restores the colour temperature mode. Without the table nothing changes: RGBW lights drive only RGB.

## ModuleTypes

The module uses the ModuleTypes 20 (LED) and 21-26 (SC, TW, RGB, RGBW, RGBTW, CO) by default. An application whose
ModuleTypes are taken sets its own ones in its `conf.xml` (they have to match the `op:define` with the same prefix):

```xml
<op:config name="%LED_ModuleType%" value="50" />
<op:config name="%LED_SC_ModuleType%" value="51" />
<op:config name="%LED_TW_ModuleType%" value="52" />
<op:config name="%LED_RGB_ModuleType%" value="53" />
<op:config name="%LED_RGBW_ModuleType%" value="54" />
<op:config name="%LED_RGBTW_ModuleType%" value="55" />
<op:config name="%LED_CO_ModuleType%" value="56" />
```

Every channel type needs at least one channel (the assignment page uses a part of each type), and the light channels
expect three central objects (`%LED_CO_NumChannels%` 3). The application has to declare the parameter type
`%AID%_PT-HardwareVariant` (4 bit, the hardware variants of the application).
