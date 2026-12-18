// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(USE_LIGHT) && defined(USE_YLXD01YL_LIGHT)
#define XLGT_12 12
#include "ylxd01yl_fade.h"
#ifdef MT7697_LAMP_CEILING4
#include "ylxd01yl_ambient.h"
#endif

ylxd01yl::Pwm YlxdPwm;
bool YlxdReady = false;
ylxd01yl::Fade YlxdFade;
#ifdef MT7697_LAMP_CEILING4
// Ceiling 4: Tasmota split light (SetOption37 128). Power1/Dimmer1/Color is the ambient
// RGB light, Power2/Dimmer2/CT the white group (daylight or, with LampNight, night LED).
ylxd01yl::AmbientFade YlxdAmbientFade;
// Last requests: either light can trigger FUNC_SET_CHANNELS, the other one's fade continues.
struct {
  ylxd01yl::Duties white{}; ylxd01yl::Rgb ambient{};
  uint32_t white_brightness=0xffffffff, ambient_brightness=0xffffffff;
  uint8_t night=0xff;
} YlxdRequest;
constexpr uint32_t kYlxdWhitePower = 2, kYlxdAmbientPower = 1;
constexpr uint32_t kYlxdWhiteDimmer = 2, kYlxdWhiteDevice = 2;
#else
constexpr uint32_t kYlxdWhitePower = 0xff, kYlxdAmbientPower = 0;
constexpr uint32_t kYlxdWhiteDimmer = 0, kYlxdWhiteDevice = 1;
#endif
uint8_t YlxdWhiteDimmer(void) { return light_state.getDimmer(kYlxdWhiteDimmer); }
bool YlxdWhitePower(void) { return Light.power & kYlxdWhitePower; }

bool YlxdApply(void) {
  if (!YlxdReady) return false;
  const auto duty = YlxdFade.current();
  bool ok = Settings->lamp_night ? YlxdPwm.night(duty.night) :
                                 YlxdPwm.daylight(duty.warm,duty.cold);
#ifdef MT7697_LAMP_CEILING4
  const auto ambient = YlxdAmbientFade.current();
  ok = ok && YlxdPwm.ambient(ambient.r,ambient.g,ambient.b);
#endif
  if (!ok) {
    YlxdReady = false;
    AddLog(LOG_LEVEL_ERROR, PSTR("LGT: YLXD01YL PWM failed; outputs disabled"));
  }
  return ok;
}

// Select daylight or the night LED for the white group. Keeps power unchanged and restores
// that group's dimmer.
// The sketch builder generates prototypes, so no default arguments here.
void YlxdSwitchGroup(uint32_t night, bool publish) {
  if (Settings->lamp_night == night) return;
  if (Settings->lamp_night) Settings->lamp_night_dimmer=YlxdWhiteDimmer();
  else Settings->lamp_day_dimmer=YlxdWhiteDimmer();
  Settings->lamp_night = night;
  light_controller.changeDimmer(Settings->lamp_night ?
      Settings->lamp_night_dimmer : Settings->lamp_day_dimmer, kYlxdWhiteDimmer);
  Light.update=true;
  if (Settings->save_data) TasmotaGlobal.save_data_counter = 2;
  if (publish && Settings->flag3.hass_tele_on_power) MqttPublishTeleState();
}
void YlxdSelectNight(uint32_t night) { YlxdSwitchGroup(night, true); }

// Kelvin for a CT in mired; the end points map to the stock table's 2700 K and 6500 K.
unsigned YlxdKelvin(unsigned mired) {
  if (mired >= ylxd01yl::kWarmMired) return 2700;
  if (mired <= ylxd01yl::kColdMired) return 6500;
  return 1000000u / mired;
}
unsigned YlxdMired(unsigned kelvin) {
  if (kelvin <= 2700) return ylxd01yl::kWarmMired;
  if (kelvin >= 6500) return ylxd01yl::kColdMired;
  const unsigned mired = (1000000u + kelvin / 2) / kelvin;
  return mired > ylxd01yl::kWarmMired ? ylxd01yl::kWarmMired :
         mired < ylxd01yl::kColdMired ? ylxd01yl::kColdMired : mired;
}

// Value of `key` in a JSON-ish command payload, or -1.
int YlxdJsonInt(const char* data, const char* key) {
  const char* p = strstr(data, key);
  if (!p) return -1;
  p = strchr(p, ':');
  return p ? atoi(p + 1) : -1;
}

// Night LED as its own light (Home Assistant JSON schema): on = night selected and the
// white group powered. State goes retained to stat/<topic>/NIGHTLIGHT on every change.
struct { int16_t state=-1, brightness=-1; } YlxdNightPublished;
void YlxdNightLightRefresh(void) { YlxdNightPublished.state = -1; }
bool YlxdNightLightOn(void) { return Settings->lamp_night && YlxdWhitePower(); }
uint8_t YlxdNightLightBrightness(void) {
  return Settings->lamp_night ? YlxdWhiteDimmer() : Settings->lamp_night_dimmer;
}
void YlxdNightLightResponse(void) {
  Response_P(PSTR("{\"state\":\"%s\",\"brightness\":%u}"),
             YlxdNightLightOn() ? "ON" : "OFF", YlxdNightLightBrightness());
}
void YlxdNightLightPublish(void) {
  const int16_t state = YlxdNightLightOn(), brightness = YlxdNightLightBrightness();
  if (!MqttIsConnected() ||
      (state == YlxdNightPublished.state && brightness == YlxdNightPublished.brightness)) return;
  YlxdNightPublished.state = state;
  YlxdNightPublished.brightness = brightness;
  char topic[TOPSZ];
  GetTopic_P(topic, STAT, TasmotaGlobal.mqtt_topic, PSTR("NIGHTLIGHT"));
  YlxdNightLightResponse();
  MqttPublish(topic, true);
}

// LampNightLight {"state":"ON","brightness":40} | {"state":"OFF"} | ON | OFF | 1..100
// ON selects the night LED (with brightness 1..100 if given) and powers the white group;
// OFF switches it off and selects daylight again, so the main light starts as daylight.
void CmndLampNightLight(void) {
  if (XdrvMailbox.data_len) {
    const char* data = XdrvMailbox.data;
    int brightness = -1;
    bool on = true;
    if (const char* b = strstr(data, "brightness")) {
      b = strchr(b, ':');
      if (b) brightness = atoi(b + 1);
    } else if (data[0] >= '0' && data[0] <= '9') {
      brightness = atoi(data);
      on = brightness > 0;
      if (!on) brightness = -1;
    }
    if (strstr(data, "OFF") || strstr(data, "off")) on = false;
    if (on) {
      YlxdSelectNight(1);
      if (brightness >= 1 && brightness <= 100) {
        light_controller.changeDimmer(brightness, kYlxdWhiteDimmer);
        Settings->lamp_night_dimmer = brightness;
        Light.update = true;
      }
      if (!YlxdWhitePower()) ExecuteCommandPower(kYlxdWhiteDevice, POWER_ON, SRC_LIGHT);
    } else if (Settings->lamp_night) {
      if (YlxdWhitePower()) ExecuteCommandPower(kYlxdWhiteDevice, POWER_OFF, SRC_LIGHT);
      YlxdSelectNight(0);
    }
  }
  YlxdNightLightResponse();
}
// Main (daylight) LEDs as their own light, the counterpart of LampNightLight: on = daylight
// selected and the white group powered, so the two lights are never on together.
// State goes retained to stat/<topic>/DAYLIGHT on every change.
struct { int16_t state=-1, brightness=-1; int32_t kelvin=-1; } YlxdDayPublished;
void YlxdDayLightRefresh(void) { YlxdDayPublished.state = -1; }
bool YlxdDayLightOn(void) { return !Settings->lamp_night && YlxdWhitePower(); }
uint8_t YlxdDayLightBrightness(void) {
  return Settings->lamp_night ? Settings->lamp_day_dimmer : YlxdWhiteDimmer();
}
void YlxdDayLightResponse(void) {
  Response_P(PSTR("{\"state\":\"%s\",\"brightness\":%u,\"color_mode\":\"color_temp\",\"color_temp\":%u}"),
             YlxdDayLightOn() ? "ON" : "OFF", YlxdDayLightBrightness(),
             YlxdKelvin(light_state.getCT()));
}
void YlxdDayLightPublish(void) {
  const int16_t state = YlxdDayLightOn(), brightness = YlxdDayLightBrightness();
  const int32_t kelvin = YlxdKelvin(light_state.getCT());
  if (!MqttIsConnected() ||
      (state == YlxdDayPublished.state && brightness == YlxdDayPublished.brightness &&
       kelvin == YlxdDayPublished.kelvin)) return;
  YlxdDayPublished.state = state;
  YlxdDayPublished.brightness = brightness;
  YlxdDayPublished.kelvin = kelvin;
  char topic[TOPSZ];
  GetTopic_P(topic, STAT, TasmotaGlobal.mqtt_topic, PSTR("DAYLIGHT"));
  YlxdDayLightResponse();
  MqttPublish(topic, true);
}

// LampDayLight {"state":"ON","brightness":40,"color_temp":4000} | {"state":"OFF"} | ON | OFF | 0..100
// ON selects daylight (leaving the night LED), applies brightness 1..100 and colour
// temperature in Kelvin if given, and powers the white group. OFF switches the white group
// off only while daylight is selected; with the night LED on it changes nothing.
void CmndLampDayLight(void) {
  if (XdrvMailbox.data_len) {
    const char* data = XdrvMailbox.data;
    int brightness = YlxdJsonInt(data, "brightness");
    const int kelvin = YlxdJsonInt(data, "color_temp");
    bool on = true;
    if (brightness < 0 && data[0] >= '0' && data[0] <= '9') {
      brightness = atoi(data);
      on = brightness > 0;
      if (!on) brightness = -1;
    }
    if (strstr(data, "OFF") || strstr(data, "off")) on = false;
    if (on) {
      YlxdSelectNight(0);
      if (brightness >= 1 && brightness <= 100) {
        light_controller.changeDimmer(brightness, kYlxdWhiteDimmer);
        Settings->lamp_day_dimmer = brightness;
      }
      if (kelvin > 0) LightSetColorTemp(YlxdMired(kelvin));
      Light.update = true;
      if (!YlxdWhitePower()) ExecuteCommandPower(kYlxdWhiteDevice, POWER_ON, SRC_LIGHT);
    } else if (!Settings->lamp_night && YlxdWhitePower()) {
      ExecuteCommandPower(kYlxdWhiteDevice, POWER_OFF, SRC_LIGHT);
    }
  }
  YlxdDayLightResponse();
}

void CmndLampNight(void) {
  if (XdrvMailbox.data_len && XdrvMailbox.payload >= 0 && XdrvMailbox.payload <= 1) {
    YlxdSelectNight(XdrvMailbox.payload);
  }
  Response_P(PSTR("{\"LampNight\":%d,\"LampReady\":%s}"),
             Settings->lamp_night, YlxdReady ? "true" : "false");
}

// LampPowerOnMode 0: the white group starts as daylight after a power cut (default).
// LampPowerOnMode 1: it starts with the group used last (daylight or night LED).
// LampPowerOnMode 2: it starts as the night LED.
// Software restarts and OTA always keep the last group.
void CmndLampPowerOnMode(void) {
  if (XdrvMailbox.data_len && XdrvMailbox.payload >= 0 && XdrvMailbox.payload <= 2) {
    Settings->lamp_power_on_mode = XdrvMailbox.payload;
    if (Settings->save_data) TasmotaGlobal.save_data_counter = 2;
  }
  Response_P(PSTR("{\"LampPowerOnMode\":%u}"), Settings->lamp_power_on_mode);
}
void CmndLampStatus(void) {
  ylxd01yl::PwmStatus state;
  const bool ok = YlxdPwm.status(state);
  const auto target = YlxdFade.target();
  Response_P(PSTR("{\"LampStatus\":{\"Night\":%d,\"Ready\":%s,\"Readback\":%s,"
                   "\"Fading\":%s,\"DayDimmer\":%u,\"NightDimmer\":%u,\"Target\":[%u,%u,%u],"
                   "\"Duty\":[%u,%u,%u],\"Hz\":[%u,%u,%u],\"Running\":[%u,%u,%u]"),
      Settings->lamp_night,YlxdReady?"true":"false",ok?"true":"false",
      YlxdFade.active()?"true":"false",Settings->lamp_day_dimmer,Settings->lamp_night_dimmer,
      target.warm,target.cold,target.night,
      state.duty[0],state.duty[1],state.duty[2],
      state.frequency[0],state.frequency[1],state.frequency[2],
      state.running[0],state.running[1],state.running[2]);
#ifdef MT7697_LAMP_CEILING4
  const auto ambient = YlxdAmbientFade.target();
  ResponseAppend_P(PSTR(",\"Ambient\":{\"Fading\":%s,\"Target\":[%u,%u,%u],"
                        "\"Duty\":[%u,%u,%u],\"Hz\":[%u,%u,%u],\"Running\":[%u,%u,%u]}"),
      YlxdAmbientFade.active()?"true":"false",ambient.r,ambient.g,ambient.b,
      state.duty[3],state.duty[4],state.duty[5],
      state.frequency[3],state.frequency[4],state.frequency[5],
      state.running[3],state.running[4],state.running[5]);
#endif
  ResponseAppend_P(PSTR("}}"));
}
const char kYlxdCommands[] PROGMEM = "Lamp|Night|Status|NightLight|DayLight|PowerOnMode";
void (* const YlxdCommands[])(void) PROGMEM = { &CmndLampNight, &CmndLampStatus, &CmndLampNightLight,
                                                &CmndLampDayLight, &CmndLampPowerOnMode };
int8_t YlxdPowerOnGroup = -1;  // group to select in FUNC_PRE_INIT, -1 none

bool Xlgt12(uint32_t function) {
  switch (function) {
    case FUNC_MODULE_INIT:
      if (Settings->lamp_config_version == 0) {
        Settings->lamp_night = 0;
        // First lighting-capable boot must not restore the network-only
        // build's synthetic relay power bit as full lamp brightness.
        Settings->power = 0;
        Settings->poweronstate = 0;
        Settings->light_dimmer = 10;
        memset(Settings->light_color,0,sizeof(Settings->light_color));
        Settings->light_color[3] = 255; // Cold white, normal CCT mode.
#ifdef MT7697_LAMP_CEILING4
        // Split light: RGB at full scale with Dimmer1 in light_dimmer, white stored at its
        // actual level. Stock defaults: ambient orange 0xFF8000 at 100%, cold white 10%.
        Settings->light_dimmer = 100;
        Settings->light_color[0] = 255;
        Settings->light_color[1] = 128;
        Settings->light_color[3] = 26;
#endif
      }
      if (Settings->lamp_config_version < 2) {
        // Stock uses linear requested brightness for both groups. In particular,
        // gamma correction can quantize low night brightness to a zero frame.
        Settings->light_correction = 0;
        Settings->lamp_config_version = 2;
      }
      if (Settings->lamp_config_version < 3) {
#ifdef MT7697_LAMP_CEILING4
        Settings->lamp_day_dimmer=10;
        Settings->lamp_night_dimmer=5;
#else
        Settings->lamp_day_dimmer=Settings->lamp_night ? 10 : Settings->light_dimmer;
        Settings->lamp_night_dimmer=Settings->lamp_night ? Settings->light_dimmer : 5;
#endif
        Settings->light_fade=1;
        Settings->lamp_config_version=3;
      }
      if (Settings->lamp_config_version < 4) {
        Settings->lamp_power_on_mode=0;
        Settings->lamp_config_version=4;
      }
      Settings->light_correction=0;
      Settings->lamp_night = Settings->lamp_night == 1;
      if (Settings->lamp_power_on_mode > 2) Settings->lamp_power_on_mode = 0;
      // After a power cut (wall switch, relay) start as daylight (LampPowerOnMode 0) or the
      // night LED (2); 1 keeps the last group. The group is switched in FUNC_PRE_INIT, once
      // the light state holds the dimmers.
      YlxdPowerOnGroup = -1;
      if (ResetReason() == REASON_DEFAULT_RST && Settings->lamp_power_on_mode != 1) {
        YlxdPowerOnGroup = Settings->lamp_power_on_mode == 2 ? 1 : 0;
      }
      Settings->flag3.pwm_multi_channels = false;
      Settings->flag4.pwm_ct_mode = false;
#ifdef MT7697_LAMP_CEILING4
      Settings->param[P_RGB_REMAP] = 128;  // SetOption37 128: RGB and white are separate lights
      TasmotaGlobal.light_type = LT_RGBWC;
#else
      Settings->param[P_RGB_REMAP] = 0;
      TasmotaGlobal.light_type = LT_CW;
#endif
      TasmotaGlobal.light_driver = XLGT_12;
      YlxdReady = YlxdPwm.begin();
      AddLog(YlxdReady ? LOG_LEVEL_INFO : LOG_LEVEL_ERROR,
             PSTR("LGT: YLXD01YL PWM %s"), YlxdReady ? "ready, outputs off" : "initialization failed");
      return true;
    case FUNC_PRE_INIT:
      setCTRange(ylxd01yl::kColdMired,ylxd01yl::kWarmMired);
      light_controller.changeCTB(light_state.getCT(),light_state.getBriCT());
      if (YlxdPowerOnGroup >= 0) YlxdSwitchGroup(YlxdPowerOnGroup, false);
      YlxdPowerOnGroup = -1;
      return true;
    case FUNC_SET_CHANNELS: {
      const unsigned dimmer=YlxdWhiteDimmer();
      const bool power=YlxdWhitePower();
      if (Settings->light_scheme == LS_POWER) {
        if (Settings->lamp_night) Settings->lamp_night_dimmer=dimmer;
        else Settings->lamp_day_dimmer=dimmer;
      }
      const unsigned kelvin=YlxdKelvin(light_state.getCT());
      const auto target=ylxd01yl::target(kelvin,power ? dimmer : 0,Settings->lamp_night);
      const uint32_t duration=(LightGetFadeSetting() && !TasmotaGlobal.skip_light_fade &&
          Light.fade_initialized && Settings->light_scheme == LS_POWER) ?
          LightGetSpeedSetting()*500u : 0;
      const uint32_t now=millis();
#ifdef MT7697_LAMP_CEILING4
      if (!ylxd01yl::equal(YlxdRequest.white,target) ||
          YlxdRequest.white_brightness!=(power?dimmer:0) || YlxdRequest.night!=Settings->lamp_night) {
        YlxdRequest.white=target; YlxdRequest.white_brightness=power?dimmer:0;
        YlxdRequest.night=Settings->lamp_night;
        YlxdFade.set(target,Settings->lamp_night,power?dimmer:0,duration,now);
      }
      uint8_t red,green,blue;
      light_state.getRGB(&red,&green,&blue);
      const unsigned ambient_dimmer=(Light.power & kYlxdAmbientPower) ? light_state.getDimmer(1) : 0;
      const auto ambient=ylxd01yl::ambient(red,green,blue,ambient_dimmer);
      if (!ylxd01yl::equal(YlxdRequest.ambient,ambient) ||
          YlxdRequest.ambient_brightness!=ambient_dimmer) {
        YlxdRequest.ambient=ambient; YlxdRequest.ambient_brightness=ambient_dimmer;
        YlxdAmbientFade.set(ambient,ambient_dimmer,duration,now);
      }
      YlxdAmbientFade.poll(now);
#else
      YlxdFade.set(target,Settings->lamp_night,power?dimmer:0,duration,now);
#endif
      YlxdFade.poll(now);
      Light.fade_initialized=true;
      Light.fade_running=YlxdFade.active();
#ifdef MT7697_LAMP_CEILING4
      Light.fade_running=Light.fade_running || YlxdAmbientFade.active();
#endif
      Light.fade_once_enabled=Light.speed_once_enabled=false;
      YlxdApply();
      return true;
    }
    case FUNC_LOOP: {
      bool changed=YlxdFade.poll(millis());
      Light.fade_running=YlxdFade.active();
#ifdef MT7697_LAMP_CEILING4
      changed=YlxdAmbientFade.poll(millis()) || changed;
      Light.fade_running=Light.fade_running || YlxdAmbientFade.active();
#endif
      if (changed) YlxdApply();
      YlxdNightLightPublish();
      YlxdDayLightPublish();
      return true;
    }
    case FUNC_COMMAND:
      return DecodeCommand(kYlxdCommands,YlxdCommands);
    case FUNC_WEB_ADD_MAIN_BUTTON:
      WSContentSend_P(PSTR("<p><button onclick=\"la('&ln=0');\">Daylight</button>"
                          "<button onclick=\"la('&ln=1');\">Night light</button></p>"));
      return true;
    case FUNC_WEB_GET_ARG: {
      char value[8];
      WebGetArg(PSTR("ln"),value,sizeof(value));
      if (!strcmp(value,"0") || !strcmp(value,"1")) {
        char command[] = "LampNight 0";
        command[10] = value[0];
        ExecuteWebCommand(command);
      }
      return true;
    }
    case FUNC_ABOUT_TO_RESTART:
      YlxdFade.off();
#ifdef MT7697_LAMP_CEILING4
      YlxdAmbientFade.off();
      YlxdRequest = {};
      YlxdRequest.white_brightness = YlxdRequest.ambient_brightness = 0xffffffff;
      YlxdRequest.night = 0xff;
#endif
      Light.fade_running=false;
      if (YlxdReady) YlxdPwm.off();
      return true;
  }
  return false;
}
#endif
