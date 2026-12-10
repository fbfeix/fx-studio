#pragma once

#include <stddef.h>
#include <stdio.h>
#include <sys/types.h>

#define LOG_INFO 200
#define LOG_WARNING 300

void blog(int log_level, const char *format, ...);
