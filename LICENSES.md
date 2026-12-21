# Licenses

Cobaltium's own source code (src/cobaltium, src/compat, scripts, tools) is by Wolff's Room.

Third-party parts kept in this repository:

| Part | Where | License |
|---|---|---|
| vitaGL (commit 788c61d, with local changes listed in `third_party/vitaGL/UPSTREAM_COMMIT.txt`) | `third_party/vitaGL` | LGPL-3.0 (`COPYING.LESSER`) |
| Starboard 18 headers from Cobalt | `src/compat/starboard18` | Apache-2.0 |
| Fonts (Roboto, Noto, Droid, Coming Soon...) | `assets/content/fonts` | Apache-2.0 / SIL OFL, see `LICENSES.txt` there |
| Material Symbols icons, rasterised into `src/cobaltium/ui_icons35.h` | `third_party/material-symbols-LICENSE` | Apache-2.0 |

Not included, and not redistributable here: Google's Cobalt Evergreen package
(`libcobalt.so`, `icudtl.dat`, `cobalt_shell.pak`, CA certificates).
`scripts/prepare_runtime.py` extracts them from a CRX you obtain yourself.
