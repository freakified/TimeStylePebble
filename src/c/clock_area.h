#pragma once
#include <pebble.h>

// "public" functions
void ClockArea_init(Window* window);
void ClockArea_deinit();
void ClockArea_redraw();
bool ClockArea_update_time(struct tm* time_info);
