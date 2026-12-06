// Unused in the public version due to copyright
#pragma once
#include <stdint.h>

#ifndef GCODE_TYPES_DEFINED
#define GCODE_TYPES_DEFINED
enum { GC_G0 = 0, GC_G1 = 1, GC_M5 = 2, GC_M3 = 3 };
struct GcodeCmd {
  uint8_t op;
  int16_t x;
  int16_t y;
};
#endif

// One pen up, so the FLAG button draws nothing
static const int FLAG_GCODE_COUNT = 1;
static const GcodeCmd FLAG_GCODE[FLAG_GCODE_COUNT] = {
{2,0,0},
};
