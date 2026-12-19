#pragma once

// Diagnostic only (-DCROSSPOINT_TOUCH_LOG): one line per touch release in
// /touchlog.txt, plus a line when the reader turns a page from it. Not for
// shipping: it writes to the SD card on every touch.
#ifdef CROSSPOINT_TOUCH_LOG
#include <HalClock.h>
#include <HalStorage.h>

#include <cstdio>
#include <cstring>

namespace TouchLog {
inline void append(const char* text) {
  char line[200];
  struct tm wall{};
  const int n = halClock.localTime(wall) ? snprintf(line, sizeof(line), "%02d:%02d:%02d %8lu %s\n", wall.tm_hour,
                                                     wall.tm_min, wall.tm_sec, millis(), text)
                                          : snprintf(line, sizeof(line), "--:--:-- %8lu %s\n", millis(), text);
  if (n <= 0) return;
  HalFile file = Storage.open("/touchlog.txt", O_WRONLY | O_CREAT | O_APPEND);
  if (!file || !file.isOpen()) return;
  file.write(reinterpret_cast<const uint8_t*>(line), strlen(line));
  file.close();
}
}  // namespace TouchLog
#endif
