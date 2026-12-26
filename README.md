# TimeStyle

A stylish, modern watchface for the Pebble watch.

<img src="appstore/banner-01.png" width="360" height="160">

Inspired by the visual language of the Timeline found on the Pebble Time, TimeStyle is designed as the “present” to complement the Timeline’s “past” and “future”.

* Readable: With more than 80% of the display area devoted to the time and 6 font options, TimeStyle is designed for readability in all conditions. Unlike most other Pebble faces, time text is displayed using antialiasing, achieved using palette swapping.
* Colorful: includes over 20 preset color schemes, and also supports custom colors using any color the Pebble Time can display&mdash;also supports saving, loading, and sharing custom presets!
* Configurable: TimeStyle features a wide variety of different complications, including step counts, sleep times, weather forecasts, the week number, seconds, the time in another time zone, the battery level, and more.
* Keeps you informed: TimeStyle automatically displays notifications when the battery is low or when your phone disconnects.
* Works in 30 different languages, more than any other Pebble face: English, French, German, Spanish, Italian, Dutch, Turkish, Czech, Slovak, Portuguese, Greek, Swedish, Polish, Romanian, Vietnamese, Catalan, Norwegian, Russian, Estonian, Basque, Finnish, Danish, Lithuanian, Slovenian, Hungarian, Croatian, Serbian, Irish, Latviann, and Ukrainian.

## Want to try it?

Download on the Pebble store at the link below:
<https://apps.repebble.com/55a5c024f4510f794c000071>

## Contributing

Want to contribute to TimeStyle? Have a look at [the various feature requests that are still outstanding](https://github.com/freakified/TimeStylePebble/issues?q=is%3Aopen+is%3Aissue) -- just comment on one if you're interested in working on it!

## Building and testing

Use [Pebble SDK 4.44](https://developer.repebble.com/sdk/) and pebble-tool 5.5.1
or newer. On Windows, run the SDK commands inside Ubuntu 24.04 or newer in WSL2:

```sh
uv tool install pebble-tool
pebble sdk install 4.44
pebble sdk activate 4.44
pebble build
npm test
bash tests/run-watch-tests.sh
```

`sdkVersion` remains `"3"` as required by the SDK. The SDK 4.44 permission
manifest explicitly allows location, local development networking, and the
weather/configuration hosts; existing widget settings and storage are unchanged.

### Battery optimizations

The clock retains fitted geometry on every platform. Colour devices also
retain packed, transparent coverage masks for the current hours and minutes.
Only the changed row is discarded on a time
update; font/layout changes invalidate both. Coverage is blended onto the
current framebuffer, rather than replaying a screenshot containing stale
widgets. Low-memory devices retain the original renderer, with a logged warning
and an 8 KiB heap reserve when allocating caches.
Monochrome devices keep the original rasterizer rather than coverage replay;
the latter was not stable in the constrained Diorite emulator.

Heart rate is read outside drawing, once per minute or health event. Unchanged
readings do not request redraws. Sidebar geometry and icon palettes are reused
until their inputs change; status icons only request redraws when their
appearance changes. Font/weight switches release the clock's coverage masks
before allocating replacement fonts.

Weather still polls every 30 minutes. Overlapping requests are coalesced, failed
Bluetooth deliveries retry the already-fetched payload up to three times, and
HTTP requests time out after 15 seconds. Unchanged weather does not generate
repeat messages within a companion session, flash writes, icon reloads or
screen refreshes. Forced configuration refreshes still send a full payload.

These reduce redundant work without changing the displayed widgets, colours,
or heart-rate sampling policy. Actual battery-life gains require measurements
on a physical watch.

### Pixel-exact emulator regression

[tests/emulator_regression.py](tests/emulator_regression.py) compares original
and optimized builds on all six targets in this branch, including the Terminal Green
steps/heart-rate/battery/date/forecast/UV configuration. Both bundles must be
built with `FAKE_TIME=1`. For example, using the original 8.1.0 revision:

```sh
mkdir -p build/baseline-source
git archive 89e6bc6 | tar -x -C build/baseline-source
(cd build/baseline-source && FAKE_TIME=1 pebble build)
FAKE_TIME=1 pebble build
"$(uv tool dir)/pebble-tool/bin/python" tests/emulator_regression.py \
  --baseline build/baseline-source/build/baseline-source.pbw
pebble build
```

The test uses a no-op companion to prevent real weather from replacing its
fixtures; the real companion is covered by `npm test`. Screenshots and
differences are saved under `build/tests/emulator`. Emery waits for its
past-minute filtered heart-rate reading before comparing images. The final
`pebble build` restores real-time operation for installation.

The expanded matrix covers all three typefaces with all four weight
combinations, battery/date formats, colour changes, connectivity and timeline
quick view. Use `--platforms emery,chalk` to select targets, `--core` for the
14-case core matrix, or `--only` with comma-separated case names.
Round fixtures respect their arc budgets rather than copying an overflowing
large-rect sidebar. World time is pinned through its offset, without jumping
the emulator's system clock backwards and disrupting its health service.
Health fixtures are populated before launching the app so the deliberately
fixed clock does not leave the existing minute-based steps cache stale.

`--optimized-only` explicitly runs rendering smoke tests rather than pixel
comparisons. `--fresh-cases` relaunches before independent configurations, while
keeping repeat/recolour/connectivity pairs together.
With SDK 4.44 the original Chalk build can stop answering during configuration
changes and the Bluetooth-disconnect fixture. Do not count these failures as
passing comparisons; use bounded smoke tests where the baseline is unstable.

Verified coverage for this change:

| Check | Result |
| --- | --- |
| SDK 4.44 production build | All six targets |
| Companion weather tests | 9 passing tests |
| Native C tests, colour and monochrome | 14 passing test groups |
| Emery, including all fonts/weights and Terminal Green | 40 pixel-exact comparisons |
| Basalt, Diorite, Flint, Gabbro | 14 pixel-exact core comparisons each |
| Chalk, including all fonts/weights and quick view | 38 rendering smoke tests, not baseline comparisons |
| Production Emery install | Real minute progression and settled heart rate |

Chalk disconnect/reconnect validation remains blocked by the disconnect
failure reproduced in the original build. Battery life still needs physical
watch testing; the emulator comparisons do not measure power consumption.
