# Repository Guidelines

## Project Structure

`retronomicon-opengl` is the OpenGL backend for the RetroNomicon C++17 engine. Public headers live in `include/retronomicon/<subsystem>/` and match the implementation files in `src/<subsystem>/`. The subsystems are `asset`, `audio`, `graphics` (window, textures and `renderer/`), `input` (GLFW raw input and keys) and `manager` (texture manager).

`src/CMakeLists.txt` builds the `retronomicon-opengl` library from the `graphics`, `manager`, `asset` and `input` subsystem targets and links the engine's `retronomicon` target. The OpenAL player and assets in `src/audio/` and `src/asset/` are not linked by the graphics target. `retronomicon-audio` owns the `retronomicon-audio-openal` target that compiles them.

`external/` holds glad, GLFW, GLM and OpenAL. Edit them only when updating a pinned library.

## Build

This library is built from a RetroNomicon workspace, not on its own. The parent build must define the `retronomicon` target and set `RETRO_DIR` to the engine checkout. Select it with `-DRETRONOMICON_GRAPHICS_BACKEND=OPENGL`. The `retronomicon-audio` README has build examples.

## Coding Style

Match the engine style: snake case file names such as `opengl_texture.cpp`, PascalCase types, lower camelCase functions and variables, 4-space indentation and explicit namespace scopes. Keep OpenGL, GLFW and OpenAL headers out of the engine's public headers. Graphics backends own windows, rendering, textures and raw input, not audio.

## Commits

Use short, lowercase, imperative commit subjects such as `fix opengl backend include paths`. Publish commits before updating a parent workspace's pointer to this repository.
