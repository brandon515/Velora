# Coding standards

Read during review. Rules the compiler, clang-tidy, CodeQL or a meson test can check belong there instead.

## Failure paths

Each failure path leaves the object safe to free or to retry, and frees what the function allocated. Where no GPU is needed, the function has a `check_every_allocation_failure` test (`src/binaries/testing/test_framework.h`).
