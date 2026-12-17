#include "../aura/forecast.h"
#include <cassert>
#include <iostream>

// Feed a full seven-day, seven-hour Open-Meteo response on stdin.
int main() {
  JsonDocument doc;
  assert(!deserializeJson(doc, std::cin));
  assert(validForecast(doc));
  const time_t reference = 1797496200; // 2026-12-17 08:30 UTC
  assert(recentForecast(doc, reference));
  assert(recentForecast(doc, reference + 44 * 60));
  assert(!recentForecast(doc, reference + 46 * 60));
  assert(!recentForecast(doc, reference - 6 * 60));
  assert(!validTime("2026-12-1xT08:30", true));
  doc["current"]["temperature_2m"] = 0;
  assert(validForecast(doc));
  doc["current"]["temperature_2m"] = nullptr;
  assert(!validForecast(doc));
  doc["current"]["temperature_2m"] = -0.3;
  assert(validForecast(doc));
  doc["hourly"]["precipitation_probability"][0] = nullptr;
  assert(validForecast(doc));
  doc["daily"]["time"][3] = "2026-13-17";
  assert(!validForecast(doc));
  doc["daily"]["time"][3] = "2026-12-17";
  assert(validForecast(doc));
  doc["hourly"]["temperature_2m"].remove(6);
  assert(!validForecast(doc));
}
