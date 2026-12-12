# QuickGit builds

[Actions](https://github.com/stmSi/quickgit/actions/workflows/build.yml) builds all four packages on pushes to main, pull requests and manual runs. Download the artifact for your platform and extract it.

## Desktop

Install [GitHub CLI](https://cli.github.com/) and run `gh auth login` for each account. Select your avatar to switch accounts or themes. Use Cmd on macOS and Ctrl on Linux and Windows with K to find repositories, N to create a PR, and Shift+C to copy a line link.

Run `make test` and `./scripts/package.sh` to build from source. The Makefile fetches a pinned raylib. Use `QUICKGIT_HEADLESS=1 make test` for core tests without a display.

- macOS ARM64 requires Xcode command line tools and Homebrew json-c. The app is ad hoc signed.
- Linux x64 uses X11, OpenGL, libcurl and json-c. On Ubuntu 24.04 install `libcurl4 libjson-c5 gh` for runtime. See the workflow for development packages.
- Windows x64 uses MSYS2 UCRT64 and the packages listed in the workflow. Keep the DLLs and assets beside QuickGit.exe.

## Android

Install the APK on an ARM64 device running Android 8 or newer. Enter a username for a public profile, or add a matching GitHub personal access token for authenticated requests. Grant access only to the repositories you need. Reading code needs Contents read. Creating and reviewing PRs needs Pull requests write. Tokens stay in memory for the session. Tap the avatar to switch or remove accounts.

Tap a line, then Link or Copy. To select multiple lines, tap the first, Range, then the last.

Build with `./android/build.sh` using JDK 17, CMake, Ninja, zip and the Android SDK in `ANDROID_HOME` with platform 36, build tools 36.0.0 and NDK 29.0.14206865. The script verifies the APK signature and alignment.

## Releases

Pushing a `v*` tag publishes all packages and SHA-256 checksums after successful builds. For Android updates, configure repository secrets `ANDROID_KEYSTORE_BASE64` (a base64-encoded single-key keystore) and `ANDROID_KEYSTORE_PASSWORD` (shared store and key password) before tagging. Only tag builds use them. Other builds use a local debug key. Fresh CI debug keys require uninstalling the previous APK before installing another build.
