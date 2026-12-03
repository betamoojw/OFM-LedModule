#pragma once
// only built with LEDMODULE_DIMMER_PCA9685 (the drivers of the other hardware do not compile on every platform)
#include "OpenKNX.h" // hardware.h: selects the driver
#ifdef LEDMODULE_DIMMER_PCA9685

#include "HWDimmer.h"
#include "LedModuleConfig.h"
#include "OpenKNX.h"
#include "hardware.h"
#include <Adafruit_PWMServoDriver.h>
#include <Wire.h>

#define DIM_RESOLUTION_BIT 12
#define DIM_RANGE ((1 << DIM_RESOLUTION_BIT) - 1)

class HWDimmerPCA : public HWDimmer
{
  public:
    enum PCAType
    {
        PCA9685,
    };

    HWDimmerPCA(HWDimmerPCA::PCAType type, uint8_t addr, uint16_t pwmFreq);

    std::string logPrefix();
    uint16_t scale(uint16_t level, HWDimmer::DimLUTType lutType);
    uint16_t getScaleMax(HWDimmer::DimLUTType lutType);
    void outputLUT();
    void runTestMode();
    bool checkConnection();
    void reconnect();

  protected:
    void setLevelInternal(uint16_t level, uint8_t channel);

  private:
    Adafruit_PWMServoDriver _pwm;
    uint8_t _addr;
};
#endif // LEDMODULE_DIMMER_PCA9685
