#include "RGBWChannel.h"
#include <knx.h>

#ifdef LEDMODULE_RGBW_CT_TABLE
namespace
{
    // calibration points of the hardware for colour temperatures: kelvin, then the levels of R, G, B and W
    // (0..LEDMODULE_RGBW_CT_TABLE_MAX), sorted by kelvin
    struct CtPoint
    {
        uint16_t kelvin;
        uint16_t level[4];
    };
    constexpr CtPoint kCtTable[] = {LEDMODULE_RGBW_CT_TABLE};
    constexpr size_t kCtCount = sizeof(kCtTable) / sizeof(kCtTable[0]);
    static_assert(kCtCount >= 2, "LEDMODULE_RGBW_CT_TABLE needs at least two points");
} // namespace
#endif

#ifdef LEDMODULE_RGBW_RGB_GAINS
namespace
{
    // white balance of the RGB LEDs (factors for R, G, B in the RGB mode)
    constexpr float kRgbGain[3] = {LEDMODULE_RGBW_RGB_GAINS};
} // namespace
#endif

RGBWChannel::RGBWChannel(uint8_t index, HWDimmer* pDimmer, uint8_t hwChannels[4])
    : LightChannel(index, pDimmer, hwChannels, 4), _hue(0, 0, H_PART - 1), _saturation(0, 0, VAL_RANGE)
{
    logInfoP("Trying to read Config from KNX...");
    logHexInfoP((uint8_t*)knx.paramData(LED_RGBW_ParamCalcIndex(LED_RGBW_ChSceneA_Type)), 8);
    _scenes = new SceneConfig[N_SCENES];
    memcpy(_scenes, knx.paramData(LED_RGBW_ParamCalcIndex(LED_RGBW_ChSceneA_Type)), N_SCENES * sizeof(SceneConfig));

    _channelActive = hwChannels[0] != LED_INVALID_HW_CHANNEL && hwChannels[1] != LED_INVALID_HW_CHANNEL && hwChannels[2] != LED_INVALID_HW_CHANNEL;

    Colors::HSV hsv(_hue.value(), _saturation.value(), _UFP16(_brightness.value(), 2));

    KoLED_RGBW_ChStateOnOff.value(false, DPT_State);
    KoLED_RGBW_ChBrightnessStatus.value((uint16_t)(_brightness.value() / VALUE_KNX_MULTIPLY), DPT_Scaling);
    KoLED_RGBW_ChColorTemperatureStatus.valueNoSend((uint16_t)0, Dpt(7, 600));
    KoLED_RGBW_ChHSVStatus.valueNoSend(hsv.toUint32(), DPT_Colour_RGB);
    KoLED_RGBW_ChRGBStatus.valueNoSend(Colors::hsv2rgb(hsv).toUint32(), DPT_Colour_RGB);
#ifdef EXT_DEBUG_LOG
    logDebugP("Idx\tScNr\tFUNC\tVAL\tLkObj\tLkFnc\tFix\tval0\tval1\tval2");
    for (int i = 0; i < N_SCENES; i++)
        logDebugP("%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d", _channelIndex, _scenes[i].sceneNr, _scenes[i].funcType, _scenes[i].valueType, _scenes[i].lockObj, _scenes[i].lockFunc, _scenes[i].isFixed, _scenes[i].value[0], _scenes[i].value[1], _scenes[i].value[2]);
#endif
}

const std::string RGBWChannel::name()
{
    return "RGBWChannel";
}

void RGBWChannel::update()
{
    uint16_t tmpBrightness = _brightness.value();
    uint16_t tmpHue = _hue.value();
    uint16_t tmpSat = _saturation.value();
    uint16_t tmpColor = _lastColorTemp;
    Colors::HSV hsv(tmpHue, tmpSat, tmpBrightness);
    bool stateOn = tmpBrightness > 0;

    StatusOutput::sendSwitch(KoLED_RGBW_ChStateOnOff, ParamLED_RGBW_ChStatusOnOffSend, stateOn, ParamLED_RGBW_ChStatusOnOffTimeMS, _statusSendOnOffTimer);

    uint8_t koBrightness = brightnessPercent(tmpBrightness);
    StatusOutput::sendValue<uint8_t>(KoLED_RGBW_ChBrightnessStatus, DPT_Scaling, ParamLED_RGBW_ChStatusBrightnessSend, _brightness.dimming(), koBrightness, _statusBrightness, ParamLED_RGBW_ChStatusBrightnessTimeMS, ParamLED_RGBW_ChStatusBrightnessMinChangePercent, ParamLED_RGBW_ChStatusBrightnessMinChangeAbsolute, STATUS_SEND_RATE_MS);

    // colour temperature is CPU intensive to derive: only recompute after hue/saturation changed and, while
    // they are still changing, at most once per STATUS_SEND_RATE_MS (the status is rate limited to that anyway)
    bool hueSatInTransition = _hue.dimming() || _saturation.dimming() || _relColorTempActive;
    if (_lastHueValue != tmpHue || _lastSatValue != tmpSat)
        _colorTempDirty = true;
#ifdef LEDMODULE_RGBW_CT_TABLE
    if (_ctMode)
    {
        // colour temperature mode: the lamp shows exactly this colour temperature, nothing to derive
        hueSatInTransition = hueSatInTransition || _ctKelvin.dimming();
        tmpColor = _ctKelvin.value();
        _colorTempDirty = false;
    }
    else
#endif
    if (ParamLED_RGBW_ChStatusTempSend && _colorTempDirty && (!hueSatInTransition || delayCheckMillis(_colorTempCalcTimer, STATUS_SEND_RATE_MS)))
    {
        // derived from the colour at full brightness, as dimmed RGB values would distort the result
        tmpColor = Colors::rgb2temp(Colors::hsv2rgb(Colors::HSV(tmpHue, tmpSat, VALUE_KNX_COUNT - 1)).toUint32());
        _colorTempDirty = false;
        _colorTempCalcTimer = delayTimerInit();
    }
    StatusOutput::sendValue<uint16_t>(KoLED_RGBW_ChColorTemperatureStatus, Dpt(7, 600), ParamLED_RGBW_ChStatusTempSend, hueSatInTransition, tmpColor, _statusColorTemp, ParamLED_RGBW_ChStatusTempTimeMS, ParamLED_RGBW_ChStatusTempMinChangePercent, ParamLED_RGBW_ChStatusTempMinChangeAbsolute, STATUS_SEND_RATE_MS, stateOn);

    bool colorInTransition = hueSatInTransition || _brightness.dimming();
    StatusOutput::sendValue<uint32_t>(KoLED_RGBW_ChRGBStatus, DPT_Colour_RGB, ParamLED_RGBW_ChStatusRGBSend, colorInTransition, Colors::hsv2rgb(hsv).toUint32(), _statusRgb, ParamLED_RGBW_ChStatusRGBTimeMS, 0, 0, STATUS_SEND_RATE_MS, stateOn);

    StatusOutput::sendValue<uint32_t>(KoLED_RGBW_ChHSVStatus, DPT_Colour_RGB, ParamLED_RGBW_ChStatusHSVSend, colorInTransition, hsv.toUint32(), _statusHsv, ParamLED_RGBW_ChStatusHSVTimeMS, 0, 0, STATUS_SEND_RATE_MS, stateOn);

    if (delayCheckMillis(_debugTimer, DEBUG_DELAY))
    {
        if (_lastBrightnessLevel != tmpBrightness)
            logDebugP("update: Br: %d -> %d", _lastBrightnessLevel, tmpBrightness);

        if (_lastColorTemp != tmpColor)
            logDebugP("update: CT: %d -> %d", _lastColorTemp, tmpColor);

        if (_lastBrightnessLevel != tmpBrightness)
        {
            logDebugP("update: Br: %d -> %d", _lastBrightnessLevel, tmpBrightness);
            logDebugP("Brightness KO: %d, TMP: %d", (uint16_t)KoLED_RGB_ChBrightnessStatus.value(DPT_Scaling), tmpBrightness);
        }

        if (_lastHueValue != tmpHue || _lastSatValue != tmpSat)
            logDebugP("update: Hue: %d -> %d Sat: %d -> %d", _lastHueValue, tmpHue, _lastSatValue, tmpSat);

        // Colors::RGB farbe = Colors::hsv2rgb(Colors::HSV(_hue.step(_lastDimTimestamp), _saturation.step(_lastDimTimestamp), ((uint16_t)_brightness.step(_lastDimTimestamp)) << 2));
        // logDebugP("R: %d G: %d B: %d", farbe.Red(), farbe.Green(), farbe.Blue());
        // logDebugP("Scale: R%d G%d B%d", _pDimmer->scale(farbe.Red(), (HWDimmer::DimLUTType)0), _pDimmer->scale(farbe.Green(), (HWDimmer::DimLUTType)0), _pDimmer->scale(farbe.Blue(), (HWDimmer::DimLUTType)0));
        // logDebugP("H: %d S: %d V: %d", _hue.step(_lastDimTimestamp), _saturation.step(_lastDimTimestamp), _brightness.step(_lastDimTimestamp));
        // logDebugP("HSV: %d", Colors::HSV(_hue.step(_lastDimTimestamp), _saturation.step(_lastDimTimestamp), _brightness.step(_lastDimTimestamp)));
        // logDebugP("Bright: %d > LUTval: %d", _brightness.value(), _pDimmer->scale(_brightness.value(), (HWDimmer::DimLUTType)0));
        // logDebugP("HUE: %d > LUTval: %d", _hue.value(), _pDimmer->scale(_hue.value(), (HWDimmer::DimLUTType)0));

        _debugTimer = delayTimerInit();
    }

    _lastBrightnessLevel = tmpBrightness;
    _lastColorTemp = tmpColor;
    _lastHueValue = tmpHue;
    _lastSatValue = tmpSat;

    float current0 = _pDimmer->getCurrent(_pHWChannels[0]);
    float current1 = _pDimmer->getCurrent(_pHWChannels[1]);
    float current2 = _pDimmer->getCurrent(_pHWChannels[2]);
    float current = current0 + current1 + current2;
    StatusOutput::sendValue<float>(KoLED_RGBW_ChCurrent, DPT_Value_Electric_Current, ParamLED_RGBW_ChCurrentSend, false, current, _statusCurrent, ParamLED_RGBW_ChCurrentSendCyclicTimeMS, ParamLED_RGBW_ChCurrentSendMinChangePercent, ParamLED_RGBW_ChCurrentSendMinChangeAbsolute, STATUS_SEND_RATE_MS, true, 1000.0f);

    float voltage0 = _pDimmer->getVoltage(_pHWChannels[0]);
    float voltage1 = _pDimmer->getVoltage(_pHWChannels[1]);
    float voltage2 = _pDimmer->getVoltage(_pHWChannels[2]);
    float power = (voltage0 * current0 + voltage1 * current1 + voltage2 * current2) / 1000.0f;
    StatusOutput::sendValue<float>(KoLED_RGBW_ChPower, DPT_Value_Power, ParamLED_RGBW_ChPowerSend, false, power, _statusPower, ParamLED_RGBW_ChPowerSendCyclicTimeMS, ParamLED_RGBW_ChPowerSendMinChangePercent, ParamLED_RGBW_ChPowerSendMinChangeAbsolute, STATUS_SEND_RATE_MS);

    processDeviceProtection(KoLED_RGBW_ChDeviceProtConstCurrent, KoLED_RGBW_ChDeviceProtOverload, ParamLED_RGBW_ChDeviceProtActive, ParamLED_RGBW_ChDeviceProtConstCurrent, ParamLED_RGBW_ChDeviceProtOverloadPercent, ParamLED_RGBW_ChDeviceProtOverloadTimeMS, _deviceProtOverloadTimer, ParamLED_RGBW_ChDeviceProtCutOff, current);

    float voltage = (voltage0 + voltage1 + voltage2) / 3.0f; // as voltage should be the same anyway for all channels, we just take the average here
    processLampProtection(KoLED_RGBW_ChLampProtConstCurrent, KoLED_RGBW_ChLampProtOverload, ParamLED_RGBW_ChLampProtActive, ParamLED_RGBW_ChLampProtCableLength, ParamLED_RGBW_ChLampProtCableCrossSect, ParamLED_RGBW_ChLampProtConstPower, ParamLED_RGBW_ChLampProtOverloadPercent, ParamLED_RGBW_ChLampProtOverloadTimeMS, _lampProtOverloadTimer, ParamLED_RGBW_ChLampProtCutOff, current, voltage, 3);
}

void RGBWChannel::loop()
{
    if (!_channelActive)
        return;

    LightChannel::loop();

    bool needsPowerUp =
        _hue.value() == 0 && _hue.target() > 0 ||
        _saturation.value() == 0 && _saturation.target() > 0 ||
        _brightness.value() == 0 && _brightness.target() > 0;
    bool canDim = !needsPowerUp || _pDimmer->powerSupplyAvailableOrRequest();
    if (canDim && delayCheckMillis(_lastDimTimestamp, DIMLOOP_DELAY))
    {
        _lastDimTimestamp = delayTimerInit();

        // Colors::RGB rgb = Colors::hsv2rgb(Colors::HSV(_hue.step(_lastDimTimestamp), _saturation.step(_lastDimTimestamp), ((uint16_t)_brightness.step(_lastDimTimestamp)) << 2));
        if (_relColorTempActive)
            stepRelColorTemp(_lastDimTimestamp);

        const uint16_t hue = _hue.step(_lastDimTimestamp);
        const uint16_t sat = _saturation.step(_lastDimTimestamp);
        const uint16_t bright = _brightness.step(_lastDimTimestamp);
#ifdef LEDMODULE_RGBW_CT_TABLE
        if (_ctMode)
            outputColorTemp(_ctKelvin.step(_lastDimTimestamp), bright);
        else
#endif
        {
            Colors::RGB rgb = Colors::hsv2rgb(Colors::HSV(hue, sat, bright));
            uint16_t level[3] = {rgb.Red(), rgb.Green(), rgb.Blue()};
            for (uint8_t i = 0; i < 3; i++)
            {
#ifdef LEDMODULE_RGBW_RGB_GAINS
                level[i] = (uint16_t)((float)level[i] * kRgbGain[i] + 0.5f);
#endif
                if (_pHWChannels[i] < LED_ChannelCount)
                    _pDimmer->setLevel(_pDimmer->scale(level[i], (HWDimmer::DimLUTType)ParamLED_RGBW_ChDimCurve), _pHWChannels[i]);
            }
#ifdef LEDMODULE_RGBW_CT_TABLE
            // white is used only for colour temperatures
            if (whiteAvailable())
                _pDimmer->setLevel(0, _pHWChannels[3]);
#endif
        }
        // RGB for WS 2812 HWDimmer
        // if (_pHWChannels[0] < LED_ChannelCount && _pHWChannels[1] < LED_ChannelCount && _pHWChannels[2] < LED_ChannelCount)
        // {
        //     _pDimmer->setLevel(
        //         _pDimmer->scale(rgb.Red(), (HWDimmer::DimLUTType)ParamLED_RGB_ChDimCurve),
        //         _pDimmer->scale(rgb.Green(), (HWDimmer::DimLUTType)ParamLED_RGB_ChDimCurve),
        //         _pDimmer->scale(rgb.Blue(), (HWDimmer::DimLUTType)ParamLED_RGB_ChDimCurve),
        //         _pHWChannels[0]);
        // }
    }

    // Stairway Timeout
    if (getStairTrigger() && delayCheckMillis(getStairTime(), ParamLED_RGBW_ChStairCaseTimeMS))
    {
        setStairTrigger(0);
        if (ParamLED_RGBW_ChStartupBehavior)
            setLastOnValue(_brightness.value());
        _brightness.setTargetValue(0, dimmingTimeOFF());
    }
}

void RGBWChannel::processInputKo(GroupObject& ko)
{
    Colors::HSV hsv;
    Colors::RGB rgb;
    int16_t relKO = (ko.asap() - LED_RGBW_KoOffset);
    logDebugP("processInputKo Channel");
    logHexDebugP(ko.valueRef(), ko.valueSize());

    // check if channel is valid
    if ((int8_t)(relKO / LED_RGBW_KoBlockSize) == channelIndex())
        relKO = relKO % LED_RGBW_KoBlockSize;
    else
        relKO = -1;

    if (relKO == LED_RGBW_KoChLocking)
        _isLocked = ko.value(DPT_Switch);
    else if (!_isLocked)
    {
        switch (relKO)
        {
            case LED_RGBW_KoChSwitch:
                if (!getLock())
                    setSwitch(ko.value(DPT_Switch));
                break;

            case LED_RGBW_KoChSwitchNoDim:
                if (!getLock())
                    setSwitchNoDim(ko.value(DPT_Switch));
                break;

            case LED_RGBW_KoChLocking:
                setLock(ko.value(DPT_Switch));
                KoLED_RGBW_ChStateLocking.value(getLock(), DPT_Switch);
                break;

            case LED_RGBW_KoChBrightness:
                if (!getLock())
                    setBrightness((u_int16_t)((u_int16_t)ko.value(DPT_Scaling) * VALUE_KNX_MULTIPLY));
                break;

            case LED_RGBW_KoChBrightnessRel:
                if (!getLock())
                {
                    uint8_t tmpu8 = *KoLED_RGBW_ChBrightnessRel.valueRef();
                    uint8_t stepCode = tmpu8 & 0x07;
                    if (stepCode == 0)
                        relDimStop();
                    else if (tmpu8 & 0x08)
                        relDimUp(stepCode);
                    else
                        relDimDown(stepCode);
                }
                break;

            case LED_RGBW_KoChScene:
                if (!getLock())
                {
                    handleScene(ko.value(DPT_SceneNumber));
                    _sceneNumberActive = (uint8_t)ko.value(DPT_SceneNumber) + 1;
                }
                break;

            case LED_RGBW_KoChColorTemperature:
                if (!getLock())
                    setColorTemperature(ko.value(Dpt(7, 600)));
                break;

            case LED_RGBW_KoChColorTemperatureRel:
                if (!getLock())
                {
                    uint8_t tmpu8 = *KoLED_RGBW_ChColorTemperatureRel.valueRef();
                    uint8_t stepCode = tmpu8 & 0x07;
                    if (stepCode == 0)
                        relDimStopColor();
                    else if (tmpu8 & 0x08)
                        relDimUpColor(stepCode);
                    else
                        relDimDownColor(stepCode);
                }
                break;

            case LED_RGBW_KoChRGB:
                if (!getLock())
                    setRGB(ko.value(DPT_Colour_RGB));
                break;

            case LED_RGBW_KoChHSV:
                if (!getLock())
                    setHSV(ko.value(DPT_Colour_RGB));
                break;

            // Day or Night
            case LED_RGBW_KoChNight:
                if (!getLock())
                    setNight(ko.value(DPT_Switch));
                break;

            case LED_RGBW_KoChStateOnOff:
            case LED_RGBW_KoChStateLocking:
            case LED_RGBW_KoChBrightnessStatus:
            case LED_RGBW_KoChColorTemperatureStatus:
            case LED_RGBW_KoChRGBStatus:
            case LED_RGBW_KoChHSVStatus:
                // read-only
                break;

            default:
                logDebugP("Unknown KO %d", relKO);
                break;
        }
    }
}

void RGBWChannel::handleScene(uint8_t sceneNr)
{
    logDebugP("Scene: %d", sceneNr);
    for (int i = 0; i < N_SCENES; i++)
    {
        if (sceneNr == _scenes[i].sceneNr - 1)
        {
            logDebugP("Typ: %d,%d", _scenes[i].funcType, _scenes[i].valueType);
            switch (_scenes[i].funcType)
            {
                default:
                case SceneConfig::FuncType::INACTIVE:
                    break;

                case SceneConfig::FuncType::VALUE:
                    if (_scenes[i].valueType == ValueType::BRIGHTNESS)
                        _brightness.setTargetValue(checkMinMaxBrightness(_scenes[i].Brightness() * VALUE_KNX_MULTIPLY), dimmingTime(1));

#ifdef LEDMODULE_RGBW_CT_TABLE
                    if (_scenes[i].valueType != ValueType::BRIGHTNESS)
                        _ctMode = false;
#endif
                    if (_scenes[i].valueType == ValueType::COLOR)
                    {
                        Colors::HSV tmpHSV = _scenes[i].HSV();
                        Colors::RGB tmpRGB = Colors::hsv2rgb(tmpHSV);
                        logDebugP("IN: %d, %d, %d COLOR: %d, %d, %d RGB: %d, %d, %d", _scenes[i].value[0], _scenes[i].value[1], _scenes[i].value[2], tmpHSV.Hue(), tmpHSV.Sat(), tmpHSV.Val(), tmpRGB._red, tmpRGB._green, tmpRGB._blue);
                        _hue.setTargetValue(tmpHSV._hue, dimmingTime(1));
                        _brightness.setTargetValue(checkMinMaxBrightness(tmpHSV._val), dimmingTime(1));
                        _saturation.setTargetValue(tmpHSV._sat, dimmingTime(1));
                    }

                    if (_scenes[i].valueType == ValueType::HUE)
                        _hue.setTargetValue(_scenes[i].Hue(), dimmingTime(1));

                    if (_scenes[i].valueType == ValueType::SATURATION)
                        _saturation.setTargetValue(_scenes[i].Saturation(), dimmingTime(1));

                    markBudgetRequest(dimmingTime(1));
                    break;

                case SceneConfig::FuncType::FUNCTION:
                    break;
                case SceneConfig::FuncType::SEQUENCE:
                    break;
                case SceneConfig::FuncType::LOCKING:
                    break;
            }
        }
    }
}

uint16_t RGBWChannel::dimmingTimeON()
{
    return getNight() ? ParamLED_RGBW_ChLightDimmNightOnTime : ParamLED_RGBW_ChLightDimmDayOnTime;
}

uint16_t RGBWChannel::dimmingTimeOFF()
{
    return getNight() ? ParamLED_RGBW_ChLightDimmNightOffTime : ParamLED_RGBW_ChLightDimmDayOffTime;
}

uint16_t RGBWChannel::dimmingTime(bool switchOn)
{
    return switchOn ? dimmingTimeON() : dimmingTimeOFF();
}

uint16_t RGBWChannel::dimmingValStartup()
{
    return ParamLED_RGBW_ChStartupBehavior ? getLastOnValue() : dimmingValMax();
}

uint16_t RGBWChannel::dimmingValMin()
{
    return ParamLED_RGBW_ChBrightnessMin * VALUE_KNX_MULTIPLY;
}

uint16_t RGBWChannel::dimmingValMax()
{
    return getNight() ? (ParamLED_RGBW_ChBrightnessMaxNight * VALUE_KNX_MULTIPLY) : (ParamLED_RGBW_ChBrightnessMaxDay * VALUE_KNX_MULTIPLY);
}

uint16_t RGBWChannel::checkMinMaxBrightness(uint16_t bright)
{
    if (bright < (ParamLED_RGBW_ChBrightnessMin * VALUE_KNX_MULTIPLY))
        bright = (ParamLED_RGBW_ChBrightnessMin * VALUE_KNX_MULTIPLY);
    if (bright > dimmingValMax())
        bright = dimmingValMax();
    return bright;
}

uint16_t RGBWChannel::dimmingValTarget(bool switchOn)
{
    return switchOn ? dimmingValStartup() : 0;
}

void RGBWChannel::setStartupColor()
{
    if (ParamLED_RGBW_ChStartupBehavior)
    {
        setHue(getLastOnValueHue());
        setSaturation(getLastOnValueSat());
#ifdef LEDMODULE_RGBW_CT_TABLE
        // also the colour temperature mode of the last on value
        if (_lastOnCtMode && whiteAvailable())
        {
            _ctMode = true;
            _ctKelvin.setTargetValue(_lastOnCtKelvin, 0);
        }
#endif
    }
    else
        RGBpicker(getDefaultColor());
}

uint8_t RGBWChannel::getDefaultColor()
{
    return getNight() ? ParamLED_RGBW_ChColorNight : ParamLED_RGBW_ChColorDay;
}

uint16_t RGBWChannel::checkMinMaxColorTemp(uint16_t colorTemp)
{
#ifdef LEDMODULE_RGBW_CT_TABLE
    // with the calibration table of the hardware: only its range
    if (whiteAvailable())
    {
        if (colorTemp > kCtTable[kCtCount - 1].kelvin)
            return kCtTable[kCtCount - 1].kelvin;
        if (colorTemp < kCtTable[0].kelvin)
            return kCtTable[0].kelvin;
        return colorTemp;
    }
#endif
    // Werte evtl auf Globalen Parameter setzen
    if (colorTemp > 8000)
        colorTemp = 8000;
    else if (colorTemp < 1000)
        colorTemp = 1000;
    return colorTemp;
}

void RGBWChannel::setSwitch(bool switchOn)
{
    _sceneNumberActive = 0;
    if (switchOn)
    {
        logDebugP("switch_ON");
        _brightness.setTargetValue(ParamLED_RGBW_ChBrightnessMin * VALUE_KNX_MULTIPLY, 1);
        // in case of stairway light
        if (ParamLED_RGBW_ChStairCaseActive && ParamLED_RGBW_ChStairCaseTrigger == 0)
        {
            setStairTime(delayTimerInit());
            setStairTrigger(1);
        }
        setStartupColor();

        _brightness.setTargetValue(dimmingValTarget(switchOn), dimmingTime(switchOn));
    }
    else
    {
        logDebugP("switch_OFF");
        // in case of stairway light
        if (ParamLED_RGBW_ChStairCaseActive && ParamLED_RGBW_ChStairCaseTrigger == 1)
        {
            setStairTime(delayTimerInit());
            setStairTrigger(1);
        }
        else
        {
            setLastOnValue(_brightness.value());
            setLastOnValueHue(_hue.value());
            setLastOnValueSat(_saturation.value());
#ifdef LEDMODULE_RGBW_CT_TABLE
            _lastOnCtMode = _ctMode;
            _lastOnCtKelvin = _ctKelvin.target();
#endif

            _brightness.setTargetValue(dimmingValTarget(switchOn), dimmingTime(switchOn));
        }
    }
    logDebugP("dimmingValTarget: %3X", dimmingValTarget(switchOn));
    logDebugP("dimmingTime: %5X", dimmingTime(switchOn));
    logDebugP("parammaxday: %5X", (ParamLED_RGBW_ChBrightnessMaxDay * VALUE_KNX_MULTIPLY));
    markBudgetRequest(dimmingTime(switchOn));
}

void RGBWChannel::setSwitchNoDim(bool switchOn)
{
    _sceneNumberActive = 0;
    if (switchOn)
    {
        logDebugP("switchNoDim_ON");
        setStartupColor();
        _brightness.setTargetValue(dimmingValTarget(switchOn), 1);
    }
    else
    {
        logDebugP("switchNoDim_OFF");
        setLastOnValue(_brightness.value());
        setLastOnValueHue(_hue.value());
        setLastOnValueSat(_saturation.value());
#ifdef LEDMODULE_RGBW_CT_TABLE
        _lastOnCtMode = _ctMode;
        _lastOnCtKelvin = _ctKelvin.target();
#endif
        _brightness.setTargetValue(dimmingValTarget(switchOn), 1);
    }
    markBudgetRequest(1);
}

void RGBWChannel::setHue(uint16_t hue)
{
    _sceneNumberActive = 0;
    logDebugP("setHue: %3X", hue);
#ifdef LEDMODULE_RGBW_CT_TABLE
    _ctMode = false;
#endif
    // hue max 16384
    _hue.setTargetValue(hue, dimmingTimeON());
    markBudgetRequest(dimmingTimeON());
}

void RGBWChannel::setSaturation(uint16_t saturation)
{
    _sceneNumberActive = 0;
    logDebugP("setSaturation: %3X", saturation);
#ifdef LEDMODULE_RGBW_CT_TABLE
    _ctMode = false;
#endif
    // saturation max 1024
    _saturation.setTargetValue(saturation, dimmingTimeON());
    markBudgetRequest(dimmingTimeON());
}

void RGBWChannel::setBrightness(uint16_t bright)
{
    _sceneNumberActive = 0;
    logDebugP("setBrightness: %3X", bright);
    bright = checkMinMaxBrightness(bright);
    _brightness.setTargetValue(bright, dimmingTimeON());
    markBudgetRequest(dimmingTimeON());
}

void RGBWChannel::setNight(bool night)
{

    if (ParamLED_RGBW_ChScenesDisableNightSw || (!ParamLED_RGBW_ChScenesDisableNightSw && _sceneNumberActive == 0))
    {
        _isNight = night;
        _brightness.setRange(ParamLED_RGB_ChBrightnessMin, dimmingValMax());

        if (!getNight())
        {
            logDebugP("Tag");
            RGBpicker(getDefaultColor());
            if (_brightness.value() == ParamLED_RGBW_ChBrightnessMaxNight * VALUE_KNX_MULTIPLY)
                _brightness.setTargetValue(ParamLED_RGBW_ChBrightnessMaxDay * VALUE_KNX_MULTIPLY, 2 * ParamLED_RGBW_ChLightDimmDayOnTime);
        }
        else
        {
            logDebugP("Nacht");
            RGBpicker(getDefaultColor());
            if (_brightness.value() > ParamLED_RGBW_ChBrightnessMaxNight * VALUE_KNX_MULTIPLY)
                _brightness.setTargetValue(ParamLED_RGBW_ChBrightnessMaxNight * VALUE_KNX_MULTIPLY, 2 * ParamLED_RGBW_ChLightDimmNightOnTime);
        }
    }
    markBudgetRequest(2 * dimmingTimeON());
}

void RGBWChannel::relDimUp(uint8_t stepCode)
{
    _sceneNumberActive = 0;
    uint16_t dimTime = _brightness.relDim(true, stepCode, dimmingValMax(), VALUE_KNX_COUNT - 1, ParamLED_RGBW_ChLightDimmRelTime);
    markBudgetRequest(dimTime);
}

void RGBWChannel::relDimDown(uint8_t stepCode)
{
    _sceneNumberActive = 0;
    uint16_t dimTime = _brightness.relDim(false, stepCode, dimmingValMin(), VALUE_KNX_COUNT - 1, ParamLED_RGBW_ChLightDimmRelTime);
    markBudgetRequest(dimTime);
}

void RGBWChannel::relDimStop()
{
    _sceneNumberActive = 0;
    _brightness.setTargetValue(_brightness.value(), 1);
}

void RGBWChannel::setColorTemperature(uint16_t colorTemp)
{
    _sceneNumberActive = 0;
    colorTemp = checkMinMaxColorTemp(colorTemp);
    logDebugP("ColorTemp: %5X", colorTemp);
    logDebugP("ColorTemp RGB: %8X", Colors::temp2rgb(colorTemp));

    // only change the colour (like TW channels): brightness stays as it is, so the light is not switched
    // on while off and a running brightness fade is not interrupted
#ifdef LEDMODULE_RGBW_CT_TABLE
    const bool wasCtMode = _ctMode; // setHue() leaves the mode
#endif
    Colors::HSV hsv = Colors::rgb2hsv(Colors::RGB(Colors::temp2rgb(colorTemp)));
    setHue(hsv._hue);
    setSaturation(hsv._sat);

#ifdef LEDMODULE_RGBW_CT_TABLE
    // hardware with a calibration table and a white output: show the colour temperature with RGB + W from the table.
    // Hue/saturation above follow it (RGB/HSV status, later colour commands start from there). From the RGB mode it
    // switches directly, between colour temperatures it fades.
    if (whiteAvailable())
    {
        _ctKelvin.setTargetValue(colorTemp, wasCtMode ? dimmingTimeON() : 0);
        _ctMode = true;
    }
#endif

    // Colour-temperature status is emitted from update() once the hue/saturation fade settles
    // (the derived value that the lamp actually shows), so it is no longer sent directly here.
}

void RGBWChannel::relDimUpColor(uint8_t stepCode)
{
    _sceneNumberActive = 0;
    logDebugP("relDim_UP");
    relDimColorTemp(true, stepCode);
}

void RGBWChannel::relDimDownColor(uint8_t stepCode)
{
    _sceneNumberActive = 0;
    logDebugP("relDim_DOWN");
    relDimColorTemp(false, stepCode);
}

void RGBWChannel::relDimStopColor()
{
    _sceneNumberActive = 0;
    logDebugP("relDim_STOP");
    _relColorTempActive = false;
}

void RGBWChannel::relDimColorTemp(bool up, uint8_t stepCode)
{
    // continue from the colour temperature being dimmed, otherwise start from the one closest to the current colour
    if (!_relColorTempActive)
    {
#ifdef LEDMODULE_RGBW_CT_TABLE
        if (_ctMode)
            _relColorTemp = DimmableValue<uint16_t>(_ctKelvin.value());
        else
#endif
            _relColorTemp = DimmableValue<uint16_t>(checkMinMaxColorTemp(Colors::rgb2temp(Colors::hsv2rgb(Colors::HSV(_hue.value(), _saturation.value(), VALUE_KNX_COUNT - 1)).toUint32())));
        _relColorTempHue = _hue.target();
        _relColorTempSat = _saturation.target();
        _relColorTempActive = true;
    }

    const uint16_t colorTempMin = checkMinMaxColorTemp(0);
    const uint16_t colorTempMax = checkMinMaxColorTemp(0xFFFF);
    uint16_t dimTime = _relColorTemp.relDim(up, stepCode, up ? colorTempMax : colorTempMin, colorTempMax - colorTempMin, ParamLED_RGBW_ChLightDimmRelTime);
    markBudgetRequest(dimTime);
}

void RGBWChannel::stepRelColorTemp(uint32_t timestamp)
{
    // another colour command took over hue/saturation: stop following the colour temperature
    if (_hue.target() != _relColorTempHue || _saturation.target() != _relColorTempSat)
    {
        _relColorTempActive = false;
        return;
    }

    const uint16_t colorTemp = _relColorTemp.step(timestamp);
    Colors::HSV hsv = Colors::rgb2hsv(Colors::RGB(Colors::temp2rgb(colorTemp)));
#ifdef LEDMODULE_RGBW_CT_TABLE
    if (whiteAvailable())
    {
        _ctKelvin.setTargetValue(colorTemp, 0);
        _ctMode = true;
    }
#endif
    _relColorTempHue = hsv._hue;
    _relColorTempSat = hsv._sat;
    _hue.setTargetValue(hsv._hue, 0);
    _saturation.setTargetValue(hsv._sat, 0);

    if (!_relColorTemp.dimming())
        _relColorTempActive = false;
}

void RGBWChannel::setRGB(uint32_t RGBvalue)
{
    _sceneNumberActive = 0;
    Colors::HSV hsv;
    Colors::RGB rgb;
    // LED_RGB = ko.value(DPT_Colour_RGB);
    logDebugP("raw: %06X", RGBvalue);
    rgb = Colors::RGB(RGBvalue);
    logDebugP("R: %05X, G: %05X B: %05X", rgb._red, rgb._green, rgb._blue);
    hsv = Colors::rgb2hsv(rgb);
    logDebugP("h: %d, s: %d v: %d", hsv._hue, hsv._sat, hsv._val);
    logDebugP("H: %d, S: %d V: %d", hsv.Hue(), hsv.Sat(), hsv.Val());

    setHue(hsv._hue);
    setSaturation(hsv._sat);
    // setBrightness(hsv.Val());
    setBrightness(hsv._val);

    //_hue.setTargetValue(hsv._hue, ParamLED_RGB_ChLightDimmDayOnTime);
    //_saturation.setTargetValue(hsv._sat, ParamLED_RGB_ChLightDimmDayOnTime);
    //_brightness.setTargetValue(hsv.Val(), ParamLED_RGB_ChLightDimmDayOnTime);

    logDebugP("HUE:%05X%", _hue.value());
    logDebugP("SAT:%05X%", _saturation.value());
    logDebugP("BRE:%05X%", _brightness.value());
}

void RGBWChannel::RGBpicker(uint8_t selection)
{
    logDebugP("color selection:%3X%", selection);
#ifdef LEDMODULE_RGBW_CT_TABLE
    _ctMode = false;
#endif
    logDebugP("Color DAY: %3X", ParamLED_RGBW_ChColorDay);
    logDebugP("Color NIGHT: %3X", ParamLED_RGBW_ChColorNight);
    switch (selection)
    {
        case 1:
            /* color rot */
            logDebugP("color rot");
            _hue.setTargetValue(0, ParamLED_RGBW_ChLightDimmDayOnTime);
            _saturation.setTargetValue(1024, ParamLED_RGBW_ChLightDimmDayOnTime);
            break;
        case 2:
            /* color  orange*/
            logDebugP("color orange");
            _hue.setTargetValue(1365, ParamLED_RGBW_ChLightDimmDayOnTime);
            _saturation.setTargetValue(1024, ParamLED_RGBW_ChLightDimmDayOnTime);
            break;
        case 3:
            /* color  gelb*/
            logDebugP("color gelb");
            _hue.setTargetValue(2730, ParamLED_RGBW_ChLightDimmDayOnTime);
            _saturation.setTargetValue(1024, ParamLED_RGBW_ChLightDimmDayOnTime);
            break;
        case 4:
            /* color  gelbgrün*/
            logDebugP("color gelbgrün");
            _hue.setTargetValue(4095, ParamLED_RGBW_ChLightDimmDayOnTime);
            _saturation.setTargetValue(1024, ParamLED_RGBW_ChLightDimmDayOnTime);
            break;
        case 5:
            /* color  grün*/
            logDebugP("color grün");
            _hue.setTargetValue(5460, ParamLED_RGBW_ChLightDimmDayOnTime);
            _saturation.setTargetValue(1024, ParamLED_RGBW_ChLightDimmDayOnTime);
            break;
        case 6:
            /* color  aquamarin*/
            logDebugP("color aquamarin");
            _hue.setTargetValue(6825, ParamLED_RGBW_ChLightDimmDayOnTime);
            _saturation.setTargetValue(1024, ParamLED_RGBW_ChLightDimmDayOnTime);
            break;
        case 7:
            /* color  türkis*/
            logDebugP("color türkis");
            _hue.setTargetValue(8190, ParamLED_RGBW_ChLightDimmDayOnTime);
            _saturation.setTargetValue(1024, ParamLED_RGBW_ChLightDimmDayOnTime);
            break;
        case 8:
            /* color  mint*/
            logDebugP("color mint");
            _hue.setTargetValue(9555, ParamLED_RGBW_ChLightDimmDayOnTime);
            _saturation.setTargetValue(1024, ParamLED_RGBW_ChLightDimmDayOnTime);
            break;
        case 9:
            /* color  blau*/
            logDebugP("color blau");
            _hue.setTargetValue(10920, ParamLED_RGBW_ChLightDimmDayOnTime);
            _saturation.setTargetValue(1024, ParamLED_RGBW_ChLightDimmDayOnTime);
            break;
        case 10:
            /* color  lila*/
            logDebugP("color lila");
            _hue.setTargetValue(12285, ParamLED_RGBW_ChLightDimmDayOnTime);
            _saturation.setTargetValue(1024, ParamLED_RGBW_ChLightDimmDayOnTime);
            break;
        case 11:
            /* color  rosa*/
            logDebugP("color rosa");
            _hue.setTargetValue(13650, ParamLED_RGBW_ChLightDimmDayOnTime);
            _saturation.setTargetValue(1024, ParamLED_RGBW_ChLightDimmDayOnTime);
            break;
        case 12:
            /* color  violett*/
            logDebugP("color violett");
            _hue.setTargetValue(15015, ParamLED_RGBW_ChLightDimmDayOnTime);
            _saturation.setTargetValue(1024, ParamLED_RGBW_ChLightDimmDayOnTime);
            break;
        case 13:
            /* color  weiß*/
            logDebugP("color weiß");
            _hue.setTargetValue(0, ParamLED_RGBW_ChLightDimmDayOnTime);
            _saturation.setTargetValue(0, ParamLED_RGBW_ChLightDimmDayOnTime);
            break;
        case 14:
            /* color  random steady*/
            logDebugP("color random steady");
            _hue.setTargetValue(random(0x3FFF), ParamLED_RGBW_ChLightDimmDayOnTime);
            _saturation.setTargetValue(1024, ParamLED_RGBW_ChLightDimmDayOnTime);
            break;
        case 15:
            /* color  random changing*/
            logDebugP("color random changing");
            _hue.setTargetValue(random(0x3FFF), ParamLED_RGBW_ChLightDimmDayOnTime);
            _saturation.setTargetValue(1024, ParamLED_RGBW_ChLightDimmDayOnTime);
            break;
        case 16:
            /* color  custom*/
            logDebugP("color custom");
            _hue.setTargetValue(0, ParamLED_RGBW_ChLightDimmDayOnTime);
            _saturation.setTargetValue(1024, ParamLED_RGBW_ChLightDimmDayOnTime);
            break;
        case 17:
            /* color temperature */
            logDebugP("color temperature");
            /*
                  Colors::HSV hsv;
                  if ( !RGB_night() )
                        {
                        hsv = Colors::rgb2hsv( Colors::temp2rgb(ParamLED_RGB_ChColorDay) );
                        _hue.setTargetValue( hsv._hue  , ParamLED_RGB_ChLightDimmDayOnTime);
                        _saturation.setTargetValue( hsv._sat  , ParamLED_RGB_ChLightDimmDayOnTime);
                        }
                  if (  RGB_night() )
                        {
                        hsv = Colors::rgb2hsv( Colors::temp2rgb(ParamLED_RGB_ChColorNight) );
                        _hue.setTargetValue( hsv._hue  , ParamLED_RGB_ChLightDimmTimeNightON);
                        _saturation.setTargetValue( hsv._sat  , ParamLED_RGB_ChLightDimmTimeNightON);
                        }
            */
            break;

        default:
            break;
    }
}

void RGBWChannel::setHSV(uint32_t HSVvalue)
{
    _sceneNumberActive = 0;
    Colors::HSV hsv;
    Colors::RGB rgb;
    hsv = Colors::HSV(HSVvalue);
    logDebugP("H: %d, S: %d V: %d", hsv._hue >> 2, hsv._sat, hsv._val);
    rgb = Colors::hsv2rgb(hsv);
    logDebugP("R: %02X, G: %02X B: %02X", rgb._red, rgb._green, rgb._blue);

    setHue(hsv._hue);
    setSaturation(hsv._sat);
    // setBrightness(hsv.Val());
    setBrightness(hsv._val);

    //_hue.setTargetValue(hsv._hue, ParamLED_RGB_ChLightDimmDayOnTime);
    //_saturation.setTargetValue(hsv._sat, ParamLED_RGB_ChLightDimmDayOnTime);
    //_brightness.setTargetValue(hsv.Val(), ParamLED_RGB_ChLightDimmDayOnTime);
}

#ifdef LEDMODULE_RGBW_CT_TABLE
void RGBWChannel::outputColorTemp(uint16_t kelvin, uint16_t brightness)
{
    // segment of the table, linear between its points
    size_t i = 1;
    while (i < kCtCount - 1 && kelvin > kCtTable[i].kelvin)
        i++;
    const CtPoint& a = kCtTable[i - 1];
    const CtPoint& b = kCtTable[i];
    int32_t span = (int32_t)b.kelvin - (int32_t)a.kelvin;
    int32_t pos = (int32_t)kelvin - (int32_t)a.kelvin;
    if (pos < 0)
        pos = 0;
    if (pos > span)
        pos = span;

    // the dimming curve applies to the brightness only, like in the TW channel: the table levels are then mixed
    // linearly, so the ratio of the channels (the calibrated colour) stays the same at every brightness
    const uint32_t bright = _pDimmer->scale(brightness, (HWDimmer::DimLUTType)ParamLED_RGBW_ChDimCurve);

    for (uint8_t c = 0; c < 4; c++)
    {
        int32_t level = span > 0 ? a.level[c] + ((int32_t)b.level[c] - (int32_t)a.level[c]) * pos / span : a.level[c];
        // table level (0..LEDMODULE_RGBW_CT_TABLE_MAX) times the curved brightness (0..dimmer range)
        uint16_t value = (uint16_t)((uint32_t)level * bright / LEDMODULE_RGBW_CT_TABLE_MAX);
        if (_pHWChannels[c] < LED_ChannelCount)
            _pDimmer->setLevel(value, _pHWChannels[c]);
    }
}
#endif

bool RGBWChannel::getCO1()
{
    return ParamLED_RGBW_ChCO1;
}

bool RGBWChannel::getCO2()
{
    return ParamLED_RGBW_ChCO2;
}

bool RGBWChannel::getCO3()
{
    return ParamLED_RGBW_ChCO3;
}

// EOF