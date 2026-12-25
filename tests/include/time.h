#pragma once
#include <sys/types.h>

// The SDK declares its own struct tm; avoid glibc's conflicting definition.
struct tm;
time_t time(time_t *result);
