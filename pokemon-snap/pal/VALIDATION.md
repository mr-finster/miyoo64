# PAL validation record

## Scope and evidence

The [launcher display follow-up](DISPLAY.md) covers the two reported display faults, the packaged fix and the four-cartridge tests on a second device.

The initial tests used one Miyoo Mini Plus running Onion v4.6.0-b2-20261204, ARMv7, two cores online, 103360 KiB reported RAM, with the original ondemand governor. CPU clock was left alone. All test files were isolated on the card. The German cartridge was read from the existing ROM folder. The three other cartridges were verified after transfer. Test launches used Onion's existing command handoff with an idle MainUI guard. The original US sources, app and save locations were untouched.

The first hardware series used development binaries built from the 6c1f81e4 base with the local PAL changes. The executable stamps below identify those runs. A separate clean build adds the presented focus indicator, removes the development scene shortcut and uses stable state stamps. The first series' states cannot be resumed in the packaged builds. Its cartridge saves can be read by the matching region.

| ID | Development stamp | Test VIs | Native photo and grading result | Flash written | State 1 loaded, read + fixup | Onion return |
|---|---|---:|---|---|---|---|
| NPFD | 8961077A | 6400 | Taubsi, 3200 | Yes | 74 + 1 ms | Yes |
| NPFF | 8F36BD85 | 8600 | Roucool, 2900 | Yes | 61 + 14 ms | Yes |
| NPFI | 8617B504 | 8600 | Pidgey, 2900 | Yes | 55 + 20 ms | Yes |
| NPFS | 89A78EAE | 8600 | Pidgey, 3310 | Yes | 55 + 19 ms | Yes |

Each run used an original cartridge and reached the laboratory and Beach from a fresh start. Input reached the menu through simulated SDL keys at VI 400. Slot 1 was requested at VI 1200 and loaded at VI 1250. A separate launch loaded slot 3 from photo selection, marked the photo, submitted it for grading and returned to the lab. Grading results include the group bonus. Screenshots show different photo compositions. These scores are evidence of the grading path, not an expectation that identical inputs produce the same score on every run.

The private evidence directories use `D-v1`, `F-v1`, `I-v1`, `S-v1` for the first sessions and `*-grade` for the second. Each contains the launch log, frame-to-VI index, screenshots, memory samples, exit status, timestamps and checksums. Key frames are 2940 in the initial series, 1350 for German grading and 1500 for the other three. All eight exits were 0. No captures, save files, extracted assets or logs go into the distributable archive.

## Performance during the first series

These are arithmetic means of the renderer's 60-frame PERF windows whose preceding VI log falls between 2100 and 4400 inclusive. Peak RSS is the largest sampled VmHWM for the whole launch. A scripted state save at VI 2750 introduced a long frame in each run. Each measurement window covering the section recorded one additional audio underrun and no additional overruns or AI drops. The state writes include a synchronous SD card flush.

| ID | Windows | fps | Mean interval | Maximum including save | Peak KiB |
|---|---:|---:|---:|---:|---:|
| NPFD | 20 | 24.66 | 40.59 ms | 482.4 ms | 37052 |
| NPFF | 19 | 24.56 | 40.75 ms | 454.7 ms | 37116 |
| NPFI | 19 | 24.48 | 40.91 ms | 421.8 ms | 37268 |
| NPFS | 19 | 24.54 | 40.82 ms | 513.3 ms | 37080 |

The [US port documentation](../README_MIYOO.md) gives 60 Hz and 30 game fps, with extra intermediate pictures when time permits. PAL uses 50 Hz and 25 game fps. The PAL target is 40 ms per course frame against 33.3 ms for the US game. There was no verified US cartridge available for a matched runtime test. A source comparison found no changes in the US build, renderer, reconstruction, packaging or gate inputs. Timing targets alone cannot establish the performance difference in CPU time, memory, sound or loading.

## Repeating the development path

Use a disposable app installation and a fresh region data folder. Start with one valid ROM. Use `SNAP_LOGVERBOSE=1`, an existing absolute directory for `SNAP_DUMP` and `SNAP_DUMP_EVERY=140`. Use `SNAP_QMENU_AT=400 SNAP_QMENU_KEYS=qb`. For German set `SNAP_QSAVE_AT=1200:1,2750:2,5800:3` and `SNAP_EXIT_AT=6400`. The other three used `SNAP_QSAVE_AT=1200:1,2750:2,5550:3,7230:4` and `SNAP_EXIT_AT=8600`. Set `SNAP_QLOAD_AT=1250:1`. For the second launch use the same build with `SNAP_QLOAD_AT=90:3 SNAP_QSAVE_AT=8980:8 SNAP_DUMP_EVERY=75 SNAP_EXIT_AT=9900` and omit the menu injection. The following code generates the two values for `SNAP_PADSCRIPT`, one per line.

```python
import sys
def tap(v, k, hold=8):
    return f"{v}:{k},{v+hold}:"
def repeat(a, b):
    return ",".join(tap(i, "a") for i in range(a, b, 34))
start = [tap(v, k, 10) for v, k in zip((170,250,330,420,500,650,720,800), "saasaasa")]
start += [tap(i, "b" if i < 1670 else "a", 6) for i in range(880,2350,24)]
start += ["2370:x"] + [f"{i}:xa,{i+6}:x" for i in range(2400,4860,35)] + ["4870:"]
if sys.argv[1] == "D":
    start += [tap(i, "a", 6) for i in range(4920,6410,32)]
else:
    start += [tap(i, "a", 6) for i in range(4920,5528,32)]
    start += [tap(5620,"b"),tap(5700,"b"),tap(5780,"d"),tap(5850,"d"),repeat(5940,7330)]
    start += [tap(i,"b") for i in (7410,7480,7550,7620)] + [tap(7700,"u"),tap(7780,"u"),repeat(7860,8520)]
print(",".join(start))
score = [tap(6000,"a"),tap(6090,"a"),tap(6230,"b"),tap(6320,"b"),tap(6410,"d"),tap(6500,"d"),repeat(6590,8050)]
score += [tap(i,"b") for i in range(8180,8781,120)] + [tap(9150,"d"),tap(9230,"d"),repeat(9310,10200)]
print(",".join(score))
```

Check the actual screenshots and logs after each run. Small differences in scene load times can change which item the inputs select. A normal process exit alone says nothing about grading or saving.

## Additional automated checks

* An ARM selector run under QEMU recognized all four IDs with arbitrary filenames. It rejected a one-byte mutation and an empty collection, accepted swapped .v64 and .n64 contents, restored the last valid choice, wrapped up and down and handled cancellation. The multiple-ROM test injected SDL events and used target scripts to record the selected path. Hardware launches used one visible cartridge per run.
* QEMU exercised German capture, grading, the report and a new process reading the regular flash save. The device also reopened that save in a separate German session and reached the lab and course selection.
* Development-only scene starts under QEMU ran Tunnel, Volcano, River, Cave, Valley and Rainbow for 320 VIs in each of the four versions. All 24 runs reached the requested exit. This is a startup test. It does not show that the player can unlock each course, finish it or complete the ending.
* Each region's native menu was rendered in a separate ARM run. The test produced 13 screens per region, covering save, load, confirmations, saving, notices and button assignment. Representative screens were inspected for accents and clipping.
* A third hardware series used `SNAP_QMENU_AT=300 SNAP_QMENU_KEYS=quaa`. This opens MENU, selects exit, confirms and saves. All four logs show a sealed quick state, SDL shutdown and return to MainUI. No physical button or sleep event was synthesized at the kernel level.

## Package candidate

The build ID is `3a6aa127`. Two independent compilation trees were linked with the same deterministic stamp formatting and version. The stripped files matched byte for byte. The original US build script was left intact. The PAL gate checks the ROM, compiled identity and linked lookup tables together because a separate reconstruction file is unnecessary.

| Check | Result |
|---|---|
| Provenance and version | Passed for both builds, four distinct stamps per build |
| Stage and ZIP | Eight files, all verified after extraction |
| Path and metadata scan | Passed |
| Upstream ROM and VPK0 scanner | Zero matching blocks for each of the four cartridges with budget zero |
| Package SHA-256 | `91a95ef5e0a75be3723a4a425f115217e12731b6f21f070dc30a1ee68129da3e` |

The package executables also saved and loaded slot 1 in an ARM proxy. Launching the French build with the German image failed. A deliberate attempt to load a German state from within the French data folder was rejected by the layout check before resume.

For the candidate hardware measurements each clean test directory received only the matching 128 KiB flash written in the grading series. A menu-rendering session preceded gameplay. The next launch ran 3200 VIs and dumped every 130th frame without scripted state saves. The first-frame measurement runs from launch until the first frame file appears, sampled every 50 ms. It includes cartridge search in the isolated test root and validation, with warm caches. The first frame may be black. It is not a cold time to title. The scene statistics below cover nine 60-frame PERF windows with the preceding VI log in 2100–3180. Peak memory covers the whole gameplay launch.

| ID | Stamp | First frame | Mean fps | Mean interval | Max interval | Peak KiB | Dry events, whole launch |
|---|---|---:|---:|---:|---:|---:|---:|
| NPFD | 8D8BA892 | 1.64 s | 24.72 | 40.44 ms | 72.2 ms | 26636 | 1 |
| NPFF | 8B184091 | 1.77 s | 24.80 | 40.32 ms | 65.8 ms | 25844 | 0 |
| NPFI | 8BCE514D | 1.66 s | 24.76 | 40.40 ms | 85.4 ms | 25828 | 1 |
| NPFS | 883718EF | 1.67 s | 24.72 | 40.47 ms | 68.9 ms | 25796 | 0 |

All four package runs reopened the corresponding regular flash file, showed the unlocked report entry, reached Beach, took photos and returned to Onion. The release executables produced 13 menu images each on hardware. Representative menus and gameplay frames were inspected. No dry, overrun or drop counter increased between the first and last measured course windows. The separate whole-launch counters include startup and transitions. The device was left in MainUI with the ondemand governor and both cores online.

The two packaged ZIPs were byte-identical. After extraction, all eight payload hashes and the ZIP hash matched the external SHA256SUMS file. A final on-device scan with the four cartridges visible at once listed exactly NPFD, NPFF, NPFI and NPFS.

## Open acceptance items

* Listen to localized dialogue, sound effects and music in each language. An active audio mixer does not establish intelligibility, content or absence of clicks.
* Use the physical MENU and POWER keys, sleep, wake and resume. The input event watcher registered successfully. The scripted SDL tests do not exercise the physical switch, power daemon or wake path.
* Play through all unlocks, album operations and the ending. The report became available after the first submission. The direct course starts do not test unlocking every course. Revisit long sessions and unusual callback paths because the generator still has eight explicit stubs.
* Repeat the US runtime regression and performance comparison when a verified USA cartridge is available. The [manual checklist](INSTALL_DE.md) covers the quick checks.
