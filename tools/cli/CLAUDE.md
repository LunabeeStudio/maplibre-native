# tools/cli

`./dev`, the dev CLI of the `cumbly` branch: build and publish the Android AAR, build and run the GLFW app on macOS.
It is built on [devkit](https://github.com/LunabeeStudio/lb-cli/tree/main/devkit), the base of every Lunabee `./dev`.
`./mln` is its old name, kept as a symlink.

devkit is in a private repository. Without access to it, use the raw commands: `platform/android/gradlew`,
`platform/android/scripts/publish-cumbly.sh`, `cmake --preset macos-vulkan` and `scripts/vulkan-doctor.sh`.

## Running it

- `./dev` at the repo root is a committed symlink to `tools/cli/dev`, devkit's bash launcher. No install step: `uv`
  (`brew install uv`) builds `tools/cli/.venv` from `uv.lock` on first use. Every checkout runs its own code.
- Bare `./dev` in a terminal opens the dashboard; `DEV_NO_TUI=1`, or no TTY, prints the help.
- Build output is filtered to errors and the verdict. The full log is in `tools/cli/.run/output/`; `-v` streams it raw.
- `uv run --project tools/cli pytest`, `uv run --project tools/cli ruff check`,
  `uv run --project tools/cli ruff format --check`.

```bash
./dev android build [--flavor vulkan|opengl] [--abis arm64-v8a] [--release]   # prints the AAR path
./dev android publish local|artifactory [--flavor …] [--abis …] [-y]           # prints the version to pin
./dev android version                                                         # the version a local publish gets
./dev macos build [--backend vulkan|metal]                                    # prints the mbgl-glfw path
./dev macos run [--backend …] [--driver kosmickrisp|moltenvk] [--style URL] [--no-build] [-- app args]
./dev macos run --track [--replay]                                           # Vulkan: TrackLayer demo and its curtain
./dev macos stop [--backend …]                                                # the app the dashboard started
./dev build android|macos                                                     # both above, on Vulkan and debug
./dev logs vulkan|metal [--tail N] [--grep TEXT]                              # the app the dashboard started
./dev stop                                                                    # every app the dashboard started
./dev doctor [--fix]                                                          # scripts/vulkan-doctor.sh
```

Dashboard keys: `B` build, `r` run (macOS, detached, log followed), `s` stop, `l` logs, `u` publish to Maven Local,
`P` publish to Artifactory (asks first), `D` doctor, `q` quit. One row per Android flavor, per Vulkan driver, and Metal.

## Boundaries

- It orchestrates processes only. `platform/android/scripts/publish-cumbly.sh` stays the source of truth for the
  published version, the credentials and the Artifactory checks; the CLI runs it and reads the `maplibre = "…"` line
  it prints, and gets the next version from its `--print-version`. CI never runs this CLI.
- Any change that moves how something builds or runs (a renamed Gradle task, a new flavor, a CMake preset, a new Vulkan
  driver) updates this directory in the same change.

## Layout and rules

- devkit owns the output, the child processes, the logs and the dashboard. This directory keeps what only this
  repository needs: `android/`, `macos/`, `doctor/`, the flat verbs in `commands.py`, and the rows and keys in `tui/`.
- `<package>/core.py` pure (no subprocess, file write, env read); `system.py` the I/O; `commands.py` Typer only.
  Tests cover `core` and `tui/model.py`.
- Errors are `DevError(message)`, written for the user; commands run through `output.guarded`, which prints
  `dev: <line>` on stderr and exits 1.
- Progress goes to stderr through `on_line`; data an agent parses (a path, a version) goes to stdout, bare.
- An outward step (Artifactory) asks first: `--yes` in the CLI, a Confirm modal in the dashboard; no terminal refuses.
- Vulkan on macOS: `macos.core.run_env` gives the app the LunarG SDK's loader (`$VULKAN_SDK`, else the newest
  `~/VulkanSDK/<version>/macOS`) with exactly one driver in `VK_DRIVER_FILES`, KosmicKrisp by default. Detached runs
  keep their pid, label and log under `tools/cli/.run/`.
