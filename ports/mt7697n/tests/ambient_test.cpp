// SPDX-License-Identifier: GPL-3.0-or-later
// Ceiling 4 ambient (RGB) light: stock conversion vectors, power envelope over the whole
// colour space, and the stock per-channel fade.
#include "../ylxd01yl_ambient.h"
#include "../ylxd01yl_pwm.h"
#include "stock_ceiling4_ambient.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
int main() {
  using namespace ylxd01yl;
  for (const auto& v : stock_ambient) {
    const auto o = ambient(v.r, v.g, v.b, v.percent);
    assert(o.r == v.pwm[0] && o.g == v.pwm[1] && o.b == v.pwm[2]);
  }
  for (const auto& v : stock_ambient_fades) {
    for (unsigned i = 0; i < 3; ++i)
      assert(scalar(v.start[i], v.end[i], v.k, v.n, v.previous[i], v.cubic) == v.result[i]);
  }
  // Every colour at the brightness levels where the cap and the balancer act.
  for (unsigned percent : {1u, 39u, 100u}) {
    for (uint32_t c = 0; c < (1u << 24); ++c) {
      const auto o = ambient(c & 255, (c >> 8) & 255, c >> 16, percent);
      assert(o.r <= kAmbientPeriodCounts && o.g <= kAmbientPeriodCounts &&
             o.b <= kAmbientPeriodCounts);
      assert(ambientPower(o.r, o.g, o.b) <= kAmbientPowerBound);
    }
  }
  const auto red = ambient(255, 0, 0, 100);
  assert(red.r == 1842 && !red.g && !red.b);   // 7.6 W channel capped to 7 W
  const auto black = ambient(0, 0, 0, 100);
  assert(!black.r && !black.g && !black.b);
  for (unsigned c = 0; c < 256; c += 15) {
    const auto off = ambient(c, 255 - c, c / 2, 0);
    assert(!off.r && !off.g && !off.b);
  }

  // Fade: linear while brightness is unchanged, cubic when it changes (like the night LED).
  AmbientFade f;
  f.set({1000, 0, 0}, 50, 0, 0);
  assert(equal(f.current(), Rgb{1000, 0, 0}) && !f.active());
  f.set({0, 1000, 500}, 50, 500, 0);
  f.poll(0);
  assert(equal(f.current(), Rgb{scalar(1000, 0, 1, 50, 1000, false), scalar(0, 1000, 1, 50, 0, false),
                                scalar(0, 500, 1, 50, 0, false)}));
  f.poll(500);
  assert(equal(f.current(), Rgb{0, 1000, 500}) && !f.active());
  f.set({0, 2000, 1000}, 100, 500, 1000);
  f.poll(1000);
  assert(equal(f.current(), Rgb{0, scalar(1000, 2000, 1, 50, 1000, true), scalar(500, 1000, 1, 50, 500, true)}));
  f.poll(0xfffffff0u);  // wrap: elapsed time is unsigned
  f.off();
  assert(equal(f.current(), Rgb{0, 0, 0}) && !f.active());
  puts("Ceiling 4 ambient: stock RGB vectors, stock fades, 7 W envelope over all colours, fade curves passed");
}
