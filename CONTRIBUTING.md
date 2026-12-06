# Contributing

Issues and pull requests are welcome.

## Build and test

```
cmake -S . -B build && cmake --build build
ctest --test-dir build --output-on-failure
```

Needs a C++20 compiler, CMake 3.22+, `clang-format` and `lizard` (`pip install lizard`); see the README.

## Rules

- Format with `clang-format -i --style=file <files>`; the `format` check fails otherwise.
- Functions stay within lizard's limits: complexity 15, 150 lines. `tests/complexity.baseline` is a ratchet: lower it when a
  function is split, never raise it.
- Every change comes with a test in `tests/McpTest.cpp`; a bug fix starts with a test that fails. Registry and protocol logic is
  tested through the registry's `ChannelCall` seam (fake apps), not a pipe.
- Comments say why, not what. Platform-neutral code stays portable; the channel is the only platform-specific part.
- The version is defined once, in `project()` in `CMakeLists.txt`. Note user-visible changes in `CHANGELOG.md`.
- Keep wording generic: no names of private applications or products.

By contributing you agree that your work is licensed under the MIT licence of this repository.
