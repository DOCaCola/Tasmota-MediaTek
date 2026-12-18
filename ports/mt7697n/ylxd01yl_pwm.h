// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

#if defined(MT7697_LAMP_CEILING3) && defined(MT7697_LAMP_CEILING4)
#error "Select one lamp calibration"
#endif

namespace ylxd01yl {
constexpr uint32_t kFrequencyHz = 10000;
constexpr uint32_t kPeriodCounts = 4000;
#ifdef MT7697_LAMP_CEILING4
// Ceiling 4 stock 2.0.2_0056 PWM table 0x101509b8: daylight 10 kHz, night LED
// and the three ambient (RGB) channels 20 kHz. Daylight table 0x10144018 has a
// 10% floor at +0x154/+0x158.
constexpr uint32_t kNightFrequencyHz = 20000;
constexpr uint32_t kNightPeriodCounts = 2000;
constexpr float kFloorPercent = 10.0f;
constexpr unsigned kChannels = 6;
#else
constexpr uint32_t kNightFrequencyHz = kFrequencyHz;
constexpr uint32_t kNightPeriodCounts = kPeriodCounts;
constexpr float kFloorPercent = 8.0f;
constexpr unsigned kChannels = 3;
#endif
// Stock daylight fades substitute floor% of the period for a zero endpoint
// (dl_interpolate 0x100ee734 on the Ceiling 4): 320 counts at 8%, 400 at 10%.
constexpr uint32_t kFloorCounts = uint32_t(kFloorPercent/100.0f*float(kPeriodCounts));
constexpr uint32_t kMaxCombinedCounts = kPeriodCounts + kFloorCounts;
static_assert(kFloorCounts == (kFloorPercent == 8.0f ? 320 : 400), "stock floor counts");
#ifdef MT7697_LAMP_CEILING4
// Ambient outputs: 2000 counts each. Stock caps 7.6 W·r + 5.8 W·g + 5.5 W·b (per full
// duty) at 7 W before rounding each channel up by at most 0.49 count; in tenths of a
// watt-count that is 76r + 58g + 55b <= 140000 + 93.
constexpr uint32_t kAmbientPeriodCounts = 2000;
constexpr uint32_t kAmbientPowerBound = 140093;
constexpr uint32_t ambientPower(uint32_t r, uint32_t g, uint32_t b) { return 76*r + 58*g + 55*b; }
#endif

struct PwmStatus {
  uint32_t duty[kChannels] = {}, frequency[kChannels] = {};
  bool running[kChannels] = {};
};

// Counts are calibrated hardware duties, not brightness or color temperature.
// The caller must apply the stock calibration before using this backend.
// Channel order: warm, cold, night, then (Ceiling 4) ambient red, green, blue.
class Pwm {
 public:
  bool begin();
  bool daylight(uint32_t warm, uint32_t cold);
  bool night(uint32_t duty);
#ifdef MT7697_LAMP_CEILING4
  // Calibrated ambient counts (ylxd01yl_ambient.h); independent of the white group.
  bool ambient(uint32_t red, uint32_t green, uint32_t blue);
#endif
  bool off();
  bool status(PwmStatus& result) const;

 private:
  bool apply(const uint32_t (&next)[kChannels]);
  bool white(uint32_t warm, uint32_t cold, uint32_t night);
  bool shutdown();
  bool ready_ = false;
  uint32_t duties_[kChannels] = {};
};
}  // namespace ylxd01yl
