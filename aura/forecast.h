#pragma once
#include <ArduinoJson.h>
#include <cstdio>
#include <cstring>
#include <cmath>

inline bool validTime(const char *s, bool hourly) {
  if (!s || strlen(s) != (hourly ? 16 : 10)) return false;
  int y, m, d, h, min;
  if (sscanf(s, "%4d-%2d-%2d", &y, &m, &d) != 3 ||
      m < 1 || m > 12 || d < 1 || d > 31) return false;
  return !hourly || (sscanf(s + 10, "T%2d:%2d", &h, &min) == 2 &&
                     h >= 0 && h < 24 && min >= 0 && min < 60);
}

inline bool validForecast(const JsonDocument &doc) {
  auto now = doc["current"];
  auto day = doc["daily"];
  auto hour = doc["hourly"];
  if (!validTime(now["time"], true) || !doc["utc_offset_seconds"].is<int>() ||
      !now["temperature_2m"].is<float>() || !now["apparent_temperature"].is<float>() ||
      !now["weather_code"].is<int>() || !now["is_day"].is<int>()) return false;
  for (int i = 0; i < 7; ++i) {
    if (!validTime(day["time"][i], false) || !validTime(hour["time"][i], true) ||
        !day["temperature_2m_min"][i].is<float>() ||
        !day["temperature_2m_max"][i].is<float>() ||
        !day["weather_code"][i].is<int>() || !hour["weather_code"][i].is<int>() ||
        !hour["temperature_2m"][i].is<float>() || !hour["is_day"][i].is<int>())
      return false;
  }
  return true;
}
