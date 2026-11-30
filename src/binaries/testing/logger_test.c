#include "logger_test.h"
#include "test_framework.h"
#include "core/logger.h"

static void test_short_messages(void) {
  // Only checks these return; the output goes to the test log.
  VINFO("    logger test: %s %d %llu %f", "string", -3, 42ULL, 1.5);
  VWARN("    logger test warning");
  VERROR("    logger test error (expected, not a failure)");
  CHECK(TRUE, "logging short messages returns");
}

// Issue #44: a message near the 32000 character limit left no room for the level
// prefix, so writing both overflowed the stack. Only ASan can see it.
static void test_message_at_buffer_limit(void) {
  // vsnprintf keeps 31999 characters, and the 9-character level prefix
  // pushes the second sprintf past 32000.
  enum { LEN = 31999 };
  char* message = vallocate(LEN + 1, MEMORY_TAG_APPLICATION);
  vset_memory(message, 'x', LEN);
  message[LEN] = 0;
  VINFO("%s", message);
  vfree(message);
  CHECK(TRUE, "logging a message near the 32000 character limit returns without overflowing");
}

void logger_test(void) {
  RUN_TEST(test_short_messages);
  RUN_TEST(test_message_at_buffer_limit);
}
