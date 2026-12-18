// SPDX-License-Identifier: GPL-3.0-or-later
#include "ylxd01yl_pwm.h"
extern "C" {
#include <hal_gpio.h>
#include <hal_pinmux.h>
#include <hal_pwm.h>
}

namespace ylxd01yl {
namespace {
struct Output { hal_gpio_pin_t pin; hal_pwm_channel_t channel; uint32_t hz, counts; };
const Output outputs[kChannels] = {
  {HAL_GPIO_31, HAL_PWM_32, kFrequencyHz, kPeriodCounts},
  {HAL_GPIO_32, HAL_PWM_33, kFrequencyHz, kPeriodCounts},
  {HAL_GPIO_30, HAL_PWM_31, kNightFrequencyHz, kNightPeriodCounts},
#ifdef MT7697_LAMP_CEILING4
  // Stock group 2 at 0x10150ac4, filled from out[0..2] by 0x100c2018.
  {HAL_GPIO_29, HAL_PWM_30, 20000, kAmbientPeriodCounts},
  {HAL_GPIO_59, HAL_PWM_38, 20000, kAmbientPeriodCounts},
  {HAL_GPIO_58, HAL_PWM_37, 20000, kAmbientPeriodCounts},
#endif
};
}

bool Pwm::begin() {
  if (ready_) return true;
  ready_ = false;
  if (hal_pwm_init(HAL_PWM_CLOCK_40MHZ) != HAL_PWM_STATUS_OK) return false;
  // Set zero duty on every channel before routing any of them to the pins.
  for (unsigned i = 0; i < kChannels; ++i) {
    uint32_t total = 0;
    if (hal_pwm_set_frequency(outputs[i].channel, outputs[i].hz, &total) != HAL_PWM_STATUS_OK ||
        total != outputs[i].counts ||
        hal_pwm_set_duty_cycle(outputs[i].channel, 0) != HAL_PWM_STATUS_OK) return shutdown();
    duties_[i] = 0;
  }
  for (unsigned i = 0; i < kChannels; ++i) {
    if (hal_pinmux_set_function(outputs[i].pin, 9) != HAL_PINMUX_STATUS_OK ||
        hal_pwm_start(outputs[i].channel) != HAL_PWM_STATUS_OK) return shutdown();
  }
  ready_ = true;
  return true;
}

bool Pwm::shutdown() {
  ready_ = false;
  for (unsigned i = 0; i < kChannels; ++i) {
    hal_pwm_set_duty_cycle(outputs[i].channel, 0);
    hal_pwm_stop(outputs[i].channel);
    duties_[i] = 0;
  }
  return false;
}

bool Pwm::white(uint32_t warm, uint32_t cold, uint32_t night) {
  uint32_t next[kChannels];
  for (unsigned i = 0; i < kChannels; ++i) next[i] = duties_[i];
  next[0] = warm; next[1] = cold; next[2] = night;
  return apply(next);
}

bool Pwm::apply(const uint32_t (&next)[kChannels]) {
  if (!ready_) return false;
  // Reduce outputs before increasing others. This prevents an intermediate
  // sum above the requested envelope and overlap during day/night handover.
  for (unsigned phase = 0; phase < 2; ++phase) {
    for (unsigned i = 0; i < kChannels; ++i) {
      if ((phase == 0 && next[i] < duties_[i]) ||
          (phase == 1 && next[i] > duties_[i])) {
        if (hal_pwm_set_duty_cycle(outputs[i].channel, next[i]) != HAL_PWM_STATUS_OK) {
          return shutdown();
        }
        duties_[i] = next[i];
      }
    }
  }
  // Stock checks running status after duty updates. Starting at zero during
  // initialization is not sufficient evidence that later outputs are active.
  for (unsigned i = 0; i < kChannels; ++i) {
    hal_pwm_running_status_t state;
    if (hal_pwm_get_running_status(outputs[i].channel, &state) != HAL_PWM_STATUS_OK ||
        (state == HAL_PWM_IDLE &&
         hal_pwm_start(outputs[i].channel) != HAL_PWM_STATUS_OK)) return shutdown();
  }
  return true;
}

bool Pwm::status(PwmStatus& result) const {
  for (unsigned i = 0; i < kChannels; ++i) {
    hal_pwm_running_status_t state;
    if (hal_pwm_get_duty_cycle(outputs[i].channel, &result.duty[i]) != HAL_PWM_STATUS_OK ||
        hal_pwm_get_frequency(outputs[i].channel, &result.frequency[i]) != HAL_PWM_STATUS_OK ||
        hal_pwm_get_running_status(outputs[i].channel, &state) != HAL_PWM_STATUS_OK) return false;
    result.running[i] = state != HAL_PWM_IDLE;
  }
  return true;
}

bool Pwm::daylight(uint32_t warm, uint32_t cold) {
  // Conservative combined duty envelope; no independent full-power channels.
  if (warm > kPeriodCounts || cold > kPeriodCounts ||
      warm+cold > kMaxCombinedCounts) return false;
  return white(warm, cold, 0);
}

bool Pwm::night(uint32_t duty) {
  if (duty > kNightPeriodCounts) return false;
  return white(0, 0, duty);
}

#ifdef MT7697_LAMP_CEILING4
bool Pwm::ambient(uint32_t red, uint32_t green, uint32_t blue) {
  if (red > kAmbientPeriodCounts || green > kAmbientPeriodCounts || blue > kAmbientPeriodCounts ||
      ambientPower(red, green, blue) > kAmbientPowerBound) return false;
  uint32_t next[kChannels];
  for (unsigned i = 0; i < kChannels; ++i) next[i] = duties_[i];
  next[3] = red; next[4] = green; next[5] = blue;
  return apply(next);
}
#endif

bool Pwm::off() {
  const uint32_t next[kChannels] = {};
  return apply(next);
}
}  // namespace ylxd01yl
