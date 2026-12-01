#include "test_framework.h"

#include <stdio.h>
#include <string.h>

#if VPLATFORM_LINUX
#include <dirent.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#else
#include <direct.h>
#include <errno.h>
#include <process.h>
#include <stdlib.h>
#endif

// Seconds a single test case may run before it is killed and counted as a failure.
#define TEST_CASE_TIMEOUT_SECONDS 10

const char* g_test_suite = "";
b8 g_test_failures_only = FALSE;

typedef enum _test_result {
  TEST_PASS,
  TEST_FAIL,
  TEST_XFAIL,
  TEST_XPASS,
  TEST_SKIP,
} test_result;

typedef struct _test_record {
  const char* suite;
  const char* name;
  test_result result;
  u64 issue;
  const char* note;
} test_record;

#define MAX_TEST_RECORDS 1024
static test_record records[MAX_TEST_RECORDS];
static u64 record_count = 0;

static void record_result(const char* name, test_result result, u64 issue, const char* note) {
  if(record_count < MAX_TEST_RECORDS) {
    records[record_count++] = (test_record){g_test_suite, name, result, issue, note};
  }
}

static void run_in_process(void (*fn)(void), b8 check_leaks) {
  u64 before = get_memory_allocated();
  u64 tags_before[MEMORY_TAG_END_TAG];
  for(int i = 0; i < MEMORY_TAG_END_TAG; i++) {
    tags_before[i] = get_memory_allocated_by_tag(i);
  }
  fn();
  u64 after = get_memory_allocated();
  if(check_leaks) {
    CHECK(after == before, "test leaked memory tracked by vmemory");
    // A block freed under a different tag than it was allocated with leaves
    // the total balanced but shifts bytes between tags, so check each tag too.
    b8 tags_balanced = TRUE;
    for(int i = 0; i < MEMORY_TAG_END_TAG; i++) {
      u64 tag_after = get_memory_allocated_by_tag(i);
      if(tag_after != tags_before[i]) {
        VERROR("    %s: %lld bytes outstanding", memory_tag_strings[i], (long long)(tag_after - tags_before[i]));
        tags_balanced = FALSE;
      }
    }
    CHECK(tags_balanced == TRUE, "every memory tag returns to where it started");
  }
}

#if VPLATFORM_LINUX

/*
 * Runs the test in a forked child so a crash, sanitizer abort or hang only
 * fails this test. The child sends its check/failure counts back through a
 * pipe and leaves with _exit, which skips LeakSanitizer's exit-time scan: a
 * leak inside one test is reported by the vmemory check above instead, and
 * the parent still gets a full LeakSanitizer scan when it exits.
 */
static void run_forked(const char* name, void (*fn)(void), b8 check_leaks, FILE* capture) {
  int fds[2];
  if(pipe(fds) != 0) {
    VWARN("    pipe() failed, running %s in-process", name);
    run_in_process(fn, check_leaks);
    return;
  }
  (void)fflush(stdout);
  (void)fflush(stderr);
  pid_t pid = fork();
  if(pid < 0) {
    close(fds[0]);
    close(fds[1]);
    VWARN("    fork() failed, running %s in-process", name);
    run_in_process(fn, check_leaks);
    return;
  }
  if(pid == 0) {
    close(fds[0]);
    if(capture != NULL) {
      // The parent prints this output only if the test fails.
      dup2(fileno(capture), STDOUT_FILENO);
      dup2(fileno(capture), STDERR_FILENO);
    }
    // Crashing on a known bug is expected here; don't spend time writing core
    // dumps. A limit of 1 (not 0) also stops pipe handlers like systemd-coredump.
    struct rlimit no_core = {1, 1};
    setrlimit(RLIMIT_CORE, &no_core);
    alarm(TEST_CASE_TIMEOUT_SECONDS);
    g_test_failures = 0;
    g_test_checks = 0;
    run_in_process(fn, check_leaks);
    u64 counts[2] = {g_test_checks, g_test_failures};
    ssize_t written = write(fds[1], counts, sizeof(counts));
    (void)written;
    close(fds[1]);
    (void)fflush(stdout);
    (void)fflush(stderr);
    _exit(0);
  }

  close(fds[1]);
  u64 counts[2] = {0, 0};
  ssize_t got = 0;
  while(got < (ssize_t)sizeof(counts)) {
    ssize_t n = read(fds[0], ((u8*)counts) + got, sizeof(counts) - got);
    if(n <= 0) {
      break;
    }
    got += n;
  }
  close(fds[0]);
  int status = 0;
  waitpid(pid, &status, 0);

  b8 exited_cleanly = WIFEXITED(status) && WEXITSTATUS(status) == 0 && got == (ssize_t)sizeof(counts);
  if(exited_cleanly) {
    g_test_checks += counts[0];
    g_test_failures += counts[1];
    return;
  }
  g_test_checks++;
  g_test_failures++;
  char reason[256];
  if(WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM) {
    (void)snprintf(reason, sizeof(reason), "timed out after %d seconds (infinite loop?)", TEST_CASE_TIMEOUT_SECONDS);
  } else if(WIFSIGNALED(status)) {
    (void)snprintf(reason, sizeof(reason), "crashed with signal %d (%s)", WTERMSIG(status), strsignal(WTERMSIG(status)));
  } else {
    (void)snprintf(reason, sizeof(reason), "exited with status %d before finishing", WEXITSTATUS(status));
  }
  if(capture != NULL) {
    // Shown with the rest of the test's output, and only if it is shown.
    (void)fseek(capture, 0, SEEK_END);
    (void)fprintf(capture, "FAIL %s: %s\n", name, reason);
  } else {
    VERROR("FAIL %s: %s", name, reason);
  }
}

#endif

#if VPLATFORM_LINUX
// --failures captures each test's output in a temporary file. NULL otherwise.
static FILE* begin_capture(void) {
  if(!g_test_failures_only) {
    return NULL;
  }
  (void)fflush(stdout);
  (void)fflush(stderr);
  return tmpfile();
}

static void end_capture(FILE* capture, b8 show) {
  if(capture == NULL) {
    return;
  }
  if(show) {
    char buffer[4096];
    size_t n;
    (void)fseek(capture, 0, SEEK_SET);
    while((n = fread(buffer, 1, sizeof(buffer), capture)) > 0) {
      (void)fwrite(buffer, 1, n, stdout);
    }
    (void)fflush(stdout);
  }
  (void)fclose(capture);
}
#endif

// Runs fn and returns how many checks it failed.
static u64 run_isolated(const char* name, void (*fn)(void), b8 check_leaks, b8 known_bug) {
  u64 failures_before = g_test_failures;
#if VPLATFORM_LINUX
  FILE* capture = begin_capture();
  run_forked(name, fn, check_leaks, capture);
  u64 failed = g_test_failures - failures_before;
  // A known bug's failure is expected, so its output is shown only when it
  // unexpectedly passes (there is none then) or for ordinary failures.
  end_capture(capture, failed > 0 && !known_bug);
#else
  run_in_process(fn, check_leaks);
  u64 failed = g_test_failures - failures_before;
#endif
  return failed;
}

static void announce(const char* name) {
  if(!g_test_failures_only) {
    VINFO("  %s", name);
  }
}

void run_test_case(const char* name, void (*fn)(void), b8 check_leaks) {
  announce(name);
  u64 failed = run_isolated(name, fn, check_leaks, FALSE);
  if(failed > 0) {
    if(g_test_failures_only) {
      VERROR("FAIL %s / %s (output above)", g_test_suite, name);
    }
    record_result(name, TEST_FAIL, 0, NULL);
  } else {
    record_result(name, TEST_PASS, 0, NULL);
  }
}

void run_known_bug_case(const char* name, void (*fn)(void), u64 issue, u32 flags) {
#if !VPLATFORM_LINUX
  (void)fn;
  (void)flags;
  announce(name);
  record_result(name, TEST_SKIP, issue, "known-bug tests only run on Linux");
  return;
#else
#ifndef VELORA_TEST_SANITIZERS
  if(flags & KNOWN_BUG_SANITIZER_ONLY) {
    announce(name);
    record_result(name, TEST_SKIP, issue, "only a sanitizer build can see this bug");
    return;
  }
#endif
  if(!g_test_failures_only) {
    VINFO("  %s (known bug #%llu, expected to fail)", name, (unsigned long long)issue);
  }
  u64 failed = run_isolated(name, fn, (flags & KNOWN_BUG_IGNORE_LEAKS) == 0, TRUE);
  if(failed > 0) {
    // Expected: take its failures back out of the suite's count.
    g_test_failures -= failed;
    record_result(name, TEST_XFAIL, issue, NULL);
  } else {
    g_test_failures++;
    VERROR("XPASS %s / %s: known bug #%llu no longer fails. Switch the test to RUN_TEST and close #%llu.",
      g_test_suite, name, (unsigned long long)issue, (unsigned long long)issue);
    record_result(name, TEST_XPASS, issue, NULL);
  }
#endif
}

static const char* result_names[] = {"PASS", "FAIL", "XFAIL", "XPASS", "SKIP"};

static void print_records(test_result result) {
  for(u64 i = 0; i < record_count; i++) {
    test_record* r = &records[i];
    if(r->result != result) {
      continue;
    }
    if(r->issue == 0) {
      if(result == TEST_FAIL) {
        VERROR("  %-5s %s / %s", result_names[result], r->suite, r->name);
      } else {
        VINFO("  %-5s %s / %s", result_names[result], r->suite, r->name);
      }
    } else if(result == TEST_XPASS) {
      VERROR("  %-5s %s / %s (#%llu is fixed: use RUN_TEST, close the issue)", result_names[result], r->suite, r->name, (unsigned long long)r->issue);
    } else if(r->note != NULL) {
      VINFO("  %-5s %s / %s (#%llu, %s)", result_names[result], r->suite, r->name, (unsigned long long)r->issue, r->note);
    } else {
      VINFO("  %-5s %s / %s (#%llu)", result_names[result], r->suite, r->name, (unsigned long long)r->issue);
    }
  }
}

void print_test_summary(void) {
  u64 counts[5] = {0};
  for(u64 i = 0; i < record_count; i++) {
    counts[records[i].result]++;
  }
  VINFO("Summary: %llu passed, %llu failed, %llu known bugs still failing, %llu known bugs fixed, %llu skipped",
    (unsigned long long)counts[TEST_PASS], (unsigned long long)counts[TEST_FAIL],
    (unsigned long long)counts[TEST_XFAIL], (unsigned long long)counts[TEST_XPASS],
    (unsigned long long)counts[TEST_SKIP]);
  print_records(TEST_FAIL);
  print_records(TEST_XPASS);
  print_records(TEST_XFAIL);
  print_records(TEST_SKIP);
}

static char test_directory[1024];
static char start_directory[4096];

#if VPLATFORM_LINUX
b8 enter_test_directory(void) {
  const char* base = getenv("TMPDIR");
  if(base == NULL || base[0] == '\0') {
    base = "/tmp";
  }
  int length = snprintf(test_directory, sizeof(test_directory), "%s/velora_tests.XXXXXX", base);
  if(length < 0 || (size_t)length >= sizeof(test_directory)) {
    return FALSE;
  }
  return getcwd(start_directory, sizeof(start_directory)) != NULL && mkdtemp(test_directory) != NULL && chdir(test_directory) == 0;
}

void leave_test_directory(void) {
  // A test that crashed leaves its files behind
  DIR* directory = opendir(".");
  if(directory != NULL) {
    struct dirent* entry;
    while((entry = readdir(directory)) != NULL) {
      if(strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0) {
        unlink(entry->d_name);
      }
    }
    closedir(directory);
  }
  if(chdir(start_directory) != 0 || rmdir(test_directory) != 0) {
    VWARN("Could not delete the test directory %s", test_directory);
  }
}
#else
b8 enter_test_directory(void) {
  const char* base = getenv("TEMP");
  if(base == NULL || base[0] == '\0') {
    return FALSE;
  }
  int length = snprintf(test_directory, sizeof(test_directory), "%s\\velora_tests.%d", base, _getpid());
  if(length < 0 || (size_t)length >= sizeof(test_directory)) {
    return FALSE;
  }
  // A directory that already exists was left by a dead process with the same id
  if(_mkdir(test_directory) != 0 && errno != EEXIST) {
    return FALSE;
  }
  return _getcwd(start_directory, sizeof(start_directory)) != NULL && _chdir(test_directory) == 0;
}

void leave_test_directory(void) {
  if(_chdir(start_directory) != 0 || _rmdir(test_directory) != 0) {
    VWARN("Could not delete the test directory %s", test_directory);
  }
}
#endif

b8 write_test_file(const char* path, const void* data, u64 size) {
  FILE* file = fopen(path, "wb");
  if(file == NULL) {
    VERROR("    could not create test file %s", path);
    return FALSE;
  }
  u64 written = size == 0 ? 0 : fwrite(data, 1, size, file);
  (void)fclose(file);
  return written == size;
}

b8 write_test_text_file(const char* path, const char* text) {
  return write_test_file(path, text, strlen(text));
}

void remove_test_file(const char* path) {
  (void)remove(path);
}

static void put_be32(u8* out, u32 value) {
  out[0] = (u8)(value >> 24);
  out[1] = (u8)(value >> 16);
  out[2] = (u8)(value >> 8);
  out[3] = (u8)value;
}

// stb_image doesn't verify chunk CRCs, so they are left as 0.
static u64 put_png_chunk(u8* out, const char* type, const u8* data, u32 size) {
  put_be32(out, size);
  memcpy(out + 4, type, 4);
  if(size > 0) {
    memcpy(out + 8, data, size);
  }
  put_be32(out + 8 + size, 0);
  return 12 + (u64)size;
}

b8 write_test_png(const char* path, u32 width, u32 height, u32 chunk_size) {
  u64 raw_size = ((u64)width * 4 + 1) * height;
  if(raw_size >= 65536 || chunk_size == 0) {
    return FALSE;
  }
  // zlib header, one stored deflate block, adler32 (which stb_image ignores)
  static u8 zlib[65536 + 16];
  u8 header[7] = {0x78, 0x01, 1, (u8)raw_size, (u8)(raw_size >> 8), (u8)~raw_size, (u8)(~raw_size >> 8)};
  memcpy(zlib, header, sizeof(header));
  u64 size = sizeof(header);
  for(u64 i = 0, y = 0; y < height; y++) {
    zlib[size++] = 0; // no filter
    for(u64 x = 0; x < (u64)width * 4; x++, i++) {
      zlib[size++] = (u8)(i * 7);
    }
  }
  put_be32(zlib + size, 0);
  size += 4;

  u64 cap = size + (size / chunk_size + 1) * 12 + 64;
  u8* png = vallocate(cap, MEMORY_TAG_APPLICATION);
  if(png == NULL) {
    return FALSE;
  }
  const u8 signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
  memcpy(png, signature, sizeof(signature));
  u64 at = sizeof(signature);
  u8 ihdr[13] = {0, 0, 0, 0, 0, 0, 0, 0, 8, 6, 0, 0, 0}; // 8 bits per channel, RGBA
  put_be32(ihdr, width);
  put_be32(ihdr + 4, height);
  at += put_png_chunk(png + at, "IHDR", ihdr, sizeof(ihdr));
  for(u64 i = 0; i < size; i += chunk_size) {
    u32 n = size - i < chunk_size ? (u32)(size - i) : chunk_size;
    at += put_png_chunk(png + at, "IDAT", zlib + i, n);
  }
  at += put_png_chunk(png + at, "IEND", NULL, 0);
  b8 ok = write_test_file(path, png, at);
  vfree(png);
  return ok;
}

void check_every_allocation_failure(b8 (*op)(void)) {
  const u64 counts[2] = {1, U64_MAX};
  for(int mode = 0; mode < 2; mode++) {
    for(u64 n = 0;; n++) {
      u64 before = get_memory_allocated();
      vmemory_fail_allocations_from(n, counts[mode]);
      b8 ok = op();
      u64 injected = vmemory_failures_injected();
      vmemory_fail_allocations_from(0, 0);

      i64 leaked = (i64)(get_memory_allocated() - before);
      if((injected > 0) == (ok == TRUE) || leaked != 0) {
        VERROR("    failing allocation %llu%s: op returned %d, %lld bytes outstanding", n, mode == 0 ? "" : " and every later one", ok, leaked);
      }
      if(injected == 0) {
        CHECK(n > 0, "op makes at least one allocation");
        CHECK(ok == TRUE, "op succeeds when no allocation fails");
        CHECK(leaked == 0, "op frees everything when no allocation fails");
        break;
      }
      REQUIRE(ok == FALSE, "op reports that an allocation failed");
      REQUIRE(leaked == 0, "op frees everything when an allocation fails");
    }
  }
}
