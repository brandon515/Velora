# vmemory never depends on the logger

`vmemory.c` includes `core/platform/platform.h` and nothing above it. It never logs. When an allocation fails, `vallocate` or `vreallocate` returns `NULL` and calls the failure handler, if one is set, with the size, tag and error code (`memory_failure` in `vmemory.h`). `initialize_logging` installs a handler that logs the failure and `shutdown_logging` removes it. So the dependency runs one way: logger to vmemory to platform.

We chose this so the logger, and anything else that starts before it, can allocate through the same functions as everyone else. vmemory used to call `VERROR`, which made `vallocate` unusable from the logger and led to a second set of functions (`vallocate_raw`, `vfree_raw`) with a rule about when each one was safe.

Each block carries a header with its size and tag, so `vfree` and `vreallocate` take neither. The header's size is a multiple of 16, checked by a `STATIC_ASSERT`, so that blocks keep the 16-byte alignment `malloc` gives them.

## Considered Options

- **Separate raw functions that return an error code and never log.** Rejected: two allocation paths, and every caller has to know whether the logger is running yet.
- **An error code returned from `vallocate`.** Rejected: callers do the same thing for every code. The code goes to the handler instead, so a custom allocator can add reasons without changing any call site.
- **Aborting when an allocation fails.** Rejected: vgltf takes sizes from untrusted files, and a bad file shouldn't stop the game.

## Consequences

- Don't log from `vmemory.c`. Report through `report_failure`.
- Callers check for `NULL`, clean up what they hold, and return their own failure. They don't need to log that memory ran out. `check_every_allocation_failure` in the test framework checks a caller by failing each of its allocations in turn. The renderer's checks can't be tested that way because they need a GPU.
- A failure is different from an absent value. Code that loads something optional has to tell the two apart (see the `load_optional_*` functions in `vgltf.c`).
- A handler may allocate. If that fails too, a per-thread guard keeps the handler from being called again.
- `initialize_memory` clears the handler, so it runs before `initialize_logging`.
- ADR 0002's list of core modules that include each other no longer includes memory calling the logger. Its decision stands: the other cycles remain, because the platform sources use the logger, events and vmemory, and vmemory and the logger call the platform.
