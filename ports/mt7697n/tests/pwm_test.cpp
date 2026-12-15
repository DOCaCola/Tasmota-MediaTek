#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include "../ylxd01yl_pwm.h"
extern "C" {
#include "hal_gpio.h"
#include "hal_pinmux.h"
#include "hal_pwm.h"
}

using ylxd01yl::kNightPeriodCounts;
using ylxd01yl::kMaxCombinedCounts;
// Physical channel per pin and the stock frequency of each PWM channel.
#ifdef MT7697_LAMP_CEILING4
static const unsigned kChannels[] = {32, 33, 31, 30, 38, 37};
static const unsigned kPins[] = {31, 32, 30, 29, 59, 58};
#else
static const unsigned kChannels[] = {32, 33, 31};
static const unsigned kPins[] = {31, 32, 30};
#endif
static uint32_t duties[39], hertz[39];
static bool initialized[39], muxed[39], stopped[39], running[39], fail_next;
static int index_of_channel(unsigned c) {
  for (unsigned i = 0; i < sizeof kChannels / sizeof *kChannels; ++i) if (kChannels[i] == c) return i;
  return -1;
}
static int index_of_pin(unsigned p) {
  for (unsigned i = 0; i < sizeof kPins / sizeof *kPins; ++i) if (kPins[i] == p) return i;
  return -1;
}
static bool all_zero() {
  for (unsigned c : kChannels) if (duties[c]) return false;
  return true;
}
static bool all_stopped() {
  for (unsigned c : kChannels) if (!stopped[c]) return false;
  return true;
}
static uint32_t counts(unsigned c) { return 40000000u / hertz[c]; }
static unsigned writes;
static bool fail_start;

extern "C" {
hal_pwm_status_t hal_pwm_init(hal_pwm_source_clock_t clock) {
  assert(clock == HAL_PWM_CLOCK_40MHZ);
  return HAL_PWM_STATUS_OK;
}
hal_pwm_status_t hal_pwm_set_frequency(hal_pwm_channel_t channel, uint32_t hz, uint32_t* total) {
  const int i = index_of_channel(channel);
  assert(i >= 0);
  assert(hz == (i < 2 ? 10000u : i == 2 ? ylxd01yl::kNightFrequencyHz : 20000u));
  hertz[channel] = hz;
  *total = 40000000u / hz;
  return HAL_PWM_STATUS_OK;
}
hal_pwm_status_t hal_pwm_set_duty_cycle(hal_pwm_channel_t channel, uint32_t duty) {
  if (fail_next) { fail_next = false; return HAL_PWM_STATUS_ERROR; }
  assert(index_of_channel(channel) >= 0 && hertz[channel] && duty <= counts(channel));
  duties[channel] = duty;
  initialized[channel] = true;
  ++writes;
  // These invariants are checked at every hardware write, not just at the end.
  assert(duties[32] + duties[33] <= kMaxCombinedCounts);
  assert(duties[31] <= kNightPeriodCounts);
  // The ambient (RGB) channels of the Ceiling 4 are never driven by this backend.
  assert(!duties[30] && !duties[37] && !duties[38]);
  assert(duties[31] == 0 || (duties[32] == 0 && duties[33] == 0));
  return HAL_PWM_STATUS_OK;
}
hal_pinmux_status_t hal_pinmux_set_function(hal_gpio_pin_t pin, uint8_t mux) {
  const int i = index_of_pin(pin);
  assert(i >= 0 && mux == 9);
  for (unsigned c : kChannels) assert(initialized[c]);
  assert(all_zero());
  muxed[kChannels[i]] = true;
  return HAL_PINMUX_STATUS_OK;
}
hal_pwm_status_t hal_pwm_start(hal_pwm_channel_t channel) {
  assert(muxed[channel]);
  if (fail_start) { fail_start = false; return HAL_PWM_STATUS_ERROR; }
  running[channel] = true;
  return HAL_PWM_STATUS_OK;
}
hal_pwm_status_t hal_pwm_stop(hal_pwm_channel_t channel) {
  stopped[channel] = true;
  running[channel] = false;
  return HAL_PWM_STATUS_OK;
}
hal_pwm_status_t hal_pwm_get_running_status(hal_pwm_channel_t c, hal_pwm_running_status_t* s) {
  *s=running[c]?HAL_PWM_BUSY:HAL_PWM_IDLE; return HAL_PWM_STATUS_OK;
}
hal_pwm_status_t hal_pwm_get_frequency(hal_pwm_channel_t c, uint32_t* hz) {
  *hz=hertz[c]; return HAL_PWM_STATUS_OK;
}
hal_pwm_status_t hal_pwm_get_duty_cycle(hal_pwm_channel_t c, uint32_t* duty) {
  *duty=duties[c]; return HAL_PWM_STATUS_OK;
}
}

int main() {
  ylxd01yl::Pwm light;
  assert(!light.daylight(1, 0));
  ylxd01yl::Pwm startup_failure;
  fail_start = true;
  assert(!startup_failure.begin());
  assert(!startup_failure.night(1));
  assert(all_zero() && all_stopped());
  assert(light.begin());
  for (unsigned c : kChannels) assert(running[c] && muxed[c]);
  assert(light.daylight(0, 4000));
  assert(duties[33] == 4000);
  assert(light.daylight(4000, 0));
  assert(duties[32] == 4000);
  assert(light.night(kNightPeriodCounts));
  assert(duties[31] == kNightPeriodCounts);
  running[31]=false; // Hardware idle even though cached duty is unchanged.
  assert(light.night(kNightPeriodCounts) && running[31]);
  ylxd01yl::PwmStatus status;
  assert(light.status(status) && status.duty[2]==kNightPeriodCounts &&
         status.frequency[2]==ylxd01yl::kNightFrequencyHz && status.running[2]);
  assert(status.frequency[0]==10000 && status.frequency[1]==10000);
#ifdef MT7697_LAMP_CEILING4
  for (unsigned i = 3; i < 6; ++i) assert(!status.duty[i] && status.frequency[i]==20000 && status.running[i]);
#endif
  assert(light.daylight(1000, 2000));
  assert(light.night(1));
  assert(light.off());
  assert(light.daylight(4000, ylxd01yl::kFloorCounts) && light.off());
  const unsigned before = writes;
  assert(!light.daylight(4000, ylxd01yl::kFloorCounts+1));
  assert(!light.daylight(UINT_MAX, 1));
  assert(!light.night(kNightPeriodCounts+1));
  assert(writes == before);
  assert(light.daylight(500, 500));
  fail_next = true;
  assert(!light.night(100));
  assert(all_zero() && all_stopped());
  assert(!light.daylight(1, 0));
  puts("PWM invariants passed: zero-before-mux, physical channel mapping, transition envelope, exclusion, bounds, HAL failure.");
}
