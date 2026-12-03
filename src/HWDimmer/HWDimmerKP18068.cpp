#include "OpenKNX.h" // hardware.h: selects the driver
#ifdef LEDMODULE_DIMMER_KP18068

    #include "HWDimmerKP18068.h"

namespace
{
    constexpr uint8_t kFrameLen = 14;
    constexpr uint8_t kMaxRetries = 3;
    constexpr uint32_t kHalfBitUs = 5;
    constexpr uint32_t kRetryIntervalMs = 2000;

    // working mode (byte 0, bits 6-5)
    constexpr uint8_t kModeStandby = 0b00;
    constexpr uint8_t kModeRgbCw = 0b11;

    constexpr uint8_t kOutputMasks[] = {LEDMODULE_KP18068_OUTPUTS};

    // every byte: 7 data bits (7..1) plus a parity flag in bit 0 that makes the number of set bits even
    uint8_t withParity(uint8_t b)
    {
        b &= 0xFE;
        return b | (__builtin_popcount(b) & 1);
    }
} // namespace

    // defaults: values of the Shelly Multicolor Bulb Gen3 stock firmware
    #ifndef LEDMODULE_KP18068_RGB_CURRENT
        #define LEDMODULE_KP18068_RGB_CURRENT 5 // OUT1-3: (code + 1) * 1.5 mA = 9 mA
    #endif
    #ifndef LEDMODULE_KP18068_CW_CURRENT
        #define LEDMODULE_KP18068_CW_CURRENT 11 // OUT4-5: code * 2.5 mA = 27.5 mA
    #endif
    #ifndef LEDMODULE_KP18068_RGB_CHOP
        #define LEDMODULE_KP18068_RGB_CHOP 0 // OUT1-3: 0 analog dimming, 1 chopping
    #endif
    #ifndef LEDMODULE_KP18068_CHOP_FREQUENCY
        #define LEDMODULE_KP18068_CHOP_FREQUENCY 0 // 0 4 kHz, 1 2 kHz, 2 1 kHz, 3 500 Hz
    #endif

/**
 * @brief Construct a new HWDimmerKP18068 object
 *
 * @param numChannels hardware channels of the LED module (entries of LEDMODULE_KP18068_OUTPUTS)
 */
HWDimmerKP18068::HWDimmerKP18068(uint8_t numChannels) : HWDimmer(numChannels)
{
    static_assert(sizeof(kOutputMasks) == LEDMODULE_MAX_LIGHT_CHANNELS, "LEDMODULE_KP18068_OUTPUTS needs one mask per hardware channel");
    pinMode(LEDMODULE_KP18068_SCL_PIN, OUTPUT);
    pinMode(LEDMODULE_KP18068_SDA_PIN, OUTPUT);
    _dataIsInput = false;
    _busReady = busReset();
    _dirty = true;
    loopHardware(); // standby frame: the outputs are off until the first command
    logDebugP("KP18068 on SDA %u, SCL %u: bus %s", LEDMODULE_KP18068_SDA_PIN, LEDMODULE_KP18068_SCL_PIN, _busReady ? "ok" : "FAILED");
}

/**
 * @brief Set level of selected hardware channel: stores the outputs, loopHardware() sends the frame
 */
void HWDimmerKP18068::setLevelInternal(uint16_t level, uint8_t channel)
{
    if (channel >= numChannels || channel >= sizeof(kOutputMasks))
        return;
    level = min(getLevel(channel), (uint16_t)DIM_RANGE);
    for (uint8_t out = 0; out < NUM_OUTPUTS; out++)
    {
        if ((kOutputMasks[channel] & (1 << out)) && _outputs[out] != level)
        {
            _outputs[out] = level;
            _dirty = true;
        }
    }
}

void HWDimmerKP18068::loopHardware()
{
    if (!_dirty)
        return;
    // after a failure wait a bit instead of retrying (and logging) on every loop
    if (_failed && !delayCheck(_lastAttempt, kRetryIntervalMs))
        return;
    _lastAttempt = delayTimerInit();
    if (!_busReady)
        _busReady = busReset();
    if (!_busReady)
    {
        logErrorP("Bus reset failed (SDA stuck low?)");
        _failed = true;
        return;
    }
    if (sendFrame())
    {
        _dirty = false;
        _failed = false;
    }
    else
    {
        _busReady = false; // reset the bus and retry later
        _failed = true;
    }
}

bool HWDimmerKP18068::sendFrame()
{
    bool allZero = true;
    for (uint16_t v : _outputs)
        allZero = allZero && v == 0;

    uint8_t f[kFrameLen] = {};
    // byte 0: [7] address id, [6:5] mode, [4:1] start address 0
    f[0] = (1 << 7) | ((allZero ? kModeStandby : kModeRgbCw) << 5);
    // byte 1: line compensation off
    f[1] = 0;
    // byte 2: [7:6] chopping frequency, [5:1] OUT1-3 current
    f[2] = ((LEDMODULE_KP18068_CHOP_FREQUENCY & 0x03) << 6) | ((LEDMODULE_KP18068_RGB_CURRENT & 0x1F) << 1);
    // byte 3: [7] chopping dimming OUT1-3, [6] RC filter off, [5:1] OUT4-5 current
    f[3] = ((LEDMODULE_KP18068_RGB_CHOP ? 1 : 0) << 7) | (1 << 6) | ((LEDMODULE_KP18068_CW_CURRENT & 0x1F) << 1);
    if (allZero)
        f[2] = 1 << 1; // minimal current in standby
    // bytes 4-13: per output the upper 5 bits, then the lower 5 bits of the 10 bit value
    for (uint8_t i = 0; i < NUM_OUTPUTS; i++)
    {
        f[4 + i * 2] = ((_outputs[i] >> 5) & 0x1F) << 1;
        f[5 + i * 2] = (_outputs[i] & 0x1F) << 1;
    }
    for (uint8_t &b : f)
        b = withParity(b);

    busStart();
    bool ok = true;
    for (uint8_t i = 0; i < kFrameLen && ok; i++)
    {
        ok = false;
        for (uint8_t attempt = 0; attempt < kMaxRetries && !ok; attempt++)
            ok = busWriteByte(f[i]);
        if (!ok)
            logErrorP("No ACK for byte %u (0x%02X)", i, f[i]);
    }
    busStop();
    return ok;
}

// ---- bit-banged bus: SCL push-pull, SDA push-pull while sending and input with pull-up only for the ACK ----

void HWDimmerKP18068::clock(bool level)
{
    digitalWrite(LEDMODULE_KP18068_SCL_PIN, level);
}

void HWDimmerKP18068::dataOut(bool level)
{
    if (_dataIsInput)
    {
        pinMode(LEDMODULE_KP18068_SDA_PIN, OUTPUT);
        _dataIsInput = false;
    }
    digitalWrite(LEDMODULE_KP18068_SDA_PIN, level);
}

bool HWDimmerKP18068::dataIn()
{
    if (!_dataIsInput)
    {
        pinMode(LEDMODULE_KP18068_SDA_PIN, INPUT_PULLUP);
        _dataIsInput = true;
    }
    return digitalRead(LEDMODULE_KP18068_SDA_PIN);
}

bool HWDimmerKP18068::busReset()
{
    clock(false);
    // up to 9 clock pulses release a chip that holds SDA low
    for (int i = 0; i < 9 && !dataIn(); i++)
    {
        clock(true);
        delayMicroseconds(kHalfBitUs);
        clock(false);
        delayMicroseconds(kHalfBitUs);
    }
    if (!dataIn())
        return false;
    // a start/stop pair keeps the chip from misreading the first real start condition
    busStart();
    busStop();
    return true;
}

void HWDimmerKP18068::busStart()
{
    dataOut(true);
    clock(true);
    delayMicroseconds(kHalfBitUs);
    dataOut(false);
    delayMicroseconds(kHalfBitUs);
    clock(false);
    delayMicroseconds(kHalfBitUs);
}

void HWDimmerKP18068::busStop()
{
    dataOut(false);
    delayMicroseconds(kHalfBitUs);
    clock(true);
    delayMicroseconds(kHalfBitUs);
    dataOut(true);
    delayMicroseconds(kHalfBitUs);
}

bool HWDimmerKP18068::busWriteByte(uint8_t value)
{
    for (uint8_t mask = 0x80; mask != 0; mask >>= 1)
    {
        dataOut((value & mask) != 0);
        delayMicroseconds(kHalfBitUs / 2 + 1);
        clock(true);
        delayMicroseconds(kHalfBitUs);
        clock(false);
        delayMicroseconds(kHalfBitUs / 2 + 1);
    }
    // 9th clock: the chip pulls SDA low as ACK
    dataIn();
    delayMicroseconds(kHalfBitUs / 2 + 1);
    clock(true);
    delayMicroseconds(kHalfBitUs);
    bool ack = !dataIn();
    clock(false);
    delayMicroseconds(kHalfBitUs); // let the chip release SDA before it is driven again
    #ifdef LEDMODULE_KP18068_IGNORE_ACK
    return true;
    #else
    return ack;
    #endif
}

uint16_t HWDimmerKP18068::scale(uint16_t level, HWDimmer::DimLUTType lutType)
{
    return dimLUT[lutType].Val(level);
}

uint16_t HWDimmerKP18068::getScaleMax(HWDimmer::DimLUTType lutType)
{
    return dimLUT[lutType].Max();
}

std::string HWDimmerKP18068::logPrefix()
{
    return "KP18068";
}

bool HWDimmerKP18068::checkConnection()
{
    return !_failed;
}

void HWDimmerKP18068::reconnect()
{
    logInfoP("Reset bus as the connection is back");
    _busReady = busReset();
    _dirty = true;
}

void HWDimmerKP18068::outputLUT()
{
    for (int i = 0; i < VALUE_KNX_COUNT; i++)
        logDebugP("Count%d: %d", i, dimLUT[0].Val(i));
}

void HWDimmerKP18068::runTestMode()
{
    logDebugP("Running LED hardware test mode for KP18068: each output for 2 s, then all off");
    logIndentUp();
    for (uint8_t out = 0; out < NUM_OUTPUTS; out++)
    {
        for (uint8_t i = 0; i < NUM_OUTPUTS; i++)
            _outputs[i] = i == out ? DIM_RANGE : 0;
        logDebugP("OUT%u on: %s", out + 1, sendFrame() ? "ok" : "no ACK");
        delay(2000);
    }
    for (uint16_t &v : _outputs)
        v = 0;
    logDebugP("All off: %s", sendFrame() ? "ok" : "no ACK");
    // restore the levels of the channels
    for (uint8_t ch = 0; ch < numChannels; ch++)
        setLevelInternal(getLevel(ch), ch);
    _dirty = true;
    logIndentDown();
}

/**
 * @brief Lookup tables to map the 4096 KNX levels to the 10 bit outputs
 *  0: Linear, 1: logarithmic x^1.5, 2: logarithmic x^2
 */
const HWDimmer::LUT<VALUE_KNX_COUNT> HWDimmer::dimLUT[] = {HWDimmer::LUT<VALUE_KNX_COUNT>(DIM_RANGE, 1.0), HWDimmer::LUT<VALUE_KNX_COUNT>(DIM_RANGE, 1.5), HWDimmer::LUT<VALUE_KNX_COUNT>(DIM_RANGE, 2)};

#endif
