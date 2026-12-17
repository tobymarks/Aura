#include <initializer_list>
#include "../aura/recovery.h"
#include <cassert>
int main() {
  Recovery r;
  uint32_t now = UINT32_MAX - 15000;
  r.lastWifi = now;
  assert(!r.due(now));
  assert(!r.reconnectDue(now + 19999));
  assert(r.reconnectDue(now + 20000));
  assert(r.connection(true, now) && r.due(now));
  r.requested = false;
  for (unsigned delay : {30000U,60000U,120000U,240000U,240000U}) {
    r.complete(false, now);
    assert(!r.due(now + delay - 1));
    now += delay;
    assert(r.due(now));
  }
  for (int i = 0; i < 100000; ++i) {
    r.complete(true, now);
    assert(!r.due(now + 599999));
    now += 600000;
    assert(r.due(now));
  }
  r.complete(true, now);
  assert(r.connection(false, ++now));
  assert(!r.due(now));
  assert(r.connection(true, ++now) && r.due(now));
}
