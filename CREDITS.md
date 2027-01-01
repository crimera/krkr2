# Credits

This repository is based on [2468785842/krkr2](https://github.com/2468785842/krkr2)
(MIT) and keeps its history. The engine descends from KiriKiri 2 / KiriKiri Z;
see [licenses/krkrz.txt](licenses/krkrz.txt).

## Hxv4 archive support

`cpp/core/archive/xp3/Hxv4.*` and `tools/hxv4/make_key.py` build on the work of
these projects. Thank you to their authors.

| Project | Licence | Used for |
|---|---|---|
| [capacitor1/xp3hxv4](https://github.com/capacitor1/xp3hxv4) | GPL-3.0 | `src/common/xp3_inspect.py` is the basis of the key program interpreter, its operation names and addresses, the filter setup and the table layout |
| [hktkqj/cxdec-hxv4-static-analysis](https://github.com/hktkqj/cxdec-hxv4-static-analysis) | none stated | Format documentation: name hashing and the runtime read path |
| [Madao-1639/MashiroiroSymphonyFHD_Retranslation_Patch](https://github.com/Madao-1639/MashiroiroSymphonyFHD_Retranslation_Patch) | none stated | Format notes (`doc/hxv4.md`) |
| [crskycode/GARbro](https://github.com/crskycode/GARbro) | MIT, (C) morkt | `HxCrypt.cs`, consulted for the filter scheme |

These files are covered by the GPL-3.0 ([licenses/GPL-3.0.txt](licenses/GPL-3.0.txt)).

No game keys or game data are included.

## Video player

`cpp/core/movie/ffmpeg` contains code from XBMC / Kodi, (C) 2005-2013 Team XBMC.
`Geometry.h` and `RenderFormats.h` are GPL-2.0-or-later.

A build that includes the GPL files above is covered by the GPL as a whole.
