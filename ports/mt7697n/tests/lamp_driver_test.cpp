// SPDX-License-Identifier: GPL-3.0-or-later
// Compile the actual Tasmota lamp driver with its production PWM backend.
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <string>
#include "ylxd01yl_pwm.h"
#define USE_LIGHT
#define USE_YLXD01YL_LIGHT
#define PROGMEM
#define PSTR(x) x
enum {FUNC_LOOP,FUNC_MODULE_INIT,FUNC_PRE_INIT,FUNC_SET_CHANNELS,FUNC_COMMAND,
      FUNC_WEB_ADD_MAIN_BUTTON,FUNC_WEB_GET_ARG,FUNC_ABOUT_TO_RESTART};
enum {LOG_LEVEL_INFO,LOG_LEVEL_ERROR,LT_CW=10,LT_RGBWC=13,P_RGB_REMAP=0,LS_POWER=0};
struct Config {
  uint8_t lamp_config_version=0,lamp_night=0,light_dimmer=100,poweronstate=3;
  uint8_t light_correction=1,light_fade=0,lamp_day_dimmer=0,lamp_night_dimmer=0,light_scheme=0;
  unsigned save_data=300;
  unsigned power=1;
  uint8_t light_color[5]={255,255,255,255,255};
  uint8_t param[1]={};
  struct { bool pwm_multi_channels=false, hass_tele_on_power=false; } flag3;
  struct { bool pwm_ct_mode=false; } flag4;
} config;
Config* Settings=&config;
struct {unsigned light_type=0,light_driver=0,save_data_counter=300; bool skip_light_fade=false;
 char mqtt_topic[16]="lamp";} TasmotaGlobal;
struct {int data_len=0,payload=-1;char* command=nullptr;char* data=nullptr;} XdrvMailbox;
template<class... T> void AddLog(T...) {}
std::string response;
template<class... T> void Response_P(const char* f,T... a) {
  char b[512];snprintf(b,sizeof(b),f,a...);response=b;
}
template<class... T> void ResponseAppend_P(const char* f,T... a) {
  // The trailing 0 is unused; it avoids -Wformat-security (on by default on Ubuntu) without arguments.
  char b[512];snprintf(b,sizeof(b),f,a...,0);response+=b;
}
#define TOPSZ 64
enum {STAT=1,POWER_OFF=0,POWER_ON=1,SRC_LIGHT=7};
bool mqtt_connected=false;
bool MqttIsConnected() {return mqtt_connected;}
void GetTopic_P(char* t,unsigned,const char* topic,const char* subtopic) {
  snprintf(t,TOPSZ,"stat/%s/%s",topic,subtopic);
}
std::string published_topic,published;
unsigned publishes=0;
void MqttPublish(const char* t,bool retained) {
  assert(retained);published_topic=t;published=response;++publishes;
}
void ExecuteCommandPower(unsigned device,unsigned state,unsigned source);
unsigned state_publishes=0;
void MqttPublishTeleState() { ++state_publishes; }
template<class... T> void WSContentSend_P(T...) {}
bool DecodeCommand(const char*,void(*const* commands)()) {commands[0]();return true;}
unsigned ct_min,ct_max;
void setCTRange(unsigned a,unsigned b) {ct_min=a;ct_max=b;}
static uint32_t now;
uint32_t millis() {return now;}
#ifdef MT7697_LAMP_CEILING4
constexpr unsigned kAllOn=3, kWhite=2, kAmbient=1;   // split light: Power1 RGB, Power2 white
#else
constexpr unsigned kAllOn=1, kWhite=1, kAmbient=0;
#endif
struct {bool update=false; unsigned power=kAllOn; bool fade_initialized=false,fade_running=false;
 bool fade_once_enabled=false,speed_once_enabled=false;} Light;
bool LightGetFadeSetting(){return Settings->light_fade;}
unsigned LightGetSpeedSetting(){return 1;}
struct {unsigned ct=250,dimmer=100,rgb_dimmer=100; uint8_t r=255,g=128,b=0;
 unsigned getCT(){return ct;} unsigned getBriCT(){return 25;}
 // Linked (mode 0) and white (mode 2) share one dimmer here; mode 1 is the split RGB dimmer.
 unsigned getDimmer(unsigned mode=0){return mode==1?rgb_dimmer:dimmer;}
 void getRGB(uint8_t* rr,uint8_t* gg,uint8_t* bb){*rr=r;*gg=g;*bb=b;}} light_state;
struct {void changeCTB(unsigned,unsigned){}
 void changeDimmer(unsigned d,unsigned mode=0){if(mode==1) light_state.rgb_dimmer=d; else light_state.dimmer=d;}} light_controller;
void ExecuteCommandPower(unsigned device,unsigned state,unsigned source) {
  assert(source==SRC_LIGHT && device>=1 && device<=2);
  const unsigned bit=1u<<(device-1);
  Light.power=state==POWER_ON ? (Light.power|bit) : (Light.power&~bit);
  Light.update=true;
}
std::string webarg,webcommand;
void WebGetArg(const char*,char* value,unsigned size) {snprintf(value,size,"%s",webarg.c_str());}
void ExecuteWebCommand(char* command) {webcommand=command;}
extern "C" {
#include "hal_gpio.h"
#include "hal_pinmux.h"
#include "hal_pwm.h"
}
uint32_t duties[39]={},hertz[39]={};
bool fail_write=false;
extern "C" {
hal_pwm_status_t hal_pwm_init(hal_pwm_source_clock_t) {return HAL_PWM_STATUS_OK;}
hal_pwm_status_t hal_pwm_set_frequency(hal_pwm_channel_t c,uint32_t hz,uint32_t* n) {
  assert(hz==(c==31 ? ylxd01yl::kNightFrequencyHz : c==32 || c==33 ? 10000u : 20000u));
  hertz[c]=hz;*n=40000000u/hz;return HAL_PWM_STATUS_OK;
}
hal_pwm_status_t hal_pwm_set_duty_cycle(hal_pwm_channel_t c,uint32_t value) {
  if(fail_write){fail_write=false;return HAL_PWM_STATUS_ERROR;}
  duties[c]=value;
  assert(value<=40000000u/hertz[c]);
  assert(duties[32]+duties[33]<=ylxd01yl::kMaxCombinedCounts);
  assert(76*duties[30]+58*duties[38]+55*duties[37]<=140093);
  assert(!duties[31] || (!duties[32] && !duties[33]));
  return HAL_PWM_STATUS_OK;
}
hal_pinmux_status_t hal_pinmux_set_function(hal_gpio_pin_t,uint8_t) {return HAL_PINMUX_STATUS_OK;}
hal_pwm_status_t hal_pwm_start(hal_pwm_channel_t) {return HAL_PWM_STATUS_OK;}
hal_pwm_status_t hal_pwm_stop(hal_pwm_channel_t) {return HAL_PWM_STATUS_OK;}
hal_pwm_status_t hal_pwm_get_running_status(hal_pwm_channel_t, hal_pwm_running_status_t* s) {
  *s=HAL_PWM_BUSY;return HAL_PWM_STATUS_OK;
}
hal_pwm_status_t hal_pwm_get_frequency(hal_pwm_channel_t c,uint32_t* hz) {
  *hz=hertz[c];return HAL_PWM_STATUS_OK;
}
hal_pwm_status_t hal_pwm_get_duty_cycle(hal_pwm_channel_t c,uint32_t* duty) {
  *duty=duties[c];return HAL_PWM_STATUS_OK;
}
}
#include "../../../tasmota/tasmota_xlgt_light/xlgt_12_ylxd01yl.ino"
int main() {
  assert(Xlgt12(FUNC_MODULE_INIT));
#ifdef MT7697_LAMP_CEILING4
  assert(TasmotaGlobal.light_type==LT_RGBWC && Settings->param[P_RGB_REMAP]==128 && YlxdReady);
  assert(!Settings->power && !Settings->poweronstate && Settings->light_dimmer==100);
  assert(Settings->light_color[0]==255 && Settings->light_color[1]==128 &&
         !Settings->light_color[2] && Settings->light_color[3]==26 && !Settings->light_color[4]);
#else
  assert(TasmotaGlobal.light_type==LT_CW && YlxdReady);
  assert(!Settings->power && !Settings->poweronstate && Settings->light_dimmer==10);
#endif
  assert(Settings->lamp_config_version==3 && !Settings->light_correction);
  assert(Settings->lamp_day_dimmer==10 && Settings->lamp_night_dimmer==5);
  assert(Xlgt12(FUNC_PRE_INIT) && ct_min==153 && ct_max==370);
  light_state.ct=153;
  assert(Xlgt12(FUNC_SET_CHANNELS) && duties[33]==4000 && !duties[32]);
  light_state.ct=370;
  Xlgt12(FUNC_SET_CHANNELS);
  assert(Light.fade_running && duties[33] && duties[32]);
  now=500;Xlgt12(FUNC_LOOP);
  assert(!Light.fade_running && duties[32]==4000 && !duties[33]);
  XdrvMailbox.data_len=1;XdrvMailbox.payload=1;
  Settings->flag3.hass_tele_on_power=true;
  Xlgt12(FUNC_COMMAND);
  assert(state_publishes==1);
  CmndLampNight(); // Idempotent group selection does not publish a change.
  assert(state_publishes==1);
  assert(Settings->lamp_night==1 && light_state.dimmer==5);
  Xlgt12(FUNC_SET_CHANNELS);
  assert(!duties[32] && !duties[33]);
  now+=500;Xlgt12(FUNC_LOOP);
  assert(duties[31]==ylxd01yl::kNightPeriodCounts*5/100);
  assert(TasmotaGlobal.save_data_counter==2);
  light_state.dimmer=17;Xlgt12(FUNC_SET_CHANNELS);
  now+=500;Xlgt12(FUNC_LOOP);assert(duties[31]==ylxd01yl::kNightPeriodCounts*17/100);
  XdrvMailbox.payload=0;CmndLampNight();
  assert(light_state.dimmer==100 && Settings->lamp_night_dimmer==17);
  Xlgt12(FUNC_SET_CHANNELS);now+=500;Xlgt12(FUNC_LOOP);
  assert(duties[32]==4000 && !duties[31]);
  CmndLampStatus();
  Light.power=false;Xlgt12(FUNC_SET_CHANNELS);
  now+=500;Xlgt12(FUNC_LOOP);assert(!duties[32]);
  assert(Settings->lamp_day_dimmer==100);
  webarg="0";Xlgt12(FUNC_WEB_GET_ARG);assert(webcommand=="LampNight 0");
  webarg="1";Xlgt12(FUNC_WEB_GET_ARG);assert(webcommand=="LampNight 1");
  Light.power=kAllOn;Xlgt12(FUNC_SET_CHANNELS);
#ifdef MT7697_LAMP_CEILING4
  {
    // Power1/Dimmer1/Color drive the ambient light; it fades independently of the white group.
    now+=500;Xlgt12(FUNC_LOOP);
    const auto orange=ylxd01yl::ambient(255,128,0,100);
    assert(duties[30]==orange.r && duties[38]==orange.g && duties[37]==orange.b);
    assert(duties[32]==4000 && !Light.fade_running);
    light_state.ct=153;Xlgt12(FUNC_SET_CHANNELS);        // white fade starts
    now+=200;Xlgt12(FUNC_LOOP);
    const uint32_t warm_mid=duties[32];
    assert(warm_mid && warm_mid<4000 && Light.fade_running);
    light_state.r=0;light_state.g=0;light_state.b=255;  // colour change mid white fade
    Xlgt12(FUNC_SET_CHANNELS);
    now+=310;Xlgt12(FUNC_LOOP);                          // white fade ends on its own schedule
    assert(!duties[32] && duties[33]==4000);
    now+=500;Xlgt12(FUNC_LOOP);
    const auto blue=ylxd01yl::ambient(0,0,255,100);
    assert(!duties[30] && !duties[38] && duties[37]==blue.b && !Light.fade_running);
    light_state.rgb_dimmer=40;Xlgt12(FUNC_SET_CHANNELS);
    now+=500;Xlgt12(FUNC_LOOP);
    assert(duties[37]==ylxd01yl::ambient(0,0,255,40).b);
    Light.power=kWhite;Xlgt12(FUNC_SET_CHANNELS);         // Power1 off: ambient only
    now+=500;Xlgt12(FUNC_LOOP);
    assert(!duties[30] && !duties[38] && !duties[37] && duties[33]==4000);
    Light.power=kAmbient;Xlgt12(FUNC_SET_CHANNELS);       // Power2 off, Power1 on
    now+=500;Xlgt12(FUNC_LOOP);
    assert(!duties[32] && !duties[33] && duties[37]==ylxd01yl::ambient(0,0,255,40).b);
    XdrvMailbox.payload=1;CmndLampNight();                // night LED belongs to Power2
    Light.power=kAllOn;Xlgt12(FUNC_SET_CHANNELS);
    now+=500;Xlgt12(FUNC_LOOP);
    assert(duties[31] && !duties[32] && !duties[33] && duties[37]);
    XdrvMailbox.payload=0;CmndLampNight();Xlgt12(FUNC_SET_CHANNELS);
    now+=500;Xlgt12(FUNC_LOOP);
    assert(!duties[31] && duties[33]==4000);
    CmndLampStatus();
  }
#endif
  {
    // Night LED as its own light: LampNightLight with the Home Assistant JSON schema.
    auto cmnd=[](const char* text){
      static char buffer[64];snprintf(buffer,sizeof(buffer),"%s",text);
      XdrvMailbox.data=buffer;XdrvMailbox.data_len=strlen(buffer);XdrvMailbox.payload=atoi(buffer);
      CmndLampNightLight();Xlgt12(FUNC_SET_CHANNELS);now+=600;Xlgt12(FUNC_LOOP);
    };
    mqtt_connected=true;Xlgt12(FUNC_LOOP);
    assert(published_topic=="stat/lamp/NIGHTLIGHT" && published.find("\"OFF\"")!=std::string::npos);
    const unsigned before=publishes;
    Xlgt12(FUNC_LOOP);assert(publishes==before);                 // unchanged: no publish
    Light.power=0;Xlgt12(FUNC_SET_CHANNELS);now+=600;Xlgt12(FUNC_LOOP);
    cmnd("{\"state\":\"ON\",\"brightness\":40}");              // from off: night LED on at 40%
    assert(Settings->lamp_night==1 && (Light.power&kWhite) && YlxdWhiteDimmer()==40);
    assert(duties[31]==40*ylxd01yl::kNightPeriodCounts/100 && !duties[32] && !duties[33]);
    assert(published=="{\"state\":\"ON\",\"brightness\":40}");
    cmnd("{\"state\":\"ON\",\"brightness\":7}");
    assert(duties[31]==7*ylxd01yl::kNightPeriodCounts/100 && published.find(":7}")!=std::string::npos);
    cmnd("{\"state\":\"OFF\"}");                                 // off: dark, daylight selected
    assert(!Settings->lamp_night && !(Light.power&kWhite) && !duties[31] && !duties[32] && !duties[33]);
    assert(Settings->lamp_night_dimmer==7 && published=="{\"state\":\"OFF\",\"brightness\":7}");
    cmnd("{\"state\":\"ON\"}");                                  // on keeps the last brightness
    assert(Settings->lamp_night==1 && YlxdWhiteDimmer()==7 && duties[31]);
    XdrvMailbox.payload=0;XdrvMailbox.data_len=1;CmndLampNight();  // web button "Daylight"
    Xlgt12(FUNC_SET_CHANNELS);now+=600;Xlgt12(FUNC_LOOP);
    assert(!duties[31] && (duties[32]||duties[33]) && published.find("OFF")!=std::string::npos);
    cmnd("{\"state\":\"ON\",\"brightness\":100}");             // from daylight
    assert(duties[31]==ylxd01yl::kNightPeriodCounts && !duties[32] && !duties[33]);
    cmnd("OFF");assert(!duties[31] && !Settings->lamp_night && !(Light.power&kWhite));
    cmnd("{\"state\":\"OFF\"}");assert(!Settings->lamp_night);  // off again: nothing changes
    cmnd("25");assert(Settings->lamp_night==1 && YlxdWhiteDimmer()==25 && duties[31]);
    cmnd("0");assert(!Settings->lamp_night && !duties[31]);
    YlxdNightLightRefresh();const unsigned again=publishes;Xlgt12(FUNC_LOOP);
    assert(publishes==again+1);                                    // rediscovery republishes
    Light.power=kAllOn;Xlgt12(FUNC_SET_CHANNELS);now+=600;Xlgt12(FUNC_LOOP);
    mqtt_connected=false;
  }
  Xlgt12(FUNC_ABOUT_TO_RESTART);assert(!duties[32]);
  assert(!duties[30] && !duties[37] && !duties[38]);
  fail_write=true;Xlgt12(FUNC_SET_CHANNELS);
  assert(!YlxdReady && !duties[31] && !duties[32] && !duties[33]);
  assert(!duties[30] && !duties[37] && !duties[38]);
  puts("Production lamp driver: migration, fades, group brightness, power, restart and failure passed");
}
