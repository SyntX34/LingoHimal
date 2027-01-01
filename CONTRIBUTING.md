# Contributing to LingoHimal

Thank you for contributing to LingoHimal.

## Development Setup

1. Install CMake 3.20+, Ninja, and a C++20 compiler.
2. Configure and build:
   ```bash
   cmake --preset dev
   cmake --build --preset dev
   ctest --preset dev --output-on-failure
   ```

## Coding Standards

* Follow C++20 with RAII and explicit ownership semantics.
* Avoid raw owning pointers and C style string functions.
* Use block comments (`/* ... */`) for code comments and avoid dashed divider banners.
* Keep changes minimal, focused, and well tested.
* Do not add hardcoded translation dictionaries or placeholder outputs pretending to work.

## Pull Requests

* Ensure the project compiles cleanly with warnings enabled.
* Run `ctest --preset dev --output-on-failure` before opening a pull request.
* Write clear commit messages describing what changed and why.
