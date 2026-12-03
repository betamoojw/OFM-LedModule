#pragma once
// only built with LEDMODULE_DIMMMER_RP2040 (the drivers of the other hardware do not compile on every platform)
#include "OpenKNX.h" // hardware.h: selects the driver
#ifdef LEDMODULE_DIMMMER_RP2040

#include "HWDimmer.h"
#include "OpenKNX.h"
#include "hardware.h"

#define DIM_RESOLUTION_BIT 16
#define DIM_RANGE ((1 << DIM_RESOLUTION_BIT) - 1)

class HWDimmerRP2040 : public HWDimmer
{
  public:
    HWDimmerRP2040(uint8_t pins[], uint8_t numChannels, uint16_t pwmFreq);

    uint16_t scale(uint16_t level, HWDimmer::DimLUTType lutType);
    uint16_t getScaleMax(HWDimmer::DimLUTType lutType);
    void outputLUT();
    bool checkConnection();
    void runTestMode();
    std::string logPrefix();

  protected:
    void setLevelInternal(uint16_t level, uint8_t channel);

  private:
    uint8_t *pins;
};
#endif // LEDMODULE_DIMMMER_RP2040
