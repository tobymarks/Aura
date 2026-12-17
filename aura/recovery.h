#pragma once
#include <stdint.h>

struct Recovery {
  bool online = false;
  bool requested = true;
  uint32_t lastAttempt = 0, retryAfter = 0, lastWifi = 0;
  unsigned failures = 0, reconnects = 0;

  bool connection(bool connected, uint32_t now) {
    if (online == connected) return false;
    online = connected;
    lastWifi = now;
    reconnects = 0;
    requested = true;
    return true;
  }
  bool reconnectDue(uint32_t now) {
    if (online || now - lastWifi < 20000U) return false;
    lastWifi = now;
    ++reconnects;
    return true;
  }
  bool due(uint32_t now) const {
    return online && (requested || now - lastAttempt >= retryAfter);
  }
  void complete(bool success, uint32_t now) {
    lastAttempt = now;
    if (success) {
      failures = 0;
      retryAfter = 600000;
    } else {
      if (failures < 4) ++failures;
      retryAfter = 30000U << (failures - 1);
    }
  }
};
