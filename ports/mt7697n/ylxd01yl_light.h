// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include "ylxd01yl_pwm.h"

#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
namespace ylxd01yl {
constexpr unsigned kColdMired = 153;
constexpr unsigned kWarmMired = 370;
struct Duties { uint32_t warm, cold, night; };
struct Calibration { unsigned kelvin; float warm, cold; }; // percent
constexpr float hundredths(unsigned value) { return value/100.0f; }
#ifdef MT7697_LAMP_CEILING3
// Yeelight Ceiling 3 (yeelink.light.ceiling3) stock 2.0.2_0048 table at
// 0x10140528 (rows: warm, cold, unused, unused, kelvin). Converter 0x100ec71c
// uses the same algorithm and parameters as 1.5.9_0189; only the points differ.
constexpr Calibration calibration[] = {
  {2700, 0x1.9p+6f, 0x0p+0f},
  {3000, 0x1.52050ap+6f, 0x1.86c60ap-4f},
  {3200, 0x1.3dc6acp+6f, 0x1.261fa2p+3f},
  {3400, 0x1.22bd64p+6f, 0x1.0c9b94p+4f},
  {4000, 0x1.a2a246p+5f, 0x1.357024p+5f},
  {4500, 0x1.2cf59cp+5f, 0x1.adb92cp+5f},
  {5000, 0x1.844664p+4f, 0x1.0a4074p+6f},
  {5500, 0x1.b03a2ap+3f, 0x1.301172p+6f},
  {5800, 0x1.4a9848p+3f, 0x1.3acbaep+6f},
  {6000, 0x1.cc3fd8p+1f, 0x1.52e428p+6f},
  {6500, 0x0p+0f, 0x1.9p+6f}
};
#elif defined(MT7697_LAMP_CEILING4)
// Yeelight Ceiling 4 (yeelink.light.ceiling4) stock 2.0.2_0056 table at
// 0x10144018, same row layout and converter code (0x100eeef8) as the Ceiling 3.
// Its floor at +0x154/+0x158 is 10% instead of 8% (kFloorPercent).
constexpr Calibration calibration[] = {
  {2700, 0x1.9p+6f, 0x0p+0f},
  {3000, 0x1.50c77ap+6f, 0x1.ffb2dep+2f},
  {3200, 0x1.305ebap+6f, 0x1.f924acp+3f},
  {3400, 0x1.1427f8p+6f, 0x1.766486p+4f},
  {4000, 0x1.8ab816p+5f, 0x1.5fa7b6p+5f},
  {4500, 0x1.19ded4p+5f, 0x1.cf8f62p+5f},
  {5000, 0x1.666d8p+4f, 0x1.15abf6p+6f},
  {5500, 0x1.809a9ep+3f, 0x1.34f822p+6f},
  {5800, 0x1.27e24ep+3f, 0x1.42d502p+6f},
  {6000, 0x1.9d51bap+1f, 0x1.60fabep+6f},
  {6500, 0x0p+0f, 0x1.9p+6f}
};
#else
// Stock 1.5.9_0189 table at 0x1012be60.
constexpr Calibration calibration[] = {
  {2700,hundredths(10000),hundredths(0)}, {3000,hundredths(7911),hundredths(999)},
  {3200,hundredths(7162),hundredths(1689)}, {3400,hundredths(6526),hundredths(2348)},
  {4000,hundredths(4853),hundredths(4114)}, {4500,hundredths(3599),hundredths(5324)},
  {5000,hundredths(2475),hundredths(6348)}, {5500,hundredths(1579),hundredths(7182)},
  {5800,hundredths(1335),hundredths(7422)}, {6000,hundredths(800),hundredths(8091)},
  {6500,hundredths(0),hundredths(10000)}
};
#endif

inline float interpolate(float x, const Calibration& a, const Calibration& b,
                         const Calibration& c, bool warm) {
  const float x1=a.kelvin, x2=b.kelvin, x3=c.kelvin;
  const float y1=warm?a.warm:a.cold;
  const float y2=warm?b.warm:b.cold;
  const float y3=warm?c.warm:c.cold;
  return y1*(x-x2)*(x-x3)/((x1-x2)*(x1-x3)) +
         y2*(x-x3)*(x-x1)/((x2-x3)*(x2-x1)) +
         y3*(x-x1)*(x-x2)/((x3-x1)*(x3-x2));
}

// Stock converter 0x100f0d90 and correction 0x100f0cc8. Brightness is a
// linear fraction. A nonzero channel occupies floor..100% electrical duty
// (8%, Ceiling 4: 10%; both read from the table's +0x154/+0x158 floats);
// zero is a separate off state, not a floor brightness clamp.
inline Duties daylightFraction(unsigned kelvin, float brightness) {
  if (brightness > 1.0f) brightness = 1.0f;
  if (brightness <= 0.0f) return {0,0,0};
  if (kelvin < 2700) kelvin = 2700;
  if (kelvin >= 6400) kelvin = 6500;
  unsigned i = 0;
  while (i < 10 && kelvin >= calibration[i+1].kelvin) ++i;
  float warm=calibration[i].warm, cold=calibration[i].cold;
  // Stock holds the endpoint intervals constant. Interior intervals use
  // three-point interpolation, excluding the pure-cold endpoint.
  if (i != 0 && i < 9) {
    if (i == 8) --i;
    warm=interpolate(kelvin,calibration[i],calibration[i+1],calibration[i+2],true);
    cold=interpolate(kelvin,calibration[i],calibration[i+1],calibration[i+2],false);
    if (warm < kFloorPercent) { warm=0; cold=100; }
    if (cold < kFloorPercent) { cold=0; warm=100; }
  }
  const auto duty = [brightness](float coefficient) -> uint32_t {
    if (coefficient == 0) return 0;
    // Preserve the stock float operations, including its fused multiply-add.
    // Cancelling total/total changes rounding by one count on some inputs.
    const float uncorrected=(coefficient/100.0f*brightness)*kPeriodCounts;
    const float normalized=uncorrected/kPeriodCounts;
    constexpr float share=kFloorPercent/100.0f;
    const float corrected=__builtin_fmaf(-(share-1.0f),normalized,share);
    return uint32_t(corrected*kPeriodCounts+0.49f);
  };
  return {duty(warm),duty(cold),0};
}

inline Duties daylight(unsigned kelvin, unsigned brightness) {
  return daylightFraction(kelvin, (brightness > 1023 ? 1023 : brightness)/1023.0f);
}

inline uint32_t nightFraction(float brightness) {
  if (brightness > 1.0f) brightness = 1.0f;
  if (brightness <= 0.0f) return 0;
  return uint32_t(brightness*kNightPeriodCounts+0.49f);
}

// Product transition setup sets minimumbrightness15 for daylight, 0 for night.
// Keep the stock single-precision operation order, including its two FMAs.
inline float brightnessFraction(unsigned percent, unsigned minimum) {
  if (!percent) return 0;
  if (percent > 100) percent=100;
  if (!minimum) return percent/100.0f;
  const float m=minimum;
  const float intercept=__builtin_fmaf(-m,100.0f,100.0f)/-99.0f;
  const float slope=(m-100.0f)/-99.0f;
  return __builtin_fmaf(float(percent),slope,intercept)/100.0f;
}

inline Duties target(unsigned kelvin, unsigned percent, bool night) {
  return night ? Duties{0,0,nightFraction(brightnessFraction(percent,0))} :
                 daylightFraction(kelvin,brightnessFraction(percent,15));
}

// Input is the current faded/gamma-corrected Tasmota CCT frame, cold first.
// Derive temperature from this frame, not from the final requested CT.
inline Duties frame(unsigned cold, unsigned warm, bool night) {
  if (cold > 1023) cold = 1023;
  if (warm > 1023) warm = 1023;
  const unsigned total = cold+warm;
  if (!total) return {0,0,0};
  const unsigned brightness = total > 1023 ? 1023 : total;
  if (night) return {0,0,nightFraction(brightness/1023.0f)};
  if (!warm) return daylight(6500,brightness);
  if (!cold) return daylight(2700,brightness);
  const unsigned mired = kColdMired +
      ((kWarmMired-kColdMired)*warm + total/2)/total;
  return daylight(1000000u/mired,brightness);
}
}
#pragma GCC pop_options
