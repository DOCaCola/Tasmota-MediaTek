# YLXD01YL light driver

The native build uses Tasmota's CCT controls and XLGT12 with the stock lamp's
calibrated PWM targets and ordinary setting-transition algorithm.

- `Power`, `Dimmer`, `CT` control the selected day/night group.
- `LampNight 0/1` selects day/night without changing power. Each group remembers
  its own dimmer. Schema 3 preserves the selected group's existing dimmer;
  the other defaults to day 10% or night 5%. Off retains brightness.
- `LampNightLight` treats the night LED as its own light (Home Assistant JSON
  schema: `{"state":"ON","brightness":40}`, also `ON`, `OFF`, `0..100`). ON
  selects night, sets the brightness if given and powers the white group; OFF
  powers it off and selects daylight again. State is published retained to
  `stat/<topic>/NIGHTLIGHT`; discovery announces it as a dimmable light.
- `LampDayLight` is its counterpart for the main LEDs
  (`{"state":"ON","brightness":40,"color_temp":4000}` with Kelvin, also `ON`,
  `OFF`, `0..100`). ON selects daylight, applies brightness and colour
  temperature if given and powers the white group; OFF powers it off only while
  daylight is selected. It reports ON only for daylight with power, so the main
  and night lights are never on together. State is published retained to
  `stat/<topic>/DAYLIGHT`; discovery announces it as a CCT light (2700–6500 K).
- `LampPowerOnMode 0` (default, schema 4) starts the white group as daylight
  after a power cut, for example from a wall switch or relay; `1` keeps the
  group used last; `2` starts as the night LED. Software restarts and OTA always keep the last group.
- `Fade 0` applies targets immediately. `Fade 1` uses calibrated duty-space
  transitions. `Speed` sets duration to speed * 500 ms; scheduler interval 10 ms.
  New settings replace the current transition from its last emitted PWM duty.
  Day is linear; night uses the stock directional cubic when brightness changes.
- Day CT range is 153–370 mired, clamped to 6500–2700 K at the endpoints.
- `LedTable` stays off: the calibrated driver owns the brightness transfer function.
- `LampStatus` returns mode, separate dimmers, fade activity, target duties and
  hardware duty/frequency/running readback in warm/cold/night order.

Day conversion uses stock's minimum-brightness parameter 15: requested 1–100%
becomes 15–100% before the calibrated eleven-point CT table and 8% electrical
floor are applied. Zero remains off. Night has linear 0–100% brightness without
these daylight floors. This corrects the earlier isolated converter comparison,
which used minimum 0 despite runtime stock setup selecting 15.

All 383901 daylight Kelvin/percent targets match original stock 1.5.9_0189 ARM
execution, for both host and Cortex-M4 builds. 1800 original ARM transition
vectors also match both builds. The implementation covers ordinary setting
replacement, not the stock flow-effect queue or its in-place flow retarget mode.
Tasmota Wakeup supplies its own evolving brightness without an extra fade.
Cross-group selection disables the previous group and starts the selected group
from off; stock cross-group scheduling has not been claimed equivalent.

Each channel is bounded to 4000 counts. Combined daylight is bounded to 4320:
stock fades between pure warm and pure cold temporarily substitute 320 for zero
endpoints. Night/day never overlap. Updates reduce duties before increasing
other channels, preserving bounds at each HAL call.

## Yeelight Ceiling 3 calibration

`build.py --lamp ceiling3` (define `MT7697_LAMP_CEILING3`) selects the daylight
table of Yeelight Ceiling 3 (`yeelink.light.ceiling3`) stock 2.0.2_0048 at
0x10140528 instead of the YLXD01YL table. Pins, PWM setup, converter algorithm
(0x100ec71c), minimum brightness 15 for day and 0 for night, the 8% correction
and the 320-count fade substitute are the same as in 1.5.9_0189; only the
interior calibration points differ (2700 K and 6500 K endpoints are equal).
`Status 2`/`Status 0` report the hardware as "YLXD01YL, Ceiling 3 calibration".

Unicorn execution of the unmodified 2.0.2 converter matches the driver for all
404101 Kelvin (2600-6600) x percent (0-100) pairs with either table, for both the
runtime minimum 15 and the raw converter; with the YLXD01YL table it also
reproduces the 1.5.9 vectors in this directory. `stock_ceiling3_vectors.h` and
`stock_ceiling3_targets.h` hold the Ceiling 3 vectors used by the host and ARM
tests. Like stock, 221 full-brightness Ceiling 3 targets between 4305 K and
4577 K reach 4001-4002 combined counts (per-channel +0.49 rounding); the
combined PWM bound of 4320 is unchanged.

## Yeelight Ceiling 4 calibration

`build.py --lamp ceiling4` (define `MT7697_LAMP_CEILING4`) targets Yeelight
Ceiling 4 (`yeelink.light.ceiling4`) stock 2.0.2_0056. Its daylight converter
(0x100eeef8), fade interpolation (0x100ee6d8), brightness scaling and
correction are instruction-identical to the Ceiling 3; the differences are data:

- daylight table at 0x10144018 (same row layout, own interior points);
- floor 10% instead of 8% at table+0x154/+0x158. Stock uses this value three
  times: the converter cut-off, the electrical correction (0.10 instead of
  0.08) and the fade substitute for a zero endpoint (400 instead of 320
  counts, combined PWM bound 4400);
- night LED at 20 kHz with 2000 counts (stock PWM table 0x101509b8); night
  duty is `percent × 20`, without correction, minimum brightness 0;
- three ambient RGB outputs, GPIO29/PWM30 red, GPIO59/PWM38 green and
  GPIO58/PWM37 blue at 20 kHz (2000 counts), configured like stock (zero duty
  before pinmux).

Unicorn execution of the unmodified 2.0.2_0056 converter matches the driver for
all 404101 Kelvin x percent pairs, for the runtime minimum 15 and the raw
converter. The stock fade code reproduces all 1800 inputs of
`stock_fade_vectors.h` with an 8% floor; with the Ceiling 4 floor 479 daylight
steps change, and `stock_ceiling4_fades.h` holds that output.
`stock_ceiling4_vectors.h` and `stock_ceiling4_targets.h` hold the converter
and target vectors. With the 10% floor added to both channels, stock reaches up
to 4163 combined daylight counts (4162 K, 100%). `Status 2`/`Status 0` report
"YLXD01YL, Ceiling 4 calibration".

### Ceiling 4 ambient light

The Ceiling 4 build is a Tasmota split light (`LT_RGBWC`, SetOption37 128, set
by the driver): Power1/Dimmer1/Color is the ambient RGB light, Power2/Dimmer2/CT
the white group. `LampNight` switches the white group between daylight and the
night LED, so those two never run together, as in stock; the ambient light is
independent. Home Assistant's Tasmota integration creates one RGB and one CT
light; the night LED is announced as its own dimmable light (see `LampNightLight`). First boot sets the stock
defaults: ambient orange (0xFF8000) at 100% and cold white at 10%, all off.

`ylxd01yl_ambient.h` reproduces stock `yglc_mixer_rgb_compute` 0x100ef960 in RGB
mode with the runtime configuration of `yglc_init_settings`: sRGB decoding
(the 256 stock results of its own power approximation are tabulated), XYZ and
xy, the pure-primary shortcut (exact or within the stock xy tolerance boxes),
gamut mapping onto the device triangle (0x100ef690), the XYZ→device matrix with
normalization (0x100ef600, 0x100ef574), brightness with minimum 5, the flux
balancer (weights 165.34/239.5/43.716) and the power cap 0x100ee4fc
(7.6/5.8/5.5 W per channel at full duty, 7 W total), then +0.49 rounding.
Fused multiply-adds, operation order and the ARM comparison results for NaN
(black) are kept. Two stock properties follow from this: white saturates at
about 39% brightness (529/787/530 counts), and pure red is limited to 1842.

Ambient fades use stock `rgb_interpolate` 0x100ef374: the night LED's scalar
step per channel, linear while the brightness is unchanged and cubic when it
changes (transition manager 0x100c233a). A command for one light does not
restart a running fade of the other.

Validation: the port matches the unmodified stock code in Unicorn for all
16777216 colours at 100% and for 329682 further colour/brightness inputs (a 16-step grid at seven brightness levels, 300000
random inputs and the primaries at every brightness); the
stock interpolation matches the scalar step for 20000 random steps (60000
channel values). `stock_ceiling4_ambient.h` holds 1606 conversion and 300 fade
vectors from the stock code, checked on the host and on Cortex-M4
(`arm_runtime_test.py`). `ambient_test.cpp` also checks the PWM power envelope
(76r + 58g + 55b <= 140093, i.e. 7 W plus the rounding of three channels) for
every colour at 1%, 39% and 100%; the PWM backend rejects any write outside it.

## Pins and PWM

GPIO31/PWM32 warm, GPIO32/PWM33 cold and GPIO30/PWM31 night use mux9, a 40 MHz
source and 10 kHz PWM (Ceiling 4: night and the ambient outputs 20 kHz, see
above). Initialization writes zero before pinmux. Partial HAL
failure stops all outputs and disables updates until reboot. Restart turns them
off. Hardware readback does not measure emitted light.

Schema/mode/day-dimmer/night-dimmer occupy settings offsets 0x404–0x407;
settings length and subsequent fields are unchanged. First lighting-capable boot
starts off with PowerOnState 0. The reserved-SRAM restart classifier and remaining cold-boot validation gap
are described in [POWER_AND_MQTT.md](POWER_AND_MQTT.md). SetOption37/68/92 cannot remap this board's fixed channel topology.

Validation: tests/run.py covers driver dispatch, migration, separate dimmers,
HAL failure, fade replacement, timer wrap and bounds; arm_runtime_test.py runs
stock-derived targets/fades on Cortex-M4 with the SDK runtime. The stock-derived test vectors are included; private firmware dumps and
research captures are not required for these checks.
