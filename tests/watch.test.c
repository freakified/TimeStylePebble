#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../build/src/message_keys.auto.c"
#include "../src/c/sidebar_widgets.c"
#include "../src/c/util.c"
#include "../src/c/weather.c"
#include "../src/c/messaging.c"
#include "../src/c/fctx/fctx.c"
#include "../src/c/clock_area.c"

Settings settings;
DynamicSettings dynamicSettings;
LanguageStrings Language_strings;

static int healthReads;
static int healthChecks;
static int bpm = 72;
static bool healthAvailable = true;
static int flashWrites;
static int redraws;
static int iconLoads;
static int iconDestroys;
static int recolors;
static int colorChecks;
static int warnings;
static int bitmapToken;
static int iconToken;
static uint8_t pixels[32];
static Tuple *receivedTuple;
static size_t freeHeap = 65536;

bool gcolor_equal(GColor a, GColor b) {
  ++colorChecks;
  return a.argb == b.argb || (!a.a && !b.a);
}

bool clock_is_24h_style(void) { return true; }

FFont *ffont_create_from_resource(uint32_t resource) {
  assert(!hours_cache.data && !minutes_cache.data);
  return calloc(1, sizeof(FFont));
}

void ffont_destroy(FFont *font) { free(font); }

bool is_test_metric(HealthMetric metric) {
  return metric == HealthMetricHeartRateBPM;
}

HealthServiceAccessibilityMask health_service_metric_accessible(
    HealthMetric metric, time_t start, time_t end) {
  assert(is_test_metric(metric));
  ++healthChecks;
  return healthAvailable ? HealthServiceAccessibilityMaskAvailable :
                           HealthServiceAccessibilityMaskNotAvailable;
}

HealthValue health_service_peek_current_value(HealthMetric metric) {
  assert(is_test_metric(metric));
  ++healthReads;
  return bpm;
}

void app_log(uint8_t level, const char *file, int line, const char *format, ...) {
  if (level <= APP_LOG_LEVEL_WARNING) ++warnings;
}

int persist_write_data(uint32_t key, const void *data, size_t size) {
  ++flashWrites;
  return size;
}

void Settings_saveToStorage(void) {
  assert(!"weather must not save settings");
}

void gdraw_command_image_destroy(GDrawCommandImage *image) {
  if (image) ++iconDestroys;
}

GDrawCommandImage *gdraw_command_image_create_with_resource(uint32_t resource) {
  ++iconLoads;
  return (GDrawCommandImage *)&iconToken;
}

GDrawCommandList *gdraw_command_image_get_command_list(GDrawCommandImage *image) {
  return (GDrawCommandList *)image;
}

void gdraw_command_list_iterate(GDrawCommandList *list,
    GDrawCommandListIteratorCb callback, void *context) {
  ++recolors;
}

void gdraw_command_set_fill_color(GDrawCommand *command, GColor color) {}
void gdraw_command_set_stroke_color(GDrawCommand *command, GColor color) {}
uint8_t gdraw_command_get_stroke_width(GDrawCommand *command) { return 1; }

AppMessageResult app_message_outbox_begin(DictionaryIterator **iterator) {
  return APP_MSG_BUSY;
}

AppMessageResult app_message_outbox_send(void) { return APP_MSG_OK; }
DictionaryResult dict_write_uint8(DictionaryIterator *iter, uint32_t key, uint8_t value) {
  return DICT_OK;
}
DictionaryResult dict_write_uint32(DictionaryIterator *iter, uint32_t key, uint32_t value) {
  return DICT_OK;
}
DictionaryResult dict_write_int32(DictionaryIterator *iter, uint32_t key, int32_t value) {
  return DICT_OK;
}
DictionaryResult dict_write_cstring(DictionaryIterator *iter, uint32_t key, const char *value) {
  return DICT_OK;
}
Tuple *dict_find(const DictionaryIterator *iterator, uint32_t key) {
  return receivedTuple && receivedTuple->key == key ? receivedTuple : NULL;
}
Tuple *dict_read_first(DictionaryIterator *iterator) { return receivedTuple; }
Tuple *dict_read_next(DictionaryIterator *iterator) { return NULL; }

size_t heap_bytes_free(void) { return freeHeap; }
GBitmap *graphics_capture_frame_buffer(GContext *ctx) { return (GBitmap *)&bitmapToken; }
bool graphics_release_frame_buffer(GContext *ctx, GBitmap *bitmap) { return true; }
GBitmapDataRowInfo gbitmap_get_data_row_info(const GBitmap *bitmap, uint16_t y) {
  return (GBitmapDataRowInfo){.data = pixels + y * 8, .min_x = 1, .max_x = 6};
}

static void redrawn(void) { ++redraws; }

static void deliver(uint32_t key, int32_t value) {
  receivedTuple->key = key;
  receivedTuple->type = TUPLE_INT;
  receivedTuple->length = 4;
  receivedTuple->value->int32 = value;
  inbox_received_callback(NULL, NULL);
}

int main(void) {
  currentMinuteOfDay = 100;
  assert(SidebarWidgets_refreshHeartRate());
  assert(healthReads == 1 && healthChecks == 1);
  SidebarContent content = HeartRate_getContent();
  assert(!content.isLoading && strcmp(content.primary.full, "72") == 0);
  HeartRate_getContent();
  assert(healthReads == 1 && healthChecks == 1);
  assert(!SidebarWidgets_refreshHeartRate());
  bpm = 80;
  assert(SidebarWidgets_refreshHeartRate());
  healthAvailable = false;
  assert(SidebarWidgets_refreshHeartRate());
  assert(HeartRate_getContent().isLoading);
  int previousReads = healthReads;
  assert(!SidebarWidgets_refreshHeartRate());
  assert(healthReads == previousReads);
  puts("PASS heart-rate caching, changed values and availability transitions");

  GDrawCommandImage *image = (GDrawCommandImage *)&iconToken;
  gdraw_command_image_recolor_icon(image, GColorWhite, GColorBlack);
  gdraw_command_image_recolor_icon(image, GColorWhite, GColorBlack);
  assert(recolors == 1);
  gdraw_command_image_recolor_icon(image, GColorBlack, GColorWhite);
  assert(recolors == 2);
  gdraw_command_image_recolor_icon(image, GColorWhite, GColorBlack);
  assert(recolors == 3);
  gdraw_command_image_forget_palette(image);
  gdraw_command_image_recolor_icon(image, GColorWhite, GColorBlack);
  assert(recolors == 4);
  puts("PASS icon palette cache, alternating regions and resource replacement");

  receivedTuple = calloc(1, sizeof(Tuple) + sizeof(int32_t));
  message_processed_callback = redrawn;
  Weather_weatherInfo.currentUVIndex = 6;
  deliver(MESSAGE_KEY_WeatherUVIndex, 6);
  assert(flashWrites == 0 && redraws == 0);
  deliver(MESSAGE_KEY_WeatherUVIndex, 7);
  assert(flashWrites == 1 && redraws == 1);
  deliver(MESSAGE_KEY_WeatherUVIndex, 7);
  assert(flashWrites == 1 && redraws == 1);
  Weather_weatherInfo.forecastCondition = CLEAR_DAY;
  Weather_forecastWeatherIcon = image;
  deliver(MESSAGE_KEY_WeatherForecastCondition, CLEAR_DAY);
  assert(iconLoads == 0 && iconDestroys == 0);
  deliver(MESSAGE_KEY_WeatherForecastCondition, LIGHT_RAIN);
  assert(iconLoads == 1 && iconDestroys == 1);
  assert(flashWrites == 2 && redraws == 2);
  Weather_forecastWeatherIcon = NULL;
  deliver(MESSAGE_KEY_WeatherForecastCondition, LIGHT_RAIN);
  assert(iconLoads == 2 && Weather_forecastWeatherIcon);
  assert(flashWrites == 3 && redraws == 3);
  free(receivedTuple);
  puts("PASS unchanged weather skips flash, redraws and icon replacement");

  FFillCache cache = {0};
  FContext fctx = {.fill_cache = &cache};
  prepare_fill_cache(&fctx, GRect(0, 1, 8, 1), PBL_IF_COLOR_ELSE(true, false));
  cache_fill_pixel(&cache, 0, 1, 8);
  cache_fill_pixel(&cache, 2, 1, 4);
  cache_fill_pixel(&cache, 3, 1, 8);
  cache_fill_pixel(&cache, 7, 1, 8);
  memset(pixels, PBL_IF_COLOR_ELSE(GColorBlack.argb, 0), sizeof(pixels));
  colorChecks = 0;
  assert(fctx_draw_cached_fill(NULL, &cache, GColorWhite));
#ifdef PBL_COLOR
  assert(pixels[8] == GColorBlack.argb && pixels[15] == GColorBlack.argb);
  assert(pixels[10] == GColorLightGray.argb && pixels[11] == GColorWhite.argb);
  assert(pixels[9] == GColorBlack.argb);
#else
  assert(pixels[8] == ((1 << 2) | (1 << 3)));
  assert(colorChecks == 2);
#endif
  fctx_clear_fill_cache(&cache);
  assert(!cache.data && !cache.attempted);
  prepare_fill_cache(&fctx, GRect(1, 0, 6, 1), false);
  cache_fill_pixel(&cache, 2, 0, 8);
  memset(pixels, GColorWhite.argb, sizeof(pixels));
  assert(fctx_draw_cached_fill(NULL, &cache, GColorBlack));
#ifdef PBL_COLOR
  assert(pixels[2] == GColorBlack.argb && pixels[3] == GColorWhite.argb);
#else
  assert(pixels[0] == (uint8_t)~(1 << 2));
#endif
  fctx_clear_fill_cache(&cache);
#ifndef PBL_COLOR
  prepare_fill_cache(&fctx, GRect(1, 1, 6, 2), false);
  for (int y = 1; y <= 2; ++y) {
    cache_fill_pixel(&cache, 2, y, 8);
    cache_fill_pixel(&cache, 3, y, 8);
  }
  memset(pixels, 0, sizeof(pixels));
  colorChecks = 0;
  assert(fctx_draw_cached_fill(NULL, &cache, GColorDarkGray));
  assert(pixels[8] == (1 << 2) && pixels[16] == (1 << 3));
  assert(colorChecks == 2);
  fctx_clear_fill_cache(&cache);
#endif
  assert(warnings == 0);
  puts("PASS packed fill cache, alpha blending, clipping and transparent pixels");
  freeHeap = 4096;
  prepare_fill_cache(&fctx, GRect(1, 0, 6, 1), false);
  assert(!cache.data && cache.attempted && warnings == 1);
  prepare_fill_cache(&fctx, GRect(1, 0, 6, 1), false);
  assert(warnings == 1);
  fctx_clear_fill_cache(&cache);
  puts("PASS low-memory cache fallback is reported and not retried every redraw");

  struct tm clockTime = {.tm_hour = 10, .tm_min = 32};
  assert(ClockArea_update_time(&clockTime));
  hours_cache.data = calloc(1, 1);
  minutes_cache.data = calloc(1, 1);
  uint8_t *savedHours = hours_cache.data;
  assert(!ClockArea_update_time(&clockTime));
  assert(hours_cache.data == savedHours && minutes_cache.data);
  clockTime.tm_min = 33;
  assert(ClockArea_update_time(&clockTime));
  assert(hours_cache.data == savedHours && !minutes_cache.data);
  clockTime.tm_hour = 11;
  assert(ClockArea_update_time(&clockTime));
  assert(!hours_cache.data);
  puts("PASS clock cache invalidates only the time row that changes");

  geometry_valid = true;
  geometry_face = FACE_AVENIR;
  settings.clockFontId = FONT_SETTING_LECO;
  hours_cache.data = calloc(1, 1);
  minutes_cache.data = calloc(1, 1);
  update_fonts();
  assert(!geometry_valid && hours_font && hours_font == minutes_font);
  geometry_valid = true;
  geometry_face = FACE_LECO;
  hours_cache.data = calloc(1, 1);
  minutes_cache.data = calloc(1, 1);
  settings.minutesBold = true;
  update_fonts();
  assert(!geometry_valid && hours_font && minutes_font &&
         hours_font != minutes_font);
  for (int f = 0; f < FACE_COUNT; ++f) {
    set_face_loaded(f, false, false);
    set_face_loaded(f, true, false);
  }
  puts("PASS font and weight switches release fill caches before allocating");
  return 0;
}
