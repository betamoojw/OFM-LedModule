#pragma once
#include "OpenKNX.h" // hardware.h: selects the driver
#ifdef LEDMODULE_DIMMER_KP18068

    #include "HWDimmer.h"
    #include "LedModuleConfig.h"
    #include "OpenKNX.h"
    #include "hardware.h"

    #define DIM_RESOLUTION_BIT 10
    #define DIM_RANGE ((1 << DIM_RESOLUTION_BIT) - 1)

/**
 * @brief KP18068 / KP18058: 5-channel constant current LED driver (10 bit per output), e.g. in the Shelly Multicolor
 * Bulb Gen3 and in many RGBCW bulbs.
 *
 * The 2-wire bus looks like I2C (start/stop, ACK in the 9th bit), but every byte carries a parity bit (bit 0, makes the
 * number of set bits even) and there is no real address, so it is bit-banged on two GPIOs. One frame of 14 bytes sets
 * mode, currents and all five outputs; it is sent from loop() after a level changed. All levels 0 = standby.
 * Protocol as in the Espressif lightbulb_driver (esp-iot-solution, kp18058.c) and oxynatOr/esphome-kp18058.
 *
 * Hardware channels of the LED module -> outputs: LEDMODULE_KP18068_OUTPUTS, one bit mask per hardware channel
 * (bit 0 = OUT1 ... bit 4 = OUT5), so one hardware channel can drive several outputs (e.g. two white outputs together).
 */
class HWDimmerKP18068 : public HWDimmer
{
  public:
    static constexpr uint8_t NUM_OUTPUTS = 5;

    HWDimmerKP18068(uint8_t numChannels);

    std::string logPrefix();
    uint16_t scale(uint16_t level, HWDimmer::DimLUTType lutType);
    uint16_t getScaleMax(HWDimmer::DimLUTType lutType);
    void outputLUT();
    void runTestMode();
    bool checkConnection();
    void reconnect();
    void loopHardware() override;

  protected:
    void setLevelInternal(uint16_t level, uint8_t channel);

  private:
    void clock(bool level);
    void dataOut(bool level);
    bool dataIn();
    bool busReset();
    void busStart();
    void busStop();
    bool busWriteByte(uint8_t value);
    bool sendFrame();

    uint16_t _outputs[NUM_OUTPUTS] = {};
    bool _dirty = true;
    bool _busReady = false;
    bool _failed = false;
    bool _dataIsInput = false;
    uint32_t _lastAttempt = 0;
};

#endif
