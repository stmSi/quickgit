#pragma once
#include <stdbool.h>
#include <stddef.h>
bool run_gh(char *args[], char *out, size_t cap);
bool login_launch(const char *script);
#ifndef __APPLE__
void platform_read(const char *name, char *out, int cap);
void platform_write(const char *name, const char *value);
bool platform_dark(void);
#endif
