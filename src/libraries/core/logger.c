#include "core/logger.h"
#include "core/asserts.h"
#include "core/platform/platform.h"
#include "core/memory/vmemory.h"

#include <stdio.h>
#include <string.h>
#include <stdarg.h>

#define OUTPUT_LENGTH 32000

static void log_memory_failure(const memory_failure *failure){
  VERROR("Memory operation failed, requested %llu bytes on memory_tag %s. Error code: %llu", failure->requested, memory_tag_strings[failure->tag], failure->error_code);
}

b8 initialize_logging(){
  set_memory_failure_handler(log_memory_failure);
  return TRUE;
}

void shutdown_logging(){
  set_memory_failure_handler(NULL);
}

void log_output(log_level level, const char* message, ...){
  const char* level_strings[6] = {"[FATAL]: ", "[ERROR]: ", "[WARN]:  ", "[INFO]:  ", "[DEBUG]: ", "[TRACE]: "};

  b8 is_error = level < LOG_LEVEL_WARN;
  //32k char limit should be good enough for any error
  char fmt_message[OUTPUT_LENGTH];
  memset(fmt_message, 0, sizeof(fmt_message));

  //There's apparently some error with clang for this so we can't just use va_list. It's fine.
  __builtin_va_list arg_ptr;

  va_start(arg_ptr, message);
  // clang-tidy does not recognise va_start on a __builtin_va_list
  // NOLINTNEXTLINE(clang-analyzer-valist.Uninitialized)
  (void)vsnprintf(fmt_message, sizeof(fmt_message), message, arg_ptr);
  va_end(arg_ptr);

  // Room for the level prefix in front of the longest message
  char out_message[OUTPUT_LENGTH+16];
  (void)snprintf(out_message, sizeof(out_message), "%s%s", level_strings[level], fmt_message);

  if(is_error){
    platform_console_write_error(out_message, level);
  }else{
    platform_console_write(out_message, level);
  }
}

void report_assertion_failure(const char* expression, const char* message, const char* file, i32 line){
  log_output(LOG_LEVEL_FATAL, "Assertion Failure: %s, Message: %s, in file: %s, line: %d", expression, message, file, line);
}