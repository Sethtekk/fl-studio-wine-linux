# d2d1 geometry fix – technical notes

**File:** `dlls/d2d1/geometry.c` · **Based on:** Wine 11.19 (2026-10-13), applies unchanged to 11.15–11.20 · **Upstream bug:** [60115](https://bugs.winehq.org/show_bug.cgi?id=60115)

The prebuilt DLL also contains a second, separate patch: [stroke styles (line joins and caps)](#stroke-styles-line-joins-and-caps-2026-12-05), `patches/d2d1-stroke-style.patch`, applied on top of this one.

Wine's Direct2D triangulates every filled path geometry (constrained Delaunay triangulation, "CDT"). Plugin interfaces that draw through Direct2D (JUCE 8 plugins such as Serum 2, Ozone 11 and others) regularly produce **degenerate geometry**: duplicate or collinear vertices, coincident Bézier curves. Several places in `geometry.c` never terminate on such input.

**Symptom:** FL Studio freezes as soon as a plugin window is drawn. Audio keeps playing, the GUI is dead (the main thread died of a stack overflow and the process is a zombie, or it spins in an infinite loop). The only way out is `wineserver -k`.

## The nine defects

(plus a performance change, see below)

Found by live debugging (2026-05), by fuzzing with random degenerate paths (2026-10), with large regular paths (2026-11, see below) and with a Serum 2 trigger reported in [bug 60115, comment 5](https://bugs.winehq.org/show_bug.cgi?id=60115#c5) (2026-12).

| # | Function | Defect (stock Wine) | Fix |
|---|---|---|---|
| 1 | `d2d_cdt_insert_segment` | Unbounded recursion between two origins A→B→A → stack overflow | Tail recursion → `goto restart` + iteration limit `16 * edge_count + 0x10000` |
| 2 | `d2d_cdt_insert_segment` (skip paths) | The previous version of this patch skipped a segment with `return TRUE` **without setting `*edge`** → the caller continued with a stale/freed edge → page fault | The skip paths return a valid edge at the target vertex via `d2d_cdt_find_vertex_edge()` (or fail cleanly) |
| 3 | `d2d_cdt_cut_edges` | Unbounded (non-tail) recursion: one level per edge the new segment crosses → stack overflow, **even on regular input** (`tools/d2d1_pathgen.py band 9500`) | Iterative: collect the crossed edges first, then delete them in reverse order (same order as the recursion) |
| 3b | `d2d_cdt_cut_edges` (cycle) | On degenerate input the walk can cycle and reach the same edge twice. The previous version of this patch stopped only after `edge_count` steps, so that edge was **destroyed twice** → page fault (fuzzer seed 371,335; unpatched Wine returned `E_FAIL` there because it gave up earlier) | Every crossed edge is marked (`D2D_CDT_EDGE_FLAG_CUT`); reaching a marked edge stops the walk and leaves the triangulation untouched. A straight segment crosses each edge at most once, so this never triggers on valid input |
| 4 | `d2d_cdt_fixup` | The face walk never gets back to its origin → infinite loop | Stop after `2 * edge_count + 16` steps → `FALSE` (like upstream's "degenerate face" path) |
| 4b | `d2d_cdt_fixup` (recursion) | Re-triangulating the faces left after a segment recurses once per split-off triangle → stack overflow on large regular paths (`band 25000` crashed even with the previous version of this patch) | Pending edges on an explicit stack; the left side of each new edge is still processed before its right side, so the triangulation is unchanged (fill pixel-identical in 26 of 26 compared cases) |
| 5 | `d2d_geometry_resolve_beziers` | Overlapping control triangles are split forever (every split creates new overlaps), memory grows without bound | Budget of `16 * bezier_count + 1024` splits per geometry; after that the remaining overlap stays (a slightly imprecise fill instead of a hang) |
| 6 | `d2d_figure_add_vertex`, `d2d_figure_end`, `d2d_path_geometry_triangulate` | Vertices are sorted and looked up by value (`-0.0 == 0.0`), but duplicates were detected with `memcmp()`. `{x, -0.0}` and `{x, 0.0}` stayed two vertices at the same position → `d2d_cdt_insert_segment` overflowed the stack. **This is what crashes Serum 2 when its wavetable editor opens** (a flat line of 881 points, y = -0.0 except the last one); four points are enough (`tools/d2d1_signed_zero.cpp`) | Compare by value in all three places. Fixing only the triangulation's check is not enough: with random signed zeros (`tools/d2d1_fuzz_signedzero.cpp`) some paths then crash instead of failing with `E_FAIL` (see 7) |
| 7 | `d2d_cdt_insert_segments` | `bsearch()` for a figure vertex can return NULL (seen with NaN vertices, which break the sort order); the result was used as an array index → page fault | NULL check → `ERR("Vertex not found.")`, triangulation fails (`E_FAIL`) |

Every bail-out ends in an existing error path: either one segment is skipped, or the fill of that single geometry is dropped (`E_FAIL`, the geometry isn't filled). Never a crash, never a hang.

## Performance: stroked paths skip the fill preparation

`d2d_geometry_sink_Close()` computes the self-intersections of every figure (`d2d_geometry_intersect_self`, O(n²)), although they are only needed to triangulate the fill. The outline is already built in `EndFigure()`. In `strokePath()`, JUCE 8 creates a new geometry with `D2D1_FIGURE_BEGIN_HOLLOW` on every call and only draws its outline.

The patch skips hollow figures in `d2d_geometry_intersect_self` - triangulation and Bézier resolution already do the same. With 400 Bézier segments, `Close()` drops from 3.32 ms to under 0.01 ms and the total time per path from 3.58 to 0.31 ms. Inside FL Studio this made no measurable difference (see [docs/verification.md](../docs/verification.md)), so this hunk is independent of the fixes above.

## Memory leak (fixed upstream, came with the rebuild)

The old DLL (Wine 11.9) never freed `figure->vertex_types`. Measured: **+17.5 KB per path geometry**, 0 with the new DLL. For plugin interfaces that rebuild their geometry every frame, this was a constant leak for as long as the window was open.

## Verification (2026-10-13, updated 2026-12-03)

**Fuzzing** - random paths on a 6×6 grid (many duplicates/collinear points), 1–4 figures, lines + Béziers, both fill modes (`tools/d2d1_fuzz.cpp`):

| DLL | Result |
|---|---|
| Stock Wine 11.19 (builtin) | stack overflows and hangs in every block of 10,000 |
| Old patched DLL (Wine 11.9) | hangs in every block of 10,000 (first at seed 940) |
| Patched DLL of 2026-10-13 | 240,000 seeds without a failure; seed 371,335 (found 2026-11-25) crashes, see 3b |
| Patched DLL of 2026-11-26 | seeds 0–460,000: 0 hangs, 0 crashes |
| **Patched DLL of 2026-12-03** | **seeds 0–100,000: 0 hangs, 0 crashes**; with signed zeros (`tools/d2d1_fuzz_signedzero.cpp`) also seeds 0–100,000 without a failure (the 2026-11-26 DLL returns `E_FAIL` on at least one of them, seed 161) |

**Large regular paths** (`tools/d2d1_pathgen.py`, replayed with `tools/d2d1_runpath.exe`): all eight families at 10,000 vertices and `bandw` at 30,000 close without a failure. Unpatched Wine overflows the stack from `band 9500`. Very large paths are still slow (`bandw 30000`: ~28 s, `d2d_cdt_fixup` is O(n²)) - a speed limit, not a crash.

**Wine test suite** `dlls/d2d1/tests` (17,475 tests): stock and patched give **identical** results (0 failures in a clean prefix) → no regression on well-formed geometry. In freshly created prefixes the suite occasionally stops in the middle of the GL rendering tests with exit code 5 and no summary - measured with unpatched and patched DLLs alike (about one run in five to ten), so it's unrelated to this patch.

## The prebuilt DLL

`assets/d2d1.dll.patched` - Wine 11.19 source + `d2d1-geometry-fix.patch` + `d2d1-stroke-style.patch`, x86_64, builtin marker at offset 0x40 zeroed. Built 2026-12-05. The geometry patch also applies to `dlls/d2d1/geometry.c` of Wine 11.23 (with line offsets; that combination was not built).
- **MD5:** `173d192e559f6408350f2a24c9cee57c` (previous builds: 2026-12-03 `f4f003c439eea05aaebe856830b16365` without stroke styles, 2026-11-26 `9b485ac972415e8a9c07993bff5a4e27`, 2026-10-13 `fd197f30b36451714e5fc5a7afc148c9`)
- Checked in FL Studio 2026 with Serum 2: opening the wavetable editor crashes FL with unpatched Wine 11.23 (2 of 2 runs) and works with this DLL.
- The launcher copies it into the prefix on the next start if the prefix still has an older one.
- d2d1 is a pure PE DLL, so it also works with other Wine versions. Rebuilding is worthwhile when upstream fixes bugs in `dlls/d2d1/` (like the leak above).

## Rebuilding for a new Wine version

```bash
# Source tree (for staging: run patchinstall first), then:
cd wine-X.Y && patch -p1 < .../patches/d2d1-geometry-fix.patch
patch -p1 < .../patches/d2d1-stroke-style.patch   # made against 11.19; newer versions may need small fix-ups
mkdir ../build && cd ../build && ../wine-X.Y/configure --enable-win64
make -j$(nproc) dlls/d2d1/x86_64-windows/d2d1.dll
cp dlls/d2d1/x86_64-windows/d2d1.dll .../assets/d2d1.dll.patched
bash .../scripts/04-apply-d2d1-patch.sh   # copies, zeroes 0x40, sets the DllOverride
```

Check whether upstream changed d2d1 (then a rebuild is worthwhile):

```bash
diff -rq wine-OLD/dlls/d2d1/ wine-NEW/dlls/d2d1/ \
     --exclude="*.o" --exclude="*.dll" --exclude="Makefile" \
     --exclude="version.res" --exclude="x86_64-windows"
```

Between 11.9 and 11.19, upstream changed `device.c`, `effect.c` and `command_list.c` among others and added `sprite_batch.c` - so the old DLL was ten versions behind.

## Upstream submission (in progress, 2026-10-21, updated 2026-11-26)

The fix is being prepared as a merge request for Wine (announced in [bug 60115, comment 4](https://bugs.winehq.org/show_bug.cgi?id=60115#c4)). Against current Wine master (after 11.20) it is split into one commit per defect, without the hollow-figure change:

1. `d2d1: Factor out d2d_cdt_find_vertex_edge().` (no functional change)
2. `d2d1: Avoid unbounded recursion in d2d_cdt_insert_segment().`
3. `d2d1: Avoid unbounded recursion in d2d_cdt_cut_edges().`
4. `d2d1: Limit Bezier splitting in d2d_geometry_resolve_beziers().`
5. `d2d1: Bound the face walk in d2d_cdt_fixup().`

Each commit builds without warnings, and after each one the d2d1 test suite gives the same result as unpatched Wine (17,475 tests, 0 failures, 245 todo, 1 skipped). The final state is identical to `d2d1-geometry-fix.patch` minus the hollow-figure hunks.

**Which commit fixes what** - the fuzzer's first 14 failing seeds against unpatched Wine 11.20 (seeds 0–15,327), each replayed on its own:

| Seeds | Unpatched | Fixed by | `Close()` afterwards |
|---|---|---|---|
| 2619, 2935, 4855, 7037, 8500, 9620, 9708, 11154, 13065, 14118, 15327 | crash (stack overflow) | 2 – `d2d_cdt_insert_segment` | `S_OK` for 9, `E_FAIL` for 2935 and 14118 |
| 940 | hang | 5 – `d2d_cdt_fixup` | `E_FAIL` |
| 6819, 15155 | hang | 4 – Bézier limit | `S_OK` |

With commit 2 applied, the fuzzer (seeds 0 to ~56,000) found only hangs; the 12 that were replayed are all fixed by commits 4 and 5. **No input that needs commit 3 (`d2d_cdt_cut_edges`) has been found yet**, so that commit currently has no reproducer.

`E_FAIL` means the fill of that one geometry is dropped. Windows most likely returns `S_OK` for these paths, so regression tests for them will need `todo_wine`.

**Update 2026-11-26:** the upstream branch now has seven commits:

1. `d2d1: Factor out d2d_cdt_find_vertex_edge().` (no functional change)
2. `d2d1: Avoid unbounded recursion in d2d_cdt_cut_edges().` - iterative, with cycle detection by marking crossed edges (defect 3b); reproducer on regular input
3. `d2d1: Avoid unbounded recursion in d2d_cdt_insert_segment().`
4. `d2d1: Limit Bezier splitting in d2d_geometry_resolve_beziers().`
5. `d2d1: Bound the face walk in d2d_cdt_fixup().`
6. `d2d1: Avoid unbounded recursion in d2d_cdt_fixup().` (defect 4b)
7. `d2d1/tests: Add tests for degenerate path geometries.`

`cut_edges` comes before `insert_segment` on purpose: with the skip paths of `insert_segment` but without the cycle detection, fuzzer seed 371,335 crashes where unpatched Wine returns `E_FAIL`. In this order no intermediate commit is worse than unpatched Wine on any known case:

| Case | Unpatched | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|---|
| seed 4855 (reduced) | crash | crash | crash | `S_OK` | `S_OK` | `S_OK` | `S_OK` |
| `band 9500` | crash | crash | `S_OK` | `S_OK` | `S_OK` | `S_OK` | `S_OK` |
| `band 25000` | crash | crash | crash | crash | crash | crash | `S_OK` |
| seed 940 | hang | hang | hang | hang | hang | `E_FAIL` | `E_FAIL` |
| seed 6819 | hang | hang | hang | hang | `S_OK` | `S_OK` | `S_OK` |
| seed 371,335 | `E_FAIL` | `E_FAIL` | `E_FAIL` | `E_FAIL` | `E_FAIL` | `E_FAIL` | `E_FAIL` |

Every commit builds without warnings. The tests (commit 7) close four reduced fuzzer paths (4855, 371,335, 6819, 940 - each reduced so that it fails exactly before the commit that fixes it) and one `band` path with 12,500 vertices, each in a thread with a fixed 1 MiB stack, so that a stack overflow becomes a test failure instead of a crashed test run (Wine never gives a thread less than 1 MiB). Checked: all pass with the full series (17,496 tests, 0 failures); without commit 6 the band test fails, without commit 4 the Bézier test hangs. The face-walk path gets `E_FAIL` on Wine and is marked `todo_wine`, assuming Windows returns `S_OK` - the Windows results of all five cases still have to be confirmed by the Wine test bot.

Related upstream work: [MR !11421](https://gitlab.winehq.org/wine/wine/-/merge_requests/11421) (open since 2026-07-17) treats near-collinear quadratic Béziers as straight lines, which fixes the same kind of hang as commit 4 from the other side. Its test case (512 near-coincident quadratic Béziers) hangs in unpatched Wine and closes in ~3 s with this patch. The two changes don't conflict.

**Update 2026-12-03:** rebased onto Wine master of 2026-12-02 (wine-11.20-981), now nine commits - the six above, then

7. `d2d1: Compare vertices by value instead of with memcmp().` (defect 6)
8. `d2d1: Check that vertices are found in d2d_cdt_insert_segments().` (defect 7)
9. `d2d1/tests: Add tests for degenerate path geometries.` - now also the four-point signed-zero path and a reduced signed-zero fuzzer path

Every commit builds without warnings; over 27 known cases no commit is worse than the one before it. With the full series: d2d1 tests 17,608 / 0 failures (3 of 3 runs), fuzzer seeds 0–100,000 with and without signed zeros without a failure.

Still open: author identity, Wine's policy on AI-assisted contributions, and the submission itself.

## Stroke styles: line joins and caps (2026-12-05)

Reported in [bug 60115](https://bugs.winehq.org/show_bug.cgi?id=60115) after the signed-zero fix: in Serum 2's wavetable editor, square and pulse shapes had lines sticking out past their edges, and the saw previews had stray diagonal lines. Cause: `DrawGeometry()` ignored the `ID2D1StrokeStyle` completely (`FIXME("Ignoring stroke style")`). Every corner was drawn as an unlimited miter - at acute angles a long spike, at a full reversal a spike of 25 units - and lines had no caps at all.

`patches/d2d1-stroke-style.patch` (`d2d1_private.h`, `geometry.c`, `device.c`):

- **Joins and caps as triangle fans.** When the outline is built, every corner gets a fan of 3, 6 or 12 segments (depending on the angle; straight continuations get none), every end of an open figure a fan of 12. The outline vertex shader places the fan's points from the stroke style in the constant buffer (`line_join`, `miter_limit`, `start_cap`, `end_cap`). The same outline buffer therefore works for every stroke style and stroke width.
- **All join and cap styles:** MITER (with miter limit), BEVEL, ROUND, MITER_OR_BEVEL; FLAT, SQUARE (half square), ROUND (half circle), TRIANGLE (right isosceles, hypotenuse = stroke width), as documented by Microsoft.
- **Without a stroke style** the defaults of `D2D1::StrokeStyleProperties()` apply: MITER, limit 10, FLAT caps. Before, corners were unlimited miters.
- **Assumption:** what plain MITER does beyond the limit is not documented. The patch clips the miter at the limit (MITER_OR_BEVEL bevels instead). Not compared against Windows yet.
- **32-bit indices.** Geometry faces used 16-bit indices, so an outline with more than 65,536 vertices (an open path with more than ~8,200 line segments, already before this patch) wrapped around and parts of it were drawn with the wrong vertices. The fans add vertices, so the index type is now 32 bits.

Verified:

| Check | Before | After |
|---|---|---|
| `tools/d2d1_stroke_test.cpp` (all joins and caps) | every corner a miter, no caps | as documented |
| `tools/d2d1_bigpath.cpp` zigzag, dark pixels outside the path | ~75,000–165,000 (Wine 11.23) | 0 |
| same, 20,000 points, pixels inside | 6,660 (index overflow) | 36,120 (= 2,000 points) |
| Wine test suite, Wine master + series | 17,608 tests, 0 failures | 17,844 tests, 0 failures (2 of 2 runs); unpatched d2d1 fails the new join/cap tests |
| Wine test suite, 11.19 (prebuilt DLL) | 17,475 / 0 failures | 17,475 / 0 failures (2 of 2 runs) |
| FL Studio 2026, Serum 2 wavetable editor, square frame | lines ~20 px past the edge, crossed saw previews | edges flush, previews clean, no crash |

Still missing: dash styles (`FIXME("Ignoring dash style")`), caps at the ends of unstroked gaps, and `D2D1_PATH_SEGMENT_FORCE_ROUND_LINE_JOIN`.

The upstream branch has three more commits on top of the nine above: `d2d1: Use 32-bit indices for geometry faces.`, `d2d1: Implement line joins and caps in DrawGeometry().`, `d2d1/tests: Add tests for line joins and caps.` Each builds without warnings.

## Known remaining limitation

`DrawGeometry()` does not draw dash styles yet - Wine draws dashed lines as solid lines. That is a missing feature in Wine, not a crash risk. The launcher keeps `WINEDEBUG=fixme-all`; before the stroke-style patch, Wine wrote one fixme line per line drawn (measured 11,000 lines/s with a plugin window open).
