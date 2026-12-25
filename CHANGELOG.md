# Changelog

## Unreleased

- Backport WiiCompiled's YamlDotNet 18.1.2 update (GHSA-r5w3-c3gf-w53h)
  to fix translator restore error NU1903 (#53). Keep NuGet auditing enabled
  and reject outdated prebuilt Linux translators.
- Keep vertical copy-filter taps one render pixel apart for scaled display and
  effect copies. Higher internal resolutions no longer magnify the filter's
  blur; native 1x filtering and the game's brightness coefficients are retained.
- Expose borderless fullscreen startup under Display and document the existing
  Alt+Enter session toggle. Add `video.fullscreen` and runtime CLI overrides.
- Package a third-party launcher bridge and RecompLauncher profile. Reuse the
  verified installation worker, keep managed saves/settings stable across builds,
  and document Quiver and Decomp Buddy catalog requirements. External launcher
  end-to-end compatibility still requires release/hardware verification.
- Report real setup progress from the bridge's `--prepare`, so a launcher's bar
  moves through the five setup phases instead of staying at zero.
- Give the bridge's own errors exit codes 20 (not set up yet) and 21 (anything
  else), apart from the game's, so launchers can say what went wrong.
- Keep the four previous game logs as `game.1.log` to `game.4.log` when playing
  through the bridge.
- Put the version in release file names, like
  `Kirby-Setup-0.1.5-linux-x86_64.AppImage`.
- RecompLauncher profile: find the disc by its RK5E01 ID, add anti-aliasing and
  experimental performance mode, and explain the bridge's exit codes.

## 0.1.0-alpha.1 - 2026-11-16

- Publish the first Linux x86-64 test AppImage with a launcher, private setup
  tools, application sources, licenses and SHA-256 checksum. Import a supported
  RK5E01 Rev 0 source and build the native game locally without host development
  tools or a container engine.

- Add 1x–6x and 8x internal resolution and Off/FXAA/4x MSAA/4x MSAA + FXAA to the launcher and shared
  settings. Preserve scaled display/effect textures while keeping guest RAM copy
  layouts at native resolution. Support multisampled color/depth readback and
  depth texture copies. Cover edge smoothing, scaled GPU copies, settings and
  native startup with ordinary and experimental performance modes.

- Give bundled .NET tools a private runtime directory for named mutexes, and
  keep the packaged toolchain link out of source identity checks.
- Disable persistent translator build servers so packaged installation can
  continue to native compilation after translation finishes.
- Bundle pinned PRoot 5.5.0 with modern Linux syscall support for CMake dependency
  extraction.

- Start full installation when a game source is selected, support bundled setup
  workers and private Linux build tools, and add experimental AppDir/AppImage
  packaging with writable per-user build storage. Packaged installation and
  Windows ZIP validation remain separate from gameplay readiness.

- Integrate celeron633's tested native Windows runtime, launcher process handling,
  NTFS-stream saves and LLVM-MinGW build path, plus 16:9 presentation and motion
  settings. Retain Linux setup and diagnostics, and preserve original commits
  and authorship.

- Keep GPU profiling active across texture and display readback submissions, with
  an opt-in real Vulkan/Tracy regression check. This does not change the FPS mode.
- Add a first-installation command with prerequisite checks, Docker/Podman
  selection, toolchain preparation and verified launcher/game installation.
- Add native Windows x86-64 build support with pinned LLVM-MinGW, DLL bundles,
  Unicode paths, owned worker processes and NTFS save metadata. Windows gameplay
  compatibility still needs validation on Windows hardware.
- Make the build guide linear and move optional source inspection after the
  first-build instructions; explain example filenames and existing DATA folders.
- Derive an incomplete FIFO packet's length once while awaiting its payload,
  preserving CP format changes and nested display-list ordering.
- Count texture-cache lookups, missing identities, evictions, retained-content
  changes and snapshot bytes for diagnosing copy demand.
- Share immutable RAM snapshots between deferred texture validation and completion
  checks; detach for partial CPU writeback and adopt completed readback buffers.
- Reuse shader texture-usage analysis within synchronous GX batches, rechecking
  pipeline state, vertex format and primitive changes before sampling textures.
- Add a source-only frame-log analyzer with time-window selection, interval
  percentiles and a breakdown of long submissions; reject incomplete measurements.
- Add optional `--frame-log CSV` diagnostics for native submission intervals,
  render-worker waits and graphics counters without changing frame pacing.
- Prepare public source documentation, a native gameplay screenshot, contributor
  guidance, a bug-report form and synthetic tooling CI. No binary release is included.
- Validate texture bytes once per synchronous GX batch, rechecking after renderer
  RAM writes and palette reloads. This reduces repeated validation within display
  lists while retaining raw CPU change detection between batches.
- Reuse Aurora texture identities after exact source-byte validation, reducing
  repeated texture hashing while preserving raw CPU edits and palette changes.
- Present GPU-resident display copies directly in experimental performance mode,
  with on-demand XFB RAM materialization and a synchronous overlapping-view fallback.
- Keep frame-rate selection separate from performance optimization; validated
  30/60 FPS modes remain pending.
- Add an opt-in **Experimental performance mode** to the launcher and native
  `--gpu-resident-copies` argument. Copied textures stay on the GPU until CPU
  invalidation or a RAM-consuming graphics command requires their bytes.
- Distinguish cache invalidation from CPU writeback, including full replacement
  and partial writes that preserve the remaining GPU pixels.
- Add five audited native SDK cache boundaries, preserving register effects and
  completing overlapping pending GPU copies across guest memory aliases.
- Add experimental batched texture readback with completion/alias tests. It stays
  disabled by default: native token fences prevented a measured batching benefit.
- Reuse packed RGB8-to-RGBA8 GPU copy textures while preserving RAM readback;
  invalidate direct sampling after CPU writes or texture descriptor changes.

- Interleave overdue native audio buffers with their original AID/DSP callbacks,
  preventing repeated consumption of stale sample buffers after host stalls.
- Deliver queued hardware IRQs when the audited SDK interrupt boundary enables EE.
- Preserve per-thread IRQ continuations and the original preempted register save.
- GPU YUYV display-copy packing halves XFB readback bytes and removes the measured
  CPU color-conversion pass while retaining guest RAM visibility.
- Game-window FPS counter uses Aurora's completed surface presentations.
- Hidden startup tests explicitly set volume to zero.
- Native Linux launcher with revision verification, game launch, master volume,
  VSync selection, detected controllers and access to saves/logs.
- Reuse indexed GPU uploads for unchanged RAM, including redundant CP bindings.
- Launcher smoke/verification tests and native volume argument validation.
- Fixed silent MEM2 voices: the AX mixer now maps the configured 64 MiB retail
  extent instead of requiring the runtime's 128 MiB NDEV allocation.
- README reorganized around playing and known limitations, with focused guides.
- Live FPS and PCM findings recorded; stable 30/60 FPS and listening/synchronization checks remain unfinished.

## Earlier native bring-up

- Fountain Gardens loading, movement and jumping verified through virtual PAD.
- Patch Castle completion, save commit and independent progression reload.
- Standard/PS5/Xbox SDL fixtures and positional Xbox face-button defaults.
- Host exit handling and corrected audio/SDL destruction order.
- Boot memory, clocks, SRAM, SI, IOS, disc and NAND support needed by observed gameplay.

Commands and evidence: [bring-up results](docs/bringup.md).
