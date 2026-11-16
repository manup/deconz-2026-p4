# Actor Model

Small footprint actor model with message passing.

Released under BSD license.

Work in progress, API is not stable yet.

## Dependencies

- [u_threads](https://git.sr.ht/~cryo/u_threads)
- [u_library](https://git.sr.ht/~cryo/u_library)

## Usage

1. Add the repository as CMake sub directory or via FetchContent.
2. Link the library via `target_link_libraries(${PROJECT_NAME} am_service)`.
