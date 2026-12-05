# Changelog

Format based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

### d2d1: line joins and caps, Serum 2 wavetable editor lines (2026-12-05)
- d2d1: `DrawGeometry()` now honours the stroke style's line join, miter limit and start/end caps instead of ignoring it. Corners used to be drawn as unlimited miters, which made lines stick out past the edges of shapes (reported in Wine bug 60115 for Serum 2's wavetable editor: square/pulse frames and crossed lines in the saw previews). Dash styles are still not implemented.
- d2d1: geometry faces use 32-bit indices; outlines with more than 65,536 vertices (open paths with more than ~8,200 segments) were partly drawn with the wrong vertices.
- New `patches/d2d1-stroke-style.patch` (on top of the geometry fix) and `assets/d2d1.dll.patched` (MD5 `173d192e`); the launcher installs it on the next start. Verified: Wine test suite unchanged on 11.19 and 236 new join/cap tests passing on master, FL Studio 2026 with Serum 2. One assumption: plain MITER beyond the miter limit is clipped (undocumented, not compared with Windows yet).
- `tools/d2d1_stroke_test.cpp` (renders all joins and caps) and `tools/d2d1_bigpath.cpp` (zigzag path, counts stray pixels).

### d2d1: signed zeros, Serum 2 wavetable editor (2026-12-03)
- d2d1: vertices that only differ in the sign of zero (`-0.0` / `0.0`) are now treated as the same vertex in all three duplicate checks. This is what crashed FL with unpatched Wine when Serum 2's wavetable editor was opened (reported in Wine bug 60115, comment 5); the previous DLL already survived it, this one avoids the degenerate geometry altogether.
- d2d1: a figure vertex missing from the sorted vertex list (seen with NaN coordinates) no longer leads to a page fault; the geometry's fill fails with `E_FAIL` instead.
- New `assets/d2d1.dll.patched` (MD5 `f4f003c4`); the launcher installs it on the next start. Verified: fuzzer seeds 0–100,000 with and without signed zeros, 27 known cases (none worse than before), Wine test suite unchanged, FL Studio 2026 with Serum 2.
- `tools/d2d1_signed_zero.cpp` (four-point reproducer) and `tools/d2d1_fuzz_signedzero.cpp` (fuzzer with random signed zeros).

### d2d1: two more crash fixes (2026-11-26)
- d2d1: the edge walk in `d2d_cdt_cut_edges` no longer destroys an edge twice when degenerate geometry makes it cycle. The previous patch version crashed there (fuzzer seed 371,335) where unpatched Wine only returned `E_FAIL`; this affected the installed DLL too.
- d2d1: `d2d_cdt_fixup` no longer recurses once per triangle, which overflowed the stack on large regular paths (two rows of ~25,000 vertices), even with the previous patch.
- d2d1: the `d2d_cdt_cut_edges` recursion fix now has a reproducer on regular input (unpatched Wine crashes from ~9,500 vertices).
- New `assets/d2d1.dll.patched` (MD5 `9b485ac9`); the launcher installs it into the prefix on the next start. Verified: fuzzer seeds 0–460,000 without a failure, fill pixel-identical to the previous DLL, Wine test suite unchanged.
- `tools/d2d1_pathgen.py` (large regular path families) and `tools/d2d1_runpath.exe` (replays one path from a text file).

### Findings from daily use (2026-10-21)
- d2d1 upstream submission prepared: five commits against Wine master, each built and tested; seed-by-seed mapping of fuzzer failures to the commit that fixes them (`patches/d2d1-geometry-fix.md`).
- crypt32: the authenticated-attribute fix is upstream (Wine master after 11.20); noted in `scripts/build-crypt32-fix.sh`.
- d2d1 fix independently confirmed on AMD RX 9070 XT / Mesa/RADV with kron4ek wine 11.15 and FL Studio 2025, built from source by a second user (Wine bug 60115); verification report, plugin list and README updated.
- Troubleshooting: FL freezing after opening Gopher (WebView2 panel) and how to recover without losing the project.
- Troubleshooting and plugin list: ZGameEditor Visualizer keeps FL's UI thread busy even with its window closed.
- FL launcher: sources `~/.config/fl-studio-wine/pre-start.sh` before starting FL, for setup-specific steps such as fixed routing that `git pull` must not overwrite.
- `tools/fl-perf-log.sh`: logs UI thread, process and wineserver CPU, context switches, memory and PipeWire xruns of a running FL.

### Support for all distributions (2026-10-16)
- `install.sh`: one command for the complete setup (distro and GPU detection, options `--fl-installer`, `--wineasio`, `--splice-installer`, `--pool-fix`, `--yes`); `uninstall.sh` (keeps the prefix, `--purge` asks first).
- `01-install-wine.sh` supports the Arch family, Debian/Ubuntu/Mint/Pop!_OS (WineHQ repository), Fedora and openSUSE; the package step was tested in fresh containers. Arch no longer needs `multilib` (wine-staging is WoW64).
- `scripts/doctor.sh`: health check with hints for fixing problems; its output is meant to be pasted into issues.
- New launchers: `~/.local/bin/flstudio-wine` / `splice-wine` call `scripts/run-*.sh`, so `git pull` updates them; menu entries for every freedesktop desktop; existing files that aren't ours are backed up instead of overwritten.
- FL launcher: no more blind `wineserver -k` on exit (starting FL a second time used to kill the running instance and Splice); with WineASIO, the PipeWire quantum is pinned to the buffer size at runtime.
- Splice launcher: the Conveyor migration in `app.asar` is disabled (it caused an error message after 10 minutes idle and a hanging start afterwards); `--repair` replaces the separate repair script.
- WineASIO: installed from the AUR or built from source on every distro; default buffer 512 (previously 256 with a quantum of 1024, which meant wrong playback speed).
- `02-setup-prefix.sh`: `wine64` no longer exists in WoW64 builds → `wine wineboot`; .NET 4.8 only with `--dotnet`.
- English README + `README.de.md`, installation guide per distribution, troubleshooting in English, issue templates, CONTRIBUTING, ShellCheck CI.

### Added
- `docs/verification.md`: verification report with levels of evidence (daily FL use, FL session, isolated, open), session log from 2026-10-13 and the result of the automation self-test.
- Update automation: a maintenance timer (`wineserver-poolfix-maintain`) pre-builds the pool fix for upcoming wine-staging versions and repairs it if it is missing. The pacman hook now works offline only - downloading inside the hook failed in transactions that also updated network components.
- The launcher restores a replaced `d2d1.dll` by itself and shows a desktop notification if the pool fix is missing.
- `scripts/build-wineserver-poolfix.sh` (previously local only), with download retries.
- `scripts/09-build-nih-plug.sh` and `patches/baseview-alpha-fallback.patch`: Spectral Compressor, Diopser and Crisp no longer crash under EGL when the editor opens.
- `tools/`: CLAP and VST2 GUI test hosts, d2d1 fuzzer, benchmark for stroked paths.
- Documentation in `docs/` (installation, audio, plugins, updates, troubleshooting), `LICENSE`.

### Changed
- wineserver is replaced atomically (previously copied in place, which fails with "Text file busy" while a wineserver is running).
- The manifest allows several hashes per version; `08-apply-wineserver-poolfix.sh` is a wrapper around `pacman-hook-apply.sh --build`.
- Installer and hook use the repository's path instead of a hard-coded home directory.
- d2d1: hollow figures are skipped in the self-intersection pass. In a micro-benchmark, stroked paths (JUCE 8 `strokePath`) are about 11 times faster; inside FL Studio the difference was not noticeable (see `docs/verification.md`).
- README restructured, details moved to `docs/`.
- `config/dxvk.conf`: removed the ineffective `dxvk.enableAsync` option.

## 2026-10-13

### Fixed
- d2d1 rebuilt from Wine 11.19; includes upstream's fix for a memory leak in `d2d_figure_cleanup` (+17.5 KB per path geometry).
- Four more hangs/crashes in `geometry.c` (found by fuzzing): stale edge in the skip paths of the previous patch, recursion in `d2d_cdt_cut_edges`, infinite loop in `d2d_cdt_fixup`, endless splitting in `d2d_geometry_resolve_beziers`.

### Changed
- Launcher template: NVIDIA EGL, `WINEDEBUG=fixme-all`, pool-fix check against the MD5 manifest, automatic detection of the FL version.
- `02-setup-prefix.sh` sets `UseEGL=Y` (GL deadlock).
- Pool-fix binaries for wine-staging 11.17–11.19; the pacman hook builds missing binaries itself and rolls back on protocol errors.

## 2026-07 to 2026-09

- wineserver pool fix for wine-staging 11.10–11.16, pacman hook and manifest.
- WineASIO setup, documentation on the quantum/buffer mismatch.
- Splice launcher and repair script.

## 2026-05/06

- First version: d2d1 CDT fix (recursion → iteration), wineserver pool fix (error 1411), install scripts.
