"""Compare FAKE_TIME builds pixel for pixel, or smoke-test optimized rendering."""
import argparse
import importlib.util
import json
from pathlib import Path
import subprocess
import time
import zipfile

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("matrix", ROOT / "tools" / "screenshot_matrix.py")
matrix = importlib.util.module_from_spec(spec)
spec.loader.exec_module(matrix)


def run(args, platform, check=True, attempts=3):
    command = ["pebble", *map(str, args), "--emulator", platform, "--vnc"]
    for attempt in range(attempts):
        result = subprocess.run(command, cwd=ROOT, text=True, capture_output=True, timeout=90)
        if result.returncode == 0:
            return result
        if not check:
            raise RuntimeError("Unsupported test control: " + " ".join(command) + "\n" + result.stderr)
        if attempt + 1 < attempts:
            time.sleep(1)
    raise RuntimeError(" ".join(command) + "\n" + result.stdout + result.stderr)


matrix.run_pebble = run


def rendering_bundle(source, output):
    # The real companion is tested separately; no GPS/API traffic may change
    # the synthetic weather during the watch-rendering comparison.
    with zipfile.ZipFile(source) as original, zipfile.ZipFile(output, "w") as target:
        for entry in original.infolist():
            data = original.read(entry.filename)
            if entry.filename == "pebble-js-app.js":
                data = b"Pebble.addEventListener('ready', function () {});"
            target.writestr(entry, data)


def cases(defaults):
    user = {
        "SettingColorBG": "#000000",
        "SettingColorTime": "#00FF00",
        "SettingColorSidebar": "#00FF00",
        "SettingClockFontId": 1,
        "SettingClockHoursBold": 1,
        "SettingClockMinutesBold": 1,
        "SettingWidget0ID": "STEP_COUNTER",
        "SettingWidget1ID": "HEARTRATE",
        "SettingWidget2ID": "BATTERY_METER",
        "SettingWidget3ID": "DATE",
        "SettingWidget4ID": "EMPTY",
        "SettingWidget5ID": "EMPTY",
        "SettingBottomBarWidget0ID": "WEATHER_FORECAST_TODAY",
        "SettingBottomBarWidget1ID": "WEATHER_UV_INDEX",
        "SettingBottomBarWidget2ID": "EMPTY",
        "SettingBatteryDisplay": 0,
        "SettingBatteryHidePercent": 0,
        "SettingBatterySmallText": 0,
        "SettingDateDisplay": 0,
    }
    variations = [
        ("terminal-green", {}),
        ("repeat-identical", {}),
        ("avenir-aa", {"SettingClockFontId": 0}),
        ("avenir-aa-repeat", {"SettingClockFontId": 0}),
        ("garamond-aa", {"SettingClockFontId": 5}),
        ("regular", {"SettingClockHoursBold": 0, "SettingClockMinutesBold": 0}),
        ("left-wide", {"SettingLayoutId": 1, "SettingUseWideSidebar": 1}),
        ("large-text", {"SettingUseLargeFonts": 1}),
        ("no-bottom-bar", {"SettingBottomBarWidget0ID": "EMPTY",
                           "SettingBottomBarWidget1ID": "EMPTY"}),
        ("loading", {"WeatherUVIndex": -2147483648,
                     "WeatherForecastHighTemp": -2147483648,
                     "WeatherForecastLowTemp": -2147483648}),
        ("connected-icon", {"SettingStatusShowConnection": 1}),
        ("hide-connected-icon", {}),
        ("light-background", {"SettingColorBG": "#FFFFFF",
                              "SettingColorTime": "#0055FF"}),
        ("sun-world-seconds", {"SettingWidget0ID": "SECONDS",
                               "SettingWidget1ID": "WORLD_TIME_1",
                               "SettingWidget2ID": "NEXT_SUN_EVENT",
                               "SettingBottomBarWidget0ID": "STEP_COUNTER",
                               "SettingBottomBarWidget1ID": "EMPTY"}),
    ]
    for font_name, font_id in [("avenir", 0), ("leco", 1), ("garamond", 5)]:
        for weight, hours, minutes in [
            ("bold", 1, 1), ("hours-bold", 1, 0),
            ("minutes-bold", 0, 1), ("regular", 0, 0)
        ]:
            variations.append((f"font-{font_name}-{weight}", {
                "SettingClockFontId": font_id,
                "SettingClockHoursBold": hours,
                "SettingClockMinutesBold": minutes,
            }))
    variations.extend([
        ("battery-text", {"SettingBatteryDisplay": 1}),
        ("battery-icon", {"SettingBatteryDisplay": 2}),
        ("battery-small", {"SettingBatterySmallText": 1, "SettingBatteryHidePercent": 1}),
        ("date-full", {"SettingDateDisplay": 1}),
        ("date-day-date", {"SettingDateDisplay": 2}),
        ("date-date-month", {"SettingDateDisplay": 3}),
        ("date-only", {"SettingDateDisplay": 4}),
        ("aa-recolour", {"SettingClockFontId": 0, "SettingColorBG": "#555555",
                        "SettingColorTime": "#0055FF"}),
        ("aa-recolour-repeat", {"SettingClockFontId": 0, "SettingColorBG": "#555555",
                               "SettingColorTime": "#FF55FF"}),
        ("both-arcs", {"SettingColorBothArcs": 1}),
        ("disconnected", {"_connected": False}),
        ("reconnected", {"_connected": True}),
        ("quick-view", {"_quick_view": "on"}),
        ("quick-view-dismissed", {"_quick_view": "off"}),
    ])
    return [(name, {**defaults, **user, **overrides}) for name, overrides in variations]


def capture(bundle, label, platform, output, configurations, keys, uuid, fresh_cases):
    run(["emu-battery", "--percent", "80"], platform)
    run(["emu-bt-connection", "--connected", "yes"], platform)
    run(["emu-set-timeline-quick-view", "off"], platform)
    if platform == "emery":
        run(["emu-steps", "2700"], platform)
        run(["emu-heart-rate", "72"], platform)
    # Populate health before launch: FAKE_TIME deliberately never advances the
    # minute key used by the existing steps cache.
    run(["install", bundle], platform)
    time.sleep(2)
    if platform == "emery":
        # Filtered BPM is a past-minute aggregate, not an immediate raw sample.
        time.sleep(65)
    shots = {}
    directory = output / platform / label
    directory.mkdir(parents=True, exist_ok=True)
    for index, (name, settings) in enumerate(configurations):
        if fresh_cases and index and name not in (
            "repeat-identical", "avenir-aa-repeat", "aa-recolour-repeat",
            "hide-connected-icon", "reconnected", "quick-view-dismissed"
        ):
            run(["install", bundle], platform)
            time.sleep(1)
        print("CAPTURE", platform, label, name, flush=True)
        settings = dict(settings)
        if platform in ("chalk", "gabbro"):
            # A large-rect sidebar cannot fit in the narrow round arc bands.
            settings["SettingWidget1ID"] = "EMPTY"
            settings["SettingWidget2ID"] = "EMPTY"
            settings["SettingWidget4ID"] = "EMPTY"
            settings["SettingWidget5ID"] = "EMPTY"
            settings["SettingBottomBarWidget1ID"] = "EMPTY"
            settings["SettingBottomBarWidget2ID"] = "EMPTY"
            if name.startswith("battery-"):
                settings["SettingWidget0ID"] = "BATTERY_METER"
            if name == "large-text":
                settings["SettingDateDisplay"] = 4
            if name == "sun-world-seconds":
                settings["SettingWidget1ID"] = "WORLD_TIME_1"
                settings["SettingWidget3ID"] = "NEXT_SUN_EVENT"
        if name == "sun-world-seconds":
            # Keep the remote clock fixed via its offset. Jumping the emulator
            # clock backwards can wedge the baseline firmware's health service.
            while time.time() % 60 > 50:
                time.sleep(0.2)
            local = time.localtime()
            offset = (matrix.PINNED_TIME.hour * 60 + matrix.PINNED_TIME.minute -
                      local.tm_hour * 60 - local.tm_min)
            settings["SettingAltClockOffset"] = settings["SettingLocalUtcOffset"] + offset
        matrix.send_config(platform, uuid, keys, settings)
        if "_connected" in settings:
            run(["emu-bt-connection", "--connected",
                 "yes" if settings["_connected"] else "no"], platform)
        if "_quick_view" in settings:
            run(["emu-set-timeline-quick-view", settings["_quick_view"]], platform)
        time.sleep(0.5)
        filename = directory / (name + ".png")
        run(["screenshot", "--no-open", "--no-correction", filename], platform)
        shots[name] = filename
    return shots


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", type=Path)
    parser.add_argument("--optimized", type=Path, default=ROOT / "build" / "TimeStylePebble.pbw")
    parser.add_argument("--platforms", default="emery,basalt,chalk,diorite,flint,gabbro")
    parser.add_argument("--only", help="comma-separated case names")
    parser.add_argument("--core", action="store_true", help="run the first 14 core cases")
    parser.add_argument("--fresh-cases", action="store_true",
                        help="relaunch before independent cases on constrained targets")
    parser.add_argument("--optimized-only", action="store_true",
                        help="render smoke tests without a baseline comparison")
    args = parser.parse_args()
    if not args.optimized_only and not args.baseline:
        parser.error("--baseline is required for pixel comparisons")
    output = ROOT / "build" / "tests" / "emulator"
    output.mkdir(parents=True, exist_ok=True)
    baseline = output / "baseline.pbw"
    optimized = output / "optimized.pbw"
    if not args.optimized_only:
        rendering_bundle(args.baseline, baseline)
    rendering_bundle(args.optimized, optimized)
    defaults = json.loads(matrix.CONFIGS_PATH.read_text())["defaults"]
    configurations = cases(defaults)
    if args.core:
        configurations = configurations[:14]
    if args.only:
        wanted = set(args.only.split(","))
        unknown = wanted - {name for name, _ in configurations}
        if unknown:
            raise SystemExit("Unknown cases: " + ", ".join(sorted(unknown)))
        configurations = [(name, settings) for name, settings in configurations if name in wanted]
    keys = json.loads(matrix.MESSAGE_KEYS_PATH.read_text())
    uuid = json.loads((ROOT / "package.json").read_text())["pebble"]["uuid"]
    failures = []
    for platform in args.platforms.split(","):
        if args.optimized_only:
            shots = capture(optimized, "optimized", platform, output,
                            configurations, keys, uuid, args.fresh_cases)
            for name, filename in shots.items():
                with Image.open(filename) as image:
                    if image.convert("RGB").getextrema() == ((0, 0),) * 3:
                        raise SystemExit(f"Blank render: {platform}/{name}")
                print("PASS", platform, name, "render smoke test", flush=True)
            continue
        before = capture(baseline, "baseline", platform, output, configurations,
                         keys, uuid, args.fresh_cases)
        after = capture(optimized, "optimized", platform, output, configurations,
                        keys, uuid, args.fresh_cases)
        for name, _ in configurations:
            with Image.open(before[name]) as old, Image.open(after[name]) as new:
                difference = ImageChops.difference(old.convert("RGB"), new.convert("RGB"))
                bounds = difference.getbbox()
                difference_path = output / platform / (name + "-diff.png")
                if bounds:
                    difference.save(difference_path)
                    failures.append(platform + "/" + name)
                    print("FAIL", platform, name, bounds, flush=True)
                else:
                    difference_path.unlink(missing_ok=True)
                    print("PASS", platform, name, "identical pixels", flush=True)
    if failures:
        raise SystemExit("Rendering changed: " + ", ".join(failures))
    count = len(configurations) * len(args.platforms.split(","))
    result = "render smoke tests (no baseline comparison)" if args.optimized_only else "pixel-exact comparisons"
    print(f"PASS {count} {result}")


if __name__ == "__main__":
    main()
