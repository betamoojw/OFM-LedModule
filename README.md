# OFM-LedModule

## Hardware support

At the moment we support following PWM hardware:

- PCA9685
- RP2040 PWM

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
