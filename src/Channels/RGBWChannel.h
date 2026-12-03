#pragma once

#include "Channels/LightChannel.h"
#include "Colors.h"
#include "HWDimmer/HWDimmer.h"
#include "OpenKNX.h"
#include <Arduino.h>

class RGBWChannel : public LightChannel
{
  public:
    RGBWChannel(uint8_t channel_number, HWDimmer* pDimmer, uint8_t hwChannels[4]);
    void processInputKo(GroupObject& ko);
    void update();
    void loop();

    uint16_t dimmingTimeON();
    uint16_t dimmingTimeOFF();
    uint16_t dimmingTime(bool switchOn);
    uint16_t dimmingValStartup();
    uint16_t dimmingValMin();
    uint16_t dimmingValMax();
    uint16_t dimmingValTarget(bool switchOn);
    uint16_t checkMinMaxBrightness(uint16_t bright);
    void setStartupColor();
    uint8_t getDefaultColor();
    uint16_t checkMinMaxColorTemp(uint16_t colorTemp);
    uint16_t getLastOnValueHue() { return _lastOnValueHue; }
    void setLastOnValueHue(uint16_t lastOnValueHue) { _lastOnValueHue = lastOnValueHue; }
    uint16_t getLastOnValueSat() { return _lastOnValueSat; }
    void setLastOnValueSat(uint16_t lastOnValueSat) { _lastOnValueSat = lastOnValueSat; }

    void setSwitch(bool switchOn) override;
    void setSwitchNoDim(bool switchOn) override;
    void setHue(uint16_t hue);
    void setSaturation(uint16_t saturation);
    void setBrightness(uint16_t bright);
    void setNight(bool night) override;
    void relDimUp(uint8_t stepCode = 1);
    void relDimDown(uint8_t stepCode = 1);
    void relDimStop();
    void setColorTemperature(uint16_t colorTemp);
    void relDimUpColor(uint8_t stepCode = 1);
    void relDimDownColor(uint8_t stepCode = 1);
    void relDimStopColor();
    void RGBpicker(uint8_t selection);
    void setRGB(uint32_t RGBvalue);
    void setHSV(uint32_t HSVvalue);

    bool getCO1();
    bool getCO2();
    bool getCO3();

#ifdef LEDMODULE_MAX_TOTAL_BRIGHTNESS
    // loop() drives R/G/B (the white pin only with LEDMODULE_RGBW_CT_TABLE in the colour temperature mode, not counted
    // here), so the footprint mirrors RGB.
    float budgetFootprint() override
    {
        if (!_channelActive || _brightness.target() == 0) return 0.0f;
        Colors::RGB rgb = Colors::hsv2rgb(Colors::HSV(_hue.target(), _saturation.target(), _brightness.target()));
        return (float)((uint32_t)rgb.Red() + rgb.Green() + rgb.Blue()) / (float)VALUE_KNX_COUNT;
    }
#endif

  private:
    const std::string name() override;

    uint16_t _lastHueValue = 0;
    uint16_t _lastSatValue = 0;
    uint16_t _lastColorTemp = 4000;

    uint16_t _lastOnValueHue = 0;
    uint16_t _lastOnValueSat = 0;

    DimmableValue<uint16_t> _hue;
    DimmableValue<uint16_t> _saturation;

    StatusValueState _statusColorTemp;
    StatusValueState _statusRgb;
    StatusValueState _statusHsv;
    bool _colorTempDirty = true;
    uint32_t _colorTempCalcTimer = 0;

    // relative colour temperature dimming: _relColorTemp fades along the black body curve and
    // hue/saturation follow it until another colour command changes their targets
    DimmableValue<uint16_t> _relColorTemp;
    bool _relColorTempActive = false;
    uint16_t _relColorTempHue = 0;
    uint16_t _relColorTempSat = 0;

    void relDimColorTemp(bool up, uint8_t stepCode);
    void stepRelColorTemp(uint32_t timestamp);

    // white output (4th hardware channel) is assigned
    bool whiteAvailable() { return _pHWChannels[3] < LED_ChannelCount; }

#ifdef LEDMODULE_RGBW_CT_TABLE
    // Colour temperature over the calibration table of the hardware (LEDMODULE_RGBW_CT_TABLE, see LedModuleConfig.h):
    // while _ctMode is set, the outputs R, G, B and W come from the table at _ctKelvin, scaled by the brightness.
    // A colour command (RGB, HSV, hue, saturation, colour scene, colour selection) switches back to the RGB mode.
    bool _ctMode = false;
    DimmableValue<uint16_t> _ctKelvin = DimmableValue<uint16_t>(4000);
    bool _lastOnCtMode = false;
    uint16_t _lastOnCtKelvin = 4000;
    void outputColorTemp(uint16_t kelvin, uint16_t brightness);
#endif

    void handleScene(uint8_t sceneNr);
    enum ValueType
    {
        BRIGHTNESS = 0,
        COLOR = 1,
        HUE = 2,
        SATURATION = 3
    };
};
