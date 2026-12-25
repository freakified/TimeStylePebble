#include <pebble.h>
#include "util.h"

typedef struct {
  GDrawCommandImage *image;
  GColor fill;
  GColor stroke;
  bool icon;
} IconPaletteCache;

static IconPaletteCache iconPalettes[16];
static unsigned nextIconPalette;

void gdraw_command_image_forget_palette(GDrawCommandImage *img) {
  for (unsigned i = 0; i < ARRAY_LENGTH(iconPalettes); ++i) {
    if (iconPalettes[i].image == img) {
      iconPalettes[i].image = NULL;
    }
  }
}

static bool palette_changed(GDrawCommandImage *img, GColor fill,
                            GColor stroke, bool icon) {
  IconPaletteCache *entry = NULL;
  for (unsigned i = 0; i < ARRAY_LENGTH(iconPalettes); ++i) {
    if (iconPalettes[i].image == img) {
      entry = &iconPalettes[i];
      if (gcolor_equal(entry->fill, fill) &&
          gcolor_equal(entry->stroke, stroke) && entry->icon == icon) {
        return false;
      }
      break;
    }
  }
  if (!entry) {
    entry = &iconPalettes[nextIconPalette++ % ARRAY_LENGTH(iconPalettes)];
  }
  *entry = (IconPaletteCache){img, fill, stroke, icon};
  return true;
}

static bool recolor_iterator_cb(GDrawCommand *command, uint32_t index, void *context) {
  GColor *colors = (GColor *)context;

  gdraw_command_set_fill_color(command, colors[0]);
  gdraw_command_set_stroke_color(command, colors[1]);

  return true;
}

// a command with no stroke is ink drawn as a fill (the distance icon's
// dashes), so it takes the stroke color; everything else as above
static bool recolor_icon_iterator_cb(GDrawCommand *command, uint32_t index, void *context) {
  GColor *colors = (GColor *)context;

  if (gdraw_command_get_stroke_width(command) == 0) {
    gdraw_command_set_fill_color(command, colors[1]);
    return true;
  }

  return recolor_iterator_cb(command, index, context);
}

void gdraw_command_image_recolor_icon(GDrawCommandImage *img, GColor fill_color, GColor stroke_color) {
  if (!palette_changed(img, fill_color, stroke_color, true)) {
    return;
  }
  GColor colors[2];
  colors[0] = fill_color;
  colors[1] = stroke_color;

  gdraw_command_list_iterate(gdraw_command_image_get_command_list(img),
                             recolor_icon_iterator_cb, &colors);
}

void gdraw_command_image_recolor(GDrawCommandImage *img, GColor fill_color, GColor stroke_color) {
  if (!palette_changed(img, fill_color, stroke_color, false)) {
    return;
  }
  GColor colors[2];
  colors[0] = fill_color;
  colors[1] = stroke_color;

  gdraw_command_list_iterate(gdraw_command_image_get_command_list(img),
                             recolor_iterator_cb, &colors);
}

int time_get_beats(const struct tm *tm) {
  // get utc time
  time_t utc_time = mktime((struct tm *)tm);

  // convert to "biel mean time" (BMT) by adding an hour
  time_t bmt_time = utc_time + 3600;

  // use gmtime to get the BMT components
  struct tm *bmt_tm = gmtime(&bmt_time);

  // how many seconds have passed since midnight?
  int seconds_since_midnight = bmt_tm->tm_hour * 3600 + bmt_tm->tm_min * 60 + bmt_tm->tm_sec;
  int beats = (seconds_since_midnight * 1000 + 43200) / 86400;

  return beats % 1000;
}

#ifdef PBL_HEALTH
bool is_health_metric_accessible(HealthMetric metric) {
  time_t end = time(NULL);

  // heart rate is an instantaneous metric: the accessibility check only
  // supports a zero-length time range ending now (a day-long range always
  // reports unavailable, which left the widget stuck on "...")
  time_t start =
      (metric == HealthMetricHeartRateBPM) ? end : time_start_of_today();

  HealthServiceAccessibilityMask mask =
      health_service_metric_accessible(metric, start, end);

  return mask & HealthServiceAccessibilityMaskAvailable;
}

#endif
