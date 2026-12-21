<p align="center">
  <img width="960" alt="Cobaltium Icon" src="https://github.com/user-attachments/assets/e239748d-bf4f-4c5f-b1da-b824b95087ce" />
</p>

<p align="center">
  <img width="350" alt="Cobaltium Icon" src="https://github.com/user-attachments/assets/639745d7-8b60-4bdc-9967-eafa0b2f76bf" />
</p>

<p align="center">
  <strong>Chromium Rendering, Tabs and Native Controls in a Homebrew Web Browser</strong><br>
  Designed exclusively for PlayStation Vita.
</p>

<div align="center">
  <img src="https://img.shields.io/badge/STATUS-ALPHA-4c9aff?style=for-the-badge" alt="Alpha build">
  <img src="https://img.shields.io/badge/BUILD-v0.18-8a63d2?style=for-the-badge" alt="v0.18 alpha build">
  <img src="https://img.shields.io/badge/PLATFORM-PS%20VITA-6f42c1?style=for-the-badge" alt="PlayStation Vita">
  <img src="https://img.shields.io/badge/ENGINE-COBALT%2027%20%2F%20BLINK-555555?style=for-the-badge" alt="Cobalt 27 / Blink">
  <a href="LICENSES.md"><img src="https://img.shields.io/badge/LICENSES-SEE%20FILE-2ea44f?style=for-the-badge" alt="Licenses"></a>
</div>

---

<details open>
<summary><b>Overview</b></summary>

- [What This Project Is](#what-this-project-is)
- [Screenshots](#screenshots)
- [Features](#features)
- [Browser Interface](#browser-interface)
- [Privacy and Lightweight Browsing](#privacy-and-lightweight-browsing)
- [Controls](#controls)
- [Installation](#installation)

</details>

<details open>
<summary><b>Development</b></summary>

- [Architecture](#architecture)
- [Loading Cobalt on the Vita](#loading-cobalt-on-the-vita)
- [POSIX and Linux ABI Layer](#posix-and-linux-abi-layer)
- [Memory Model](#memory-model)
- [Threads and Kernel Objects](#threads-and-kernel-objects)
- [Graphics](#graphics)
- [Media, Audio and Input](#media-audio-and-input)
- [Binary Patches](#binary-patches)
- [Chromium Configuration](#chromium-configuration)
- [Building](#building)
- [Project Layout](#project-layout)
- [Data and Persistence](#data-and-persistence)
- [Validation and Troubleshooting](#validation-and-troubleshooting)
- [Current Status and Limitations](#current-status-and-limitations)
- [Credits](#credits)

</details>

---

## What This Project Is

**Cobaltium** is an experimental web browser for PlayStation Vita, developed by [Wolff's Room](https://github.com/WolffsRoom).

It renders pages with **Chromium's Blink engine and the V8 JavaScript engine** instead of the WebKit build used by the Vita's own browser. Blink comes from Google's [**Cobalt 27**](https://developers.google.com/youtube/cobalt/docs/overview) (Evergreen, Starboard 18, ARM hard-float), a Chromium-based runtime made for TVs and set-top boxes.

Cobaltium does not recompile Chromium. It loads Google's prebuilt `libcobalt.so` with a native loader and provides everything that binary expects from a Linux system and from its platform layer (Starboard): threads, files, sockets, virtual memory, OpenGL ES, audio, video decoding, storage and input. On top of the page it draws a Chrome-style browser interface with tabs, an address bar and PS Vita controls.

> [!IMPORTANT]
> Cobaltium is an experimental development build. It opens and browses on a retail PS Vita, but page loads are slow and heavy pages can still run out of memory. It is not a replacement for a desktop browser.

## Screenshots

Captured on a PS Vita at 960x544.

<table>
  <tr>
    <td align="center"><img src="assets/screenshots/new-tab.png" width="420" alt="New tab page"><br><sub>New tab page</sub></td>
    <td align="center"><img src="assets/screenshots/tabs.png" width="420" alt="Tab menu"><br><sub>Tab menu</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="assets/screenshots/settings.png" width="420" alt="Settings"><br><sub>Settings</sub></td>
    <td align="center"><img src="assets/screenshots/history.png" width="420" alt="History"><br><sub>History</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="assets/screenshots/downloads.png" width="420" alt="Downloads"><br><sub>Downloads</sub></td>
    <td align="center"><img src="assets/screenshots/google-images.png" width="420" alt="Google Images"><br><sub>Google Images</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="assets/screenshots/youtube-tv.png" width="420" alt="YouTube"><br><sub>YouTube</sub></td>
    <td align="center"><img src="assets/screenshots/netflix.png" width="420" alt="Netflix"><br><sub>Netflix</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="assets/screenshots/reddit.png" width="420" alt="Reddit"><br><sub>Reddit</sub></td>
    <td align="center"><img src="assets/screenshots/vitadb.png" width="420" alt="VitaDB"><br><sub>VitaDB</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="assets/screenshots/github-profile.png" width="420" alt="GitHub profile"><br><sub>GitHub profile</sub></td>
    <td align="center"><img src="assets/screenshots/github-release.png" width="420" alt="GitHub release"><br><sub>GitHub release</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="assets/screenshots/wolffsroom-site.png" width="420" alt="Wolff's Room"><br><sub>Wolff's Room</sub></td>
    <td align="center"><img src="assets/screenshots/wolffsroom-store.png" width="420" alt="Wolff's Room Store"><br><sub>Wolff's Room Store</sub></td>
  </tr>
</table>

## Features

| Feature | Current implementation |
|---|---|
| Rendering | Blink layout and painting from Cobalt 27, CPU raster into a GPU texture |
| JavaScript | V8 interpreter and baseline JIT, with the Maglev and TurboFan optimizing compilers off |
| Tabs | Up to 8 tabs with thumbnails, per-tab history, scroll position and form fields |
| Address bar | URL or search input with the system keyboard (SceImeDialog) |
| Search | Google, Bing, DuckDuckGo or Ecosia from the address bar and the new tab page |
| History and favorites | Saved on the memory card, with most visited sites on the new tab page |
| Downloads | libcurl downloader into `ux0:data/vitabrowser/downloads` |
| Ad and tracker blocking | Built-in host list (207 domains) plus an optional user list |
| Lite mode | Optional rewrite to light versions of search and news sites |
| JavaScript switch | Optional, turns JavaScript off for every page |
| Dialogs | Native `alert`, `confirm`, `prompt`, dropdown lists and find in page |
| Page tools | Zoom, desktop site, QR code of the current address, reopen closed tab |
| Media | Audio output, H.264 and AAC through Media Source Extensions on the hardware decoders |
| Microphone | Starboard microphone on SceAudioIn |
| Languages | Portuguese (Brazil) and English interface |
| Crash recovery | After a crash, the next start opens a new tab on the start page instead of the page that crashed |
| Out-of-memory notice | A page that fills the memory is stopped and replaced by a notice with a "Try again" button, instead of closing the browser |
| Current Google | Google sites receive a Chrome for Android identity and serve their current pages |

## Browser Interface

The interface is drawn by Cobaltium itself, not by Chromium. Chromium renders the page into an off-screen texture; every frame the GPU thread composes that texture with the browser chrome.

| Element | Description |
|---|---|
| Top bar | Back, forward, reload, address and tab counter, always over the page |
| Loading bar | Progress of the current navigation |
| Cursor | Optional pointer moved with the left stick |
| Tab menu (START) | Grid of tab cards with thumbnails, toolbar, and sections for history, favorites, downloads and settings |
| New tab page | Search box and tiles of favorite and most visited sites |
| Button hints | PlayStation-style glyphs at the bottom of the screen (toggle with SELECT) |

The tab menu is animated on the GPU from a single CPU-drawn texture: the page shrinks into its card when the menu opens, the chosen tab grows back to full screen when it closes, the focus frame glides between cards and sections slide in from the side. Animations run at about 29 fps in Vita3K and never redraw the CPU canvas per frame.

<details>
<summary><b>Interface implementation details</b></summary>

- The UI font, PS button glyphs and Material Symbols icons are rasterised at build time into C headers (`ui_font35.h`, `ui_glyphs35.h`, `ui_icons35.h`) by the generators in `tools/`.
- Tab thumbnails are read back from the page texture when the GPU allows it and stored as RGBA files per slot.
- When a tab is chosen, the page state is saved, the URL is loaded, and after `DidStopLoading` the scroll position and form fields are restored.
- The UI keeps presenting frames while Chromium is idle, so the menu and cursor stay responsive on a page that is still loading.
- Source: [stage35_ui.inc](src/cobaltium/stage35_ui.inc), [stage35_menuanim.inc](src/cobaltium/stage35_menuanim.inc), [stage35_pages.inc](src/cobaltium/stage35_pages.inc), [stage35_dialogs.inc](src/cobaltium/stage35_dialogs.inc).

</details>

## Privacy and Lightweight Browsing

| Option | Default | Behavior |
|---|---|---|
| Ad and tracker blocking | On | Requests to listed hosts and their subdomains are refused in the network layer, before any connection |
| User block list | Optional | Extra host names, one per line, from `ux0:data/vitabrowser/adblock.txt` |
| Reduced motion | Always | Pages receive `prefers-reduced-motion: reduce` |
| Image size | Always | Decoded image memory is capped to suit the 960x544 screen |
| Lite mode | Off | Search goes to DuckDuckGo Lite and known heavy sites are sent to their light versions |
| JavaScript | On | Can be turned off; search then also uses DuckDuckGo Lite |
| Identity | PlayStation 4 | The browser can present itself as a PS4 or as a PS Vita; Google sites always see Chrome for Android |
| WebGL | Off | `getContext("webgl")` returns `null`, so pages fall back to 2D; a failed WebGL context crashed the browser |
| Clear data | On demand | History, cookies, downloads list, or a full reset |

## Controls

| Button | On a page | In the tab menu |
|---|---|---|
| START | Open the tab menu | Back to the page |
| D-pad | Move between links and fields (spatial navigation) | Move the focus |
| Left stick | Move the cursor | |
| Cross | Click | Open |
| Right stick / touch drag | Scroll | |
| Touch tap | Click | Choose |
| Circle | Back | Back to the page |
| L | Back | Previous section |
| R | Forward | Next section |
| Square | Reload | Close the selected tab |
| Triangle | Keyboard in a text field, otherwise address bar | Address bar |
| SELECT | Show or hide the button hints | |

## Installation

1. Install [kubridge](https://github.com/bythos14/kubridge): copy `kubridge.skprx` to `ur0:tai/` and add it under `*KERNEL` in `ur0:tai/config.txt`, then reboot.
2. Install `Cobaltium.vpk` with VitaShell.
3. Open Cobaltium from the LiveArea. The first start compiles and caches GPU shaders, so it takes longer than the next ones.

The package asks the system for the extended memory budget (`ATTRIBUTE2=12` in `param.sfo`, about 365 MB of user RAM instead of 256 MB). Install new versions as a full VPK, so the updated `param.sfo` is applied.

| Item | Value |
|---|---|
| Title ID | `VTBR00001` |
| Package size | ~45 MB (most of it is Cobalt) |
| Data folder | `ux0:data/vitabrowser/` |
| Required plugin | kubridge |

## Architecture

```
┌───────────────────────────────────────────────────────────────┐
│ eboot.bin (Cobaltium)                                         │
│                                                               │
│  Browser UI ─── tabs, menu, dialogs, input, GPU composition   │
│      │                                                        │
│  Starboard 18 ─ window/EGL, audio sink, player, mic, storage  │
│      │                                                        │
│  Linux ABI ──── musl-compatible threads, files, sockets,      │
│      │          epoll/eventfd, mmap arena, signals, DNS       │
│      │                                                        │
│  Loader ─────── maps libcobalt.so, relocates, resolves        │
│                 imports, runs constructors, applies patches   │
└──────────────┬────────────────────────────────────────────────┘
               │ calls into
┌──────────────▼────────────────────────────────────────────────┐
│ libcobalt.so (Google Cobalt 27: Chromium content, Blink, V8)  │
└───────────────────────────────────────────────────────────────┘
       vitaGL (GXM) · SceNet · SceAudio · SceAvcdec · kubridge
```

| Component | Responsibility | Source |
|---|---|---|
| Loader and start-up | Load the image, resolve imports, constructors, start event | [probe.c](src/cobaltium/probe.c), [stage34_start.inc](src/cobaltium/stage34_start.inc) |
| Virtual memory | mmap/mprotect/munmap arena with page states and spill blocks | [musl_vm33.c](src/cobaltium/musl_vm33.c) |
| Threads and locks | pthreads with bounded stacks, futex-style pooled locks | [musl_pthread34.c](src/cobaltium/musl_pthread34.c), [vb_locks35.inc](src/cobaltium/vb_locks35.inc) |
| Files | POSIX file API over SceIo, app0 and ux0 paths | [musl_fs34.c](src/cobaltium/musl_fs34.c), [musl_io34.c](src/cobaltium/musl_io34.c) |
| Network | Sockets, non-blocking I/O, DNS, ad blocking | [musl_net35.c](src/cobaltium/musl_net35.c), [src/compat](src/compat) |
| Event loop | epoll and eventfd for Chromium's message pumps | [eventfd_epoll35.c](src/cobaltium/eventfd_epoll35.c) |
| Graphics | Starboard window, EGL and GLES tables over vitaGL | [sb_graphics35.c](src/cobaltium/sb_graphics35.c), [sb_gl_tables35.c](src/cobaltium/sb_gl_tables35.c) |
| Audio | Starboard audio sink on SceAudio | [sb_audio35.c](src/cobaltium/sb_audio35.c) |
| Video | Starboard player on SceAvcdec and SceAudiodec | [sb_player35.c](src/cobaltium/sb_player35.c), [sb_media35.c](src/cobaltium/sb_media35.c) |
| Storage | Cookies and local storage records | [sb_storage35.c](src/cobaltium/sb_storage35.c) |
| Browser UI | Interface, settings, history, downloads | [stage35_ui.inc](src/cobaltium/stage35_ui.inc) and the other `stage35_*.inc` files |

The `stage` names in the sources come from the bring-up history: each stage added one part of the platform and was validated on its own before the next one. `src/compat` keeps the earlier stages that the browser still uses, under their original names.

## Loading Cobalt on the Vita

`libcobalt.so` is a 64 MB ARM32 ELF built for Linux. The loader:

1. Reserves a 64 MiB block for the image and maps its segments.
2. Applies about 139,000 relocations and checks that none is left unresolved.
3. Resolves 271 external imports (246 unique symbols) to Cobaltium's own implementations: libc, libm, pthreads, sockets, EGL/GLES and Starboard.
4. Makes the text segment read-execute with kubridge (`kuKernelMemProtect`) and flushes the caches.
5. Runs the image's C++ static constructors one by one, with logging and timing.
6. Applies the [binary patches](#binary-patches), each one verified against the expected instructions first.
7. Sends Starboard's start event to Cobalt's event handler, which starts the browser.

<details>
<summary><b>Loader details</b></summary>

- Imports with no Vita equivalent are mapped to explicit implementations that return the errors Linux would, never to stubs that report success.
- The image keeps W^X: data pages can become read-only (V8 freezes its flags block), but text pages are never writable and data pages are never executable.
- `STAGE2_CHECK total=139262 internal=138991 external=271 unique=246 bad=0` in the log confirms a complete link.
- Source: [probe.c](src/cobaltium/probe.c), [stage32_ctors.inc](src/cobaltium/stage32_ctors.inc), [stage34_start.inc](src/cobaltium/stage34_start.inc).

</details>

## POSIX and Linux ABI Layer

Cobalt is built against musl on ARM Linux, so every structure that crosses the boundary (`struct stat`, `sockaddr`, `epoll_event`, `timespec`, errno values, `fcntl` flags) is translated between the musl ABI and the Vita's newlib and Sce APIs.

| Area | Implementation |
|---|---|
| errno | Linux numbers returned through musl's `__errno_location`, translated from newlib |
| Time | `clock_gettime` with monotonic and real-time clocks |
| Files | open/read/write/stat and directory iteration over SceIo, with `app0:` read-only |
| Sockets | SceNet sockets with non-blocking mode, socket options, `shutdown` and DNS resolution |
| epoll / eventfd | Chromium's message pumps wait on emulated epoll sets that combine sockets and eventfds |
| fcntl | `O_NONBLOCK`, `FD_CLOEXEC` and descriptor flags on one unified descriptor table |
| Signals and scheduling | Signal masks and scheduler calls answered with Linux semantics |
| Process | `getpid`, `gettid`, resource limits and process queries |

## Memory Model

A retail Vita gives an application about 256 MB of user RAM, or about 365 MB in the extended memory mode that Cobaltium requests (v0.17). Cobaltium divides it at start-up:

| Region | Size on a retail Vita | Use |
|---|---:|---|
| libcobalt image | 64 MiB | Code and data of Cobalt |
| VM arena | ~206 MiB (~98 MiB before v0.17) | Every `mmap` from Chromium: PartitionAlloc, V8 heap, shared memory |
| vitaGL pools | 16 MiB RAM + 64 MiB CDRAM | Textures, framebuffers, GPU memory |
| Thread stacks | ~22 MiB | Up to ~33 threads with 512-768 KiB stacks |
| Free reserve | ~12 MiB | newlib heap growth, system modules, spill blocks |

The **VM arena** is one physically backed memblock aligned to 2 MiB. A page table inside Cobaltium tracks each 4 KiB page (free, mapped, and its protection), so Chromium's `mmap`, `mprotect`, `munmap` and `madvise` behave as on Linux. Protection changes go through kubridge, and V8's JIT pages may be mapped read-write-execute inside the arena only.

Small requests are placed from the top of the arena and 2 MiB requests from the bottom, so PartitionAlloc's 2 MiB super pages are not split by small mappings. When the arena still has no free run for a request, the request gets its own **spill block** from the free reserve while at least 5 MiB of user RAM stay free (v0.14).

When the arena is 70% used, or a request had to fail or spill, Starboard's low-memory event is sent so Chromium purges its caches and runs a V8 garbage collection.

When the page goes past 88% of the arena, or the arena already had to spill, Cobaltium stops the page before an allocation can fail (v0.17). It loads a small notice in its place, keeps the tab's address and offers "Try again". Only the active tab holds a live page; inactive tabs keep only their address and a thumbnail, so the page itself is the memory to give back.

The arena size is what is free above a fixed reserve, up to 240 MiB. If the system refuses one memblock that large, the size steps down by 16 MiB until it is accepted.

<details>
<summary><b>Memory implementation details</b></summary>

- Shared memory (`/dev/shm`) mappings of the same file and offset return the same pages, reference counted, because the Vita has no second virtual view of a memblock that Chromium could use.
- Read-only mappings of files in `app0:` (ICU data, the resource pack) are shared between views.
- Unmapped arena pages stay readable and writable instead of `PROT_NONE`, because in Vita3K a host access to a no-access guest page hangs the emulator.
- Spill blocks are `USER_RW` memblocks, never executable and never `PROT_NONE`; a block is freed when all its pages are unmapped (at most 16 blocks and 24 MiB).
- The watchdog log prints mapped pages, failures, spill counts and free memory every 10 seconds.
- Source: [musl_vm33.c](src/cobaltium/musl_vm33.c), [stage35_dog.inc](src/cobaltium/stage35_dog.inc).

</details>

## Threads and Kernel Objects

| Limit | Handling |
|---|---|
| Thread stacks | Chromium asks for 2 MiB stacks; Cobaltium caps them to 512-768 KiB, which a retail Vita can afford for ~33 threads |
| Main browser thread | Created through newlib's pthreads so its TLS and locks match the rest of the C library |
| Kernel semaphores | The system refuses new semaphores past ~2,000. Mutexes and condition variables use a small pool of kernel objects keyed by address, like futexes, instead of one semaphore each |
| Thread IDs | `gettid` returns kernel thread IDs with the reserved bit masked so Chromium's checks accept them |

The semaphore limit was the cause of the frozen start-up animation on retail hardware: past the limit `pthread_cond_init` failed and Chromium's waits returned at once with the lock still held. Vita3K has no such limit, so `-DVB_SEMA_LIMIT=1950` reproduces it in the emulator.

## Graphics

| Part | Implementation |
|---|---|
| GL library | [vitaGL](https://github.com/Rinnegatamante/vitaGL) with local additions (`third_party/vitaGL/UPSTREAM_COMMIT.txt`) |
| EGL / GLES entry points | Generated tables map Chromium's 246 GLES names to vitaGL or to Cobaltium's own functions |
| Chromium GL | ANGLE on the GLES/EGL backend (`--use-angle=gles-egl`), one context on one window |
| Raster | CPU raster by default (GPU raster scrolled at 2-3 fps in testing), one raster thread |
| Composition | The page is drawn into an FBO; the browser UI composes it with the interface every frame |
| Shader cache | Compiled shaders cached in `ux0:data/vitabrowser/shader_cache` |
| Screen | 960x544, 32-bit |

## Media, Audio and Input

| Part | Implementation |
|---|---|
| Audio sink | Starboard audio sink on one SceAudio port, float and S16 input, ~340 ms buffer |
| Video | H.264 through Media Source Extensions on the hardware decoder (SceAvcdec), decoded to a texture |
| Audio codecs | AAC-LC on SceAudiodec |
| Microphone | Starboard microphone on SceAudioIn |
| Keyboard | SceImeDialog for text fields and the address bar |
| Touch | Front panel taps and drags converted to pointer and scroll events |
| Controller | Buttons and sticks handled by the browser UI, not sent to the page as a gamepad |

## Binary Patches

A few behaviours of the prebuilt Cobalt binary cannot be changed through its interfaces. Cobaltium patches them in memory after loading. Every patch first checks the exact instructions it expects and logs whether it was applied; on a different binary it does nothing.

| Patch | Reason |
|---|---|
| Start URL | Cobalt's built-in start page (`youtube.com/tv`) is replaced by the browser's own start page |
| Popup windows | `window.open` and `target=_blank` open in the same tab, because the Vita has one window |
| Popup widgets | Native popup widgets would create a second window; dropdowns use Cobaltium's own picker instead |
| V8 cache flush | V8's Linux `cacheflush` system call is replaced by a kubridge cache flush |
| Shared memory tracker | A memory-infra check that cannot hold without mirrored mappings is skipped |
| GL debug | A debug-output path that vitaGL does not implement is turned into a no-op, both when a GL decoder starts and when it is destroyed |
| V8 flag freeze | V8's read-only freeze of its flag page is accepted without re-protecting the image page through kubridge |
| NEON (emulator only) | 64-bit saturating NEON forms and `vraddhn` are replaced only when a start-up self-test shows the CPU computes them wrongly (Vita3K); a retail Vita is left unchanged |

Source: [stage35_shm_tracker_patch.inc](src/cobaltium/stage35_shm_tracker_patch.inc), [stage35_jit.inc](src/cobaltium/stage35_jit.inc), [stage35_neon64_patch.inc](src/cobaltium/stage35_neon64_patch.inc), [stage35_cmdline.inc](src/cobaltium/stage35_cmdline.inc).

## Chromium Configuration

Cobaltium starts Chromium in single-process mode with switches chosen for the Vita's memory and CPU:

| Switch | Purpose |
|---|---|
| `--single-process --no-zygote --no-sandbox` | One process, as the Vita allows |
| `--enable-low-end-device-mode` | Chromium's low-memory policies |
| `--js-flags=--no-maglev --no-turbofan --optimize-for-size --max-old-space-size=48 ...` | Smaller V8 heap, baseline JIT only |
| `--max-decoded-image-size-mb=1` | Cap decoded image memory |
| `--force-prefers-reduced-motion` | Fewer page animations |
| `--num-raster-threads=1` | One raster worker |
| `--force-gpu-mem-available-mb=32` | GPU memory budget matched to vitaGL's pools |
| `--enable-spatial-navigation` | D-pad navigation between links and fields |
| `--hide-scrollbars` | More room on a small screen |

The full command line is printed to the log at every start (`CMDLINE argv[...]`).

## Building

Requirements: Docker (for the official `vitasdk/vitasdk` image) and Python 3.

1. Get the matching Cobalt Evergreen package `cobalt_evergreen_7.20.2_arm-hardfp_sbversion-18_release.crx`. It is Google's binary and is not part of this repository.
2. Extract the runtime. The script checks the CRX hash and writes `runtime/`:

   ```sh
   python scripts/prepare_runtime.py path/to/cobalt_evergreen_7.20.2_arm-hardfp_sbversion-18_release.crx
   ```

3. Build vitaGL and the VPK:

   ```sh
   sh scripts/build.sh
   ```

   The result is `build/Cobaltium.vpk`.

| Build option | Effect |
|---|---|
| `-DVB_DIAG=1` | Verbose diagnostics in the log |
| `-DVB_HW_BALLAST=1` | Vita3K only: hold the RAM a retail Vita does not have, to test real memory budgets |
| `-DVB_SEMA_LIMIT=1950` | Vita3K only: refuse semaphores like a retail Vita |
| `-DVB_KUBRIDGE_EXC=ON` (CMake option) | Register kubridge exception handlers around constructors (hardware only) |

Extra compiler flags are passed as the first argument of `build.sh`, for example `sh scripts/build.sh "-DVB_DIAG=1"`.

## Project Layout

```
assets/livearea/          LiveArea images and template
assets/content/fonts/     fonts packed into the VPK
src/cobaltium/            the browser: loader, Starboard, POSIX layer, UI
src/compat/               ABI pieces from earlier bring-up stages
src/compat/starboard18/   Starboard 18 headers from Cobalt
third_party/vitaGL/       vitaGL source with local changes
scripts/                  runtime extraction and build
tools/                    generators for fonts, icons and GL tables,
                          reverse-engineering helpers, Vita3K runner
runtime/                  created by prepare_runtime.py (not in git)
```

## Data and Persistence

| Path | Content |
|---|---|
| `ux0:data/vitabrowser/settings35.txt` | Settings |
| `ux0:data/vitabrowser/tabs35.txt` and `tabs35/` | Open tabs, page state and thumbnails |
| `ux0:data/vitabrowser/history35.txt` | History |
| `ux0:data/vitabrowser/favorites35.txt` | Favorites |
| `ux0:data/vitabrowser/downloads/` | Downloaded files |
| `ux0:data/vitabrowser/adblock.txt` | Optional user block list |
| `ux0:data/vitabrowser/cobalt27/` | Cookies, local storage and Chromium's own data |
| `ux0:data/vitabrowser/shader_cache/` | Compiled GPU shaders |
| `ux0:data/vitabrowser/boot35.txt` | Time of the last start, used to detect a crash in the previous session |

## Validation and Troubleshooting

Logs are written to `ux0:data/vitabrowser/`:

| File | Content |
|---|---|
| `chromium27_stage35.log` | Loader, start-up, patches, command line |
| `chromium27_stage35_ui.log` | Navigation, load times, tabs, menu, memory events |
| `chromium27_stage35_dog.log` | Watchdog every 10 s: memory, threads, failures |
| `threads35.log` | Thread creation and stack sizes |
| `kobj.log` | Kernel semaphore and lock statistics |

If the browser crashes, the system writes a core dump to `ux0:data/psp2core-*.psp2dmp`. Together with the logs, it shows which part failed. When reporting a problem, include the site address, the logs and the dump.

Cobaltium is tested both in Vita3K and on a retail PS Vita. Results in the emulator are not taken as proof for hardware: Vita3K has more user RAM, no semaphore limit and different timing, so the hardware simulation flags above are used to narrow the gap.

## Current Status and Limitations

| Area | Status |
|---|---|
| Start-up on retail hardware | Working |
| Search and simple sites | Working; page loads take several seconds to over a minute |
| Heavy sites | Load in the larger memory budget; a page that still fills it is stopped with a notice (v0.17, retail validation pending) |
| WebGL | Not supported; pages see no WebGL context |
| Video | Working in Vita3K; retail validation pending |
| Bot checks (for example Cloudflare) | May not complete |
| Multiple windows | Not supported; new windows open in the same tab |
| Extensions, sync, accounts | Not supported |

## Credits

### Foundations

- [Cobalt](https://developers.google.com/youtube/cobalt/docs/overview) and [Chromium](https://www.chromium.org) by Google
- [vitaGL](https://github.com/Rinnegatamante/vitaGL) by Rinnegatamante
- [kubridge](https://github.com/bythos14/kubridge) by bythos14
- [VitaSDK](https://vitasdk.org)

### Cobaltium Development

- [Wolff's Room](https://github.com/WolffsRoom)
- Parts adapted from [YouTube On Vita](https://github.com/WolffsRoom/YouTubeOnVita)

See [LICENSES.md](LICENSES.md) for third-party licenses.

---

<div align="center" style="background-color: #000000; border: 2px solid #ffffff; border-radius: 12px; padding: 20px; color: #ffffff;">

  <a href="https://wolffsroom.github.io/WolffsRoomSite/">
    <img src="https://github.com/user-attachments/assets/57c4ecdc-c759-41d9-9105-6c10487aad6b" alt="Wolff's Room" width="140">
  </a>

  <p>
    <b>Wolff's Room</b>
  </p>

</div>
