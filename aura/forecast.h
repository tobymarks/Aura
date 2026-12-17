#pragma once
#include <ArduinoJson.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <ctime>

inline bool validTime(const char *s, bool hourly) {
  if (!s || strlen(s) != (hourly ? 16 : 10)) return false;
  for (size_t i = 0; s[i]; ++i) {
    const char separator = i == 4 || i == 7 ? '-' : i == 10 ? 'T' : i == 13 ? ':' : 0;
    if (separator ? s[i] != separator : (s[i] < '0' || s[i] > '9')) return false;
  }
  int y, m, d, h, min;
  if (sscanf(s, "%4d-%2d-%2d", &y, &m, &d) != 3 ||
      m < 1 || m > 12 || d < 1 || d > 31) return false;
  return !hourly || (sscanf(s + 10, "T%2d:%2d", &h, &min) == 2 &&
                     h >= 0 && h < 24 && min >= 0 && min < 60);
}

// Open-Meteo returns local ISO timestamps without an explicit UTC offset.
inline bool recentForecast(const JsonDocument &doc, time_t utc) {
  const int offset = doc["utc_offset_seconds"];
  if (offset < -43200 || offset > 50400) return false;
  const char *stamp = doc["current"]["time"];
  if (!validTime(stamp, true)) return false;
  char lower[18], upper[18];
  struct tm local;
  time_t t = utc + offset - 45 * 60;
  gmtime_r(&t, &local);
  strftime(lower, sizeof(lower), "%Y-%m-%dT%H:%M", &local);
  t += 50 * 60;
  gmtime_r(&t, &local);
  strftime(upper, sizeof(upper), "%Y-%m-%dT%H:%M", &local);
  return strcmp(stamp, lower) >= 0 && strcmp(stamp, upper) <= 0;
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
