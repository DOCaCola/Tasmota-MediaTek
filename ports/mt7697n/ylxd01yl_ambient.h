// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include "ylxd01yl_fade.h"

// Yeelight Ceiling 4 ambient (RGB) light, stock 2.0.2_0056 yglc_mixer_rgb_compute 0x100ef960 in RGB
// mode with the runtime configuration of yglc_init_settings 0x100bb4bc..0x100bb4ea: max 2000,
// minimum brightness 5 (0x100c2370), flux balancer and gamut path on, power cap 0x100ee4fc.
// The operations, their order, fused multiply-adds and the ARM comparison semantics for NaN
// (black yields NaN chromaticity, which stock forces to zero) are reproduced exactly.
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
namespace ylxd01yl {
constexpr uint32_t kAmbientFrequencyHz = 20000;
constexpr uint32_t kAmbientCounts = 2000;
constexpr unsigned kAmbientMinimum = 5;
// Electrical model of the power cap: watts per channel at full duty, and the limit.
constexpr float kAmbientWatts[3] = {7.6f, 5.8f, 5.5f};
constexpr float kAmbientLimitWatts = 7.0f;

struct Rgb { uint32_t r, g, b; };

// sRGB decoding of one channel byte as stock computes it (0x100eeb10: v/255, linear segment
// below 0.004045, otherwise its own double-precision power approximation 0x100ee838).
// Unicorn output of the unmodified stock code for all 256 inputs.
constexpr float kAmbientLinear[256] = {
  0x0p+0f, 0x1.3e4568p-12f, 0x1.2cfd9ap-10f, 0x1.5c0dd8p-10f,
  0x1.8f275p-10f, 0x1.c661a6p-10f, 0x1.00e922p-9f, 0x1.20c8eap-9f,
  0x1.42db2cp-9f, 0x1.6728eep-9f, 0x1.8dbe34p-9f, 0x1.b6a33ep-9f,
  0x1.e1e322p-9f, 0x1.07c454p-8f, 0x1.1fcc8ap-8f, 0x1.391022p-8f,
  0x1.5393fep-8f, 0x1.6f5b0ap-8f, 0x1.8c6a9ep-8f, 0x1.aac6d4p-8f,
  0x1.ca738ap-8f, 0x1.eb75f8p-8f, 0x1.06e7b6p-7f, 0x1.18c2cap-7f,
  0x1.2b4e18p-7f, 0x1.3e8bcap-7f, 0x1.527cf2p-7f, 0x1.6723f6p-7f,
  0x1.7c82aap-7f, 0x1.929a8ap-7f, 0x1.a96e64p-7f, 0x1.c0fde4p-7f,
  0x1.d94c0ap-7f, 0x1.f25a6cp-7f, 0x1.0615cp-6f, 0x1.135f74p-6f,
  0x1.210bcep-6f, 0x1.2f1b92p-6f, 0x1.3d8f88p-6f, 0x1.4c686ep-6f,
  0x1.5ba8p-6f, 0x1.6b4cbap-6f, 0x1.7b58bcp-6f, 0x1.8bccc2p-6f,
  0x1.9ca988p-6f, 0x1.adefcap-6f, 0x1.bfa0dep-6f, 0x1.d1bbep-6f,
  0x1.e44292p-6f, 0x1.f735ap-6f, 0x1.054adap-5f, 0x1.0f31bcp-5f,
  0x1.194fd6p-5f, 0x1.23a562p-5f, 0x1.2e32cap-5f, 0x1.38f95p-5f,
  0x1.43f73p-5f, 0x1.4f2decp-5f, 0x1.5a9dd8p-5f, 0x1.664748p-5f,
  0x1.722a86p-5f, 0x1.7e47e8p-5f, 0x1.8a9fb8p-5f, 0x1.9732d4p-5f,
  0x1.a40042p-5f, 0x1.b1091p-5f, 0x1.be4d92p-5f, 0x1.cbce0ep-5f,
  0x1.d98ad2p-5f, 0x1.e78424p-5f, 0x1.f5ba72p-5f, 0x1.0216d2p-4f,
  0x1.096f2cp-4f, 0x1.10e71p-4f, 0x1.187d2p-4f, 0x1.20325ap-4f,
  0x1.2806dep-4f, 0x1.2ffad4p-4f, 0x1.380e5cp-4f, 0x1.40419ap-4f,
  0x1.4894bp-4f, 0x1.5107cp-4f, 0x1.599b72p-4f, 0x1.624eb8p-4f,
  0x1.6b226ap-4f, 0x1.7416a4p-4f, 0x1.7d2b88p-4f, 0x1.866136p-4f,
  0x1.8fb7cep-4f, 0x1.992f72p-4f, 0x1.a2c842p-4f, 0x1.ac8274p-4f,
  0x1.b65de6p-4f, 0x1.c05af2p-4f, 0x1.ca7b04p-4f, 0x1.d4bb52p-4f,
  0x1.df1d94p-4f, 0x1.e9a1e6p-4f, 0x1.f4487p-4f, 0x1.ff1144p-4f,
  0x1.04fe42p-3f, 0x1.0a852ap-3f, 0x1.101d68p-3f, 0x1.15c708p-3f,
  0x1.1b821ep-3f, 0x1.214f48p-3f, 0x1.272d52p-3f, 0x1.2d1d02p-3f,
  0x1.331e66p-3f, 0x1.39318ep-3f, 0x1.3f5686p-3f, 0x1.458d6p-3f,
  0x1.4bd624p-3f, 0x1.5230e2p-3f, 0x1.589da8p-3f, 0x1.5f1c88p-3f,
  0x1.65ad8cp-3f, 0x1.6c50ep-3f, 0x1.730648p-3f, 0x1.79ce0ap-3f,
  0x1.80a82ep-3f, 0x1.8795e4p-3f, 0x1.8e94c8p-3f, 0x1.95a638p-3f,
  0x1.9cca42p-3f, 0x1.a400f2p-3f, 0x1.ab4a54p-3f, 0x1.b2a67ap-3f,
  0x1.ba1578p-3f, 0x1.c19748p-3f, 0x1.c92c04p-3f, 0x1.d0d3b6p-3f,
  0x1.d88e6ep-3f, 0x1.e05c3ep-3f, 0x1.e83d26p-3f, 0x1.f03226p-3f,
  0x1.f83946p-3f, 0x1.0029dap-2f, 0x1.0440bcp-2f, 0x1.08615p-2f,
  0x1.0c8b9ep-2f, 0x1.10bfaap-2f, 0x1.14fd7cp-2f, 0x1.194518p-2f,
  0x1.1d9686p-2f, 0x1.21f1ccp-2f, 0x1.2656eep-2f, 0x1.2ac5f4p-2f,
  0x1.2f3ee6p-2f, 0x1.33c1c6p-2f, 0x1.384ebp-2f, 0x1.3ce57ap-2f,
  0x1.41864ap-2f, 0x1.463126p-2f, 0x1.4ae612p-2f, 0x1.4fa51cp-2f,
  0x1.546e32p-2f, 0x1.59416ep-2f, 0x1.5e1ed2p-2f, 0x1.630768p-2f,
  0x1.67f918p-2f, 0x1.6cf4fep-2f, 0x1.71fb26p-2f, 0x1.770b94p-2f,
  0x1.7c265p-2f, 0x1.814b6p-2f, 0x1.867ac8p-2f, 0x1.8bb48ep-2f,
  0x1.90f8bap-2f, 0x1.96474ep-2f, 0x1.9ba054p-2f, 0x1.a103cep-2f,
  0x1.a671c4p-2f, 0x1.abea3cp-2f, 0x1.b16d3ap-2f, 0x1.b6fac4p-2f,
  0x1.bc92ep-2f, 0x1.c23662p-2f, 0x1.c7e394p-2f, 0x1.cd9b6ep-2f,
  0x1.d35df4p-2f, 0x1.d92b2ap-2f, 0x1.df0316p-2f, 0x1.e4e5bep-2f,
  0x1.ead328p-2f, 0x1.f0cb58p-2f, 0x1.f6ce52p-2f, 0x1.fcdc2p-2f,
  0x1.017a64p-1f, 0x1.048c24p-1f, 0x1.07a354p-1f, 0x1.0abff6p-1f,
  0x1.0de21p-1f, 0x1.1109ap-1f, 0x1.1436acp-1f, 0x1.176952p-1f,
  0x1.1aa152p-1f, 0x1.1dded8p-1f, 0x1.2121e6p-1f, 0x1.246a7ep-1f,
  0x1.27b8a2p-1f, 0x1.2b0c56p-1f, 0x1.2e667ep-1f, 0x1.31c542p-1f,
  0x1.35299cp-1f, 0x1.38939p-1f, 0x1.3c031ep-1f, 0x1.3f784ep-1f,
  0x1.42f31cp-1f, 0x1.46739p-1f, 0x1.49f9a8p-1f, 0x1.4d856ap-1f,
  0x1.5116d8p-1f, 0x1.54adf2p-1f, 0x1.584abep-1f, 0x1.5bed3ap-1f,
  0x1.5f9572p-1f, 0x1.63435cp-1f, 0x1.66f702p-1f, 0x1.6ab064p-1f,
  0x1.6e6f86p-1f, 0x1.723468p-1f, 0x1.75ff1p-1f, 0x1.79cf7ep-1f,
  0x1.7da676p-1f, 0x1.818262p-1f, 0x1.85641ep-1f, 0x1.894baep-1f,
  0x1.8d3912p-1f, 0x1.912c4cp-1f, 0x1.95256p-1f, 0x1.99245p-1f,
  0x1.9d291ep-1f, 0x1.a133cep-1f, 0x1.a5445ep-1f, 0x1.a95ad4p-1f,
  0x1.ad7732p-1f, 0x1.b1997ap-1f, 0x1.b5c1aep-1f, 0x1.b9efdp-1f,
  0x1.be23e4p-1f, 0x1.c25de6p-1f, 0x1.c69de6p-1f, 0x1.cae3d8p-1f,
  0x1.cf2fcap-1f, 0x1.d381aep-1f, 0x1.d7d99cp-1f, 0x1.dc378p-1f,
  0x1.e09b94p-1f, 0x1.e50574p-1f, 0x1.e9756ap-1f, 0x1.edeb62p-1f,
  0x1.f26774p-1f, 0x1.f6e98cp-1f, 0x1.fb71cp-1f, 0x1p+0f,
};

// Calibration block 0x10143e64: XYZ -> device RGB matrix, gamut edges (slope, intercept),
// clamp limits and flux weights.
namespace ambient_cal {
constexpr float m[9] = {0x1.473314p+0f, -0x1.affc04p-3f, -0x1.8c0bc2p-3f,
                        -0x1.cbfb0cp-1f, 0x1.0724d6p+1f, -0x1.48ad18p-6f,
                        0x1.6d556ep-4f, -0x1.a5f5p-3f, 0x1.aecbbcp-1f};
constexpr float s24 = -0x1.43fa36p+0f, i28 = 0x1.c27808p-1f;
constexpr float s2c = 0x1.4475ep+0f, i30 = -0x1.a199e4p-4f;
constexpr float s34 = -0x1.1c1c9cp-2f, i38 = 0x1.fcc3cep-2f;
constexpr float s3c = 0x1.4f6bcap+6f, i40 = -0x1.60a462p+3f;
constexpr float s44 = -0x1.6fb06p-1f, i48 = 0x1.9b49a8p-1f;
constexpr float s4c = 0x1.b145d2p-2f, i50 = 0x1.3ca9d4p-7f;
constexpr float x54 = 0x1.640b78p-1f, x5c = 0x1.1e4f76p-3f, x64 = 0x1.0ebeep-3f;
constexpr float w[3] = {0x1.4aae14p+7f, 0x1.dfp+7f, 0x1.5dba5ep+5f};
}

// vcvt.u32.f32: truncation, NaN and negative values give 0, saturation at 2^32-1.
inline uint32_t armUnsigned(float v) {
  if (!(v > 0.0f)) return 0;
  if (v >= 4294967296.0f) return 0xffffffffu;
  return uint32_t(v);
}

inline bool ambientNear(float centre, float value, float tolerance) {
  float d = centre - value;
  if (!(d > 0.0f)) d = value - centre;  // "it le" is also taken for an unordered result
  return d < tolerance;
}

// xyY (Y = 1) -> device RGB (0x100ef600), normalized to the largest channel and clamped
// at zero (0x100ef574).
inline void ambientDevice(float x, float y, float o[3]) {
  using namespace ambient_cal;
  const float X = x/y;
  const float Z = ((1.0f-x)-y)/y;
  float r = __builtin_fmaf(m[0],X,m[1]); r = __builtin_fmaf(m[2],Z,r);
  float g = __builtin_fmaf(m[3],X,m[4]); g = __builtin_fmaf(m[5],Z,g);
  float b = __builtin_fmaf(m[6],X,m[7]); b = __builtin_fmaf(m[8],Z,b);
  const float sum = (r+g)+b;
  r = r/sum; g = g/sum; b = b/sum;
  float peak = !(r < g) ? r : g;
  if (peak < b) peak = b;
  if (peak < 0.0f) peak = 0.0f;
  const float inverse = 1.0f/peak;
  r *= inverse; g *= inverse; b *= inverse;
  o[0] = !(r > 0.0f) ? 0.0f : r;
  o[1] = !(g > 0.0f) ? 0.0f : g;
  o[2] = !(b > 0.0f) ? 0.0f : b;
}

// Gamut mapping 0x100ef690: points outside the device triangle move onto its edge.
inline void ambientGamut(float x, float y, float o[3]) {
  using namespace ambient_cal;
  enum { Inside, EdgeE, EdgeF, EdgeC } edge;
  const float d1 = y - __builtin_fmaf(s2c,x,i30);
  const float d0 = y - __builtin_fmaf(s24,x,i28);
  bool checkE;
  if (d1 > 0.0f) {
    if (d0 > 0.0f) checkE = true;
    else { edge = (y - __builtin_fmaf(s3c,x,i40)) > 0.0f ? EdgeC : Inside; checkE = false; }
  } else if ((y - __builtin_fmaf(s34,x,i38)) > 0.0f) {
    checkE = true;
  } else {
    edge = (y - __builtin_fmaf(s4c,x,i50)) > 0.0f ? Inside : EdgeF;
    checkE = false;
  }
  if (checkE) edge = (y - __builtin_fmaf(s44,x,i48)) > 0.0f ? EdgeE : Inside;
  float cx = x, cy = y;
  if (edge == EdgeE) {
    if (x > x54) cx = x54;
    if (cx < x5c) cx = x5c;
    cy = __builtin_fmaf(s44,cx,i48);
  } else if (edge == EdgeF) {
    if (x < x64) cx = x64;
    if (cx > x54) cx = x54;
    cy = __builtin_fmaf(s4c,cx,i50);
  } else if (edge == EdgeC) {
    if (x < x64) cx = x64;
    if (cx > x5c) cx = x5c;
    cy = __builtin_fmaf(s3c,cx,i40);
  }
  ambientDevice(cx, cy, o);
}

// Requested colour (0..255 per channel, as set) and brightness percent -> PWM counts.
inline Rgb ambient(uint8_t red, uint8_t green, uint8_t blue, unsigned percent) {
  const float scale = brightnessFraction(percent, kAmbientMinimum);
  const float full = float(kAmbientCounts);
  float o[3];
  int primary = -1;
  if (red == 255 && !green && !blue) primary = 0;
  else if (!red && green == 255 && !blue) primary = 1;
  else if (!red && !green && blue == 255) primary = 2;
  float x = 0, y = 0;
  if (primary < 0) {
    const float lr = kAmbientLinear[red], lg = kAmbientLinear[green], lb = kAmbientLinear[blue];
    float X = lg*0.3576f; X = __builtin_fmaf(lr,0.4124f,X); X = __builtin_fmaf(lb,0.1805f,X);
    float Y = lg*0.7152f; Y = __builtin_fmaf(lr,0.2126f,Y); Y = __builtin_fmaf(lb,0.0722f,Y);
    float Z = lg*0.1192f;
    const float xy = X+Y;
    Z = __builtin_fmaf(lr,0.0193f,Z); Z = __builtin_fmaf(lb,0.9505f,Z);
    const float sum = xy+Z;
    x = X/sum; y = Y/sum;
    if (ambientNear(0.64f,x,0.01f) && ambientNear(0.33f,y,0.01f)) primary = 0;
    else if (ambientNear(0.3f,x,0.005f) && ambientNear(0.6f,y,0.005f)) primary = 1;
    else if (ambientNear(0.15f,x,0.01f) && ambientNear(0.06f,y,0.01f)) primary = 2;
  }
  if (primary >= 0) {
    // Pure primaries bypass gamut mapping and the flux balancer.
    const float off = (scale*0.0f)*full;
    for (int i = 0; i < 3; ++i) o[i] = i == primary ? scale*full : off;
  } else {
    ambientGamut(x, y, o);
    for (float& v : o) v = v*scale;
    using ambient_cal::w;
    const float average = ((w[0]+w[1])+w[2])/3.0f;
    float weighted = o[1]*w[1];
    weighted = __builtin_fmaf(o[0],w[0],weighted);
    weighted = __builtin_fmaf(o[2],w[2],weighted);
    const float k = weighted > average ? average/weighted : 1.0f;
    for (float& v : o) v = v*k;
    for (float& v : o) v = v*full;
  }
  // Power cap 0x100ee4fc.
  float watts = (o[1]/full)*kAmbientWatts[1];
  watts = __builtin_fmaf(o[0]/full,kAmbientWatts[0],watts);
  watts = __builtin_fmaf(o[2]/full,kAmbientWatts[2],watts);
  const float k = watts > kAmbientLimitWatts ? kAmbientLimitWatts/watts : 1.0f;
  for (float& v : o) v = v*k;
  return {armUnsigned(o[0]+0.49f), armUnsigned(o[1]+0.49f), armUnsigned(o[2]+0.49f)};
}

inline bool equal(Rgb a, Rgb b) { return a.r==b.r && a.g==b.g && a.b==b.b; }

// Stock rgb_interpolate 0x100ef374: each channel uses the same scalar step as the night LED
// (its floor remap 0x100ef1e4 is a no-op with the zero offsets at 0x10143e64+0x84). The
// transition manager (0x100c233a..0x100c235e) selects curve 0 (linear) when the requested
// brightness equals the last completed one and curve 1 (cubic) otherwise, like the night LED.
class AmbientFade {
 public:
  void set(Rgb end, unsigned brightness, uint32_t duration, uint32_t now) {
    start_=current_; target_=end; requested_brightness_=brightness;
    cubic_=completed_brightness_!=brightness;
    began_=now; step_=0;
    if (!duration || equal(start_,target_)) {
      current_=target_; steps_=0; completed_brightness_=brightness;
      return;
    }
    if (duration<300) duration=300;
    if (duration>3600000) duration=3600000;
    steps_=(duration+9)/10;
  }
  bool poll(uint32_t now) {
    if (!active()) return false;
    unsigned due=(now-began_)/10+1;
    if (due>steps_) due=steps_;
    if (due<=step_) return false;
    step_=due;
    if (step_>=steps_) current_=target_;
    else current_={scalar(start_.r,target_.r,step_,steps_,current_.r,cubic_),
                   scalar(start_.g,target_.g,step_,steps_,current_.g,cubic_),
                   scalar(start_.b,target_.b,step_,steps_,current_.b,cubic_)};
    if (!active()) completed_brightness_=requested_brightness_;
    return true;
  }
  bool active() const { return step_<steps_; }
  Rgb current() const { return current_; }
  Rgb target() const { return target_; }
  void off() { current_=start_=target_={0,0,0}; steps_=step_=0; completed_brightness_=0; }
 private:
  Rgb current_{},start_{},target_{};
  uint32_t began_=0;
  unsigned step_=0,steps_=0,requested_brightness_=0,completed_brightness_=0;
  bool cubic_=false;
};
}
#pragma GCC pop_options
