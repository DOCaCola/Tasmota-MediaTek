// SPDX-License-Identifier: GPL-3.0-or-later
#include "../ylxd01yl_light.h"
#include <cassert>
#include <cstdio>
#ifdef MT7697_LAMP_CEILING3
#include "stock_ceiling3_vectors.h"
#elif defined(MT7697_LAMP_CEILING4)
#include "stock_ceiling4_vectors.h"
#else
#include "stock_light_vectors.h"
#endif
#ifdef MT7697_LAMP_CEILING3
// Ceiling 3 stock rounds each channel up by 0.49 count: 221 full-brightness
// targets between 4305 K and 4577 K reach 4001-4002 combined counts.
constexpr unsigned kMaxDaylight = 4002;
#elif defined(MT7697_LAMP_CEILING4)
// Ceiling 4 stock adds its 10% floor to both channels: up to 4163 combined
// counts (4162 K, 100%), still inside the PWM envelope kMaxCombinedCounts.
constexpr unsigned kMaxDaylight = 4163;
#else
constexpr unsigned kMaxDaylight = 4000;
#endif
int main() {
  using namespace ylxd01yl;
  static_assert(kMaxDaylight<=kMaxCombinedCounts, "daylight inside the PWM envelope");
  assert(frame(0,0,false).warm == 0);
  assert(frame(1023,0,false).cold == 4000);
  assert(frame(0,1023,false).warm == 4000);
  assert(frame(1023,1023,false).warm + frame(1023,1023,false).cold <= kMaxDaylight);
  for (const auto& p : stock_vectors) {
    const auto d = daylightFraction(p.kelvin,p.percent/100.0f);
    assert(d.warm == p.warm && d.cold == p.cold);
  }
  // Sweep the complete physical temperature and brightness domain.
  for (unsigned k=2700; k<=6500; ++k) {
    Duties prev = {};
    for (unsigned b=0; b<=1023; ++b) {
      const auto d=daylight(k,b);
      assert(d.warm+d.cold<=kMaxDaylight && !d.night);
      assert(!d.warm || d.warm>=kFloorCounts);
      assert(!d.cold || d.cold>=kFloorCounts);
      assert(!b || d.warm || d.cold);
      assert(d.warm>=prev.warm && d.cold>=prev.cold);
      prev=d;
    }
  }
  for (unsigned c=0;c<=1023;++c) {
    for (unsigned w=0;w<=1023;++w) {
      const auto day=frame(c,w,false), night=frame(c,w,true);
      assert(day.warm+day.cold<=kMaxDaylight && !day.night);
      assert(!night.warm && !night.cold && night.night<=kNightPeriodCounts);
    }
  }
  assert(daylight(0,1023).warm==4000);
  assert(daylight(10000,1023).cold==4000);
  for (unsigned b=0;b<=100;++b) assert(nightFraction(b/100.0f)==b*kNightPeriodCounts/100);
  puts("Lamp calibration anchors, full-range bounds, brightness monotonicity and mode isolation passed");
}
