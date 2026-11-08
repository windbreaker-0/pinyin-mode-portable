# Third-party source

This project is a local adaptation of [ImeModePersistence](https://github.com/mangokingTW/ImeModePersistence), by Mango Yen, licensed under MIT.

Pinned upstream commit: `3a6d311496c2961c69b0c8389bebc58242c2f197`.

The following files are copied unchanged under `third_party/ime_mode_persistence/`:

- `ime_state.cpp`
- `ime_state.h`
- `ime_interop.h`
- `LICENSE`

`src/interop.cpp` adapts the upstream cross-process IME messaging implementation. The local application entry point, explicit Ctrl+Space intent policy, exact-zero Pinyin English handling, diagnostic probe, tests, and watchdog scripts were developed for this adaptation.

The original MIT copyright and license notice are retained in the root `LICENSE` and the third-party directory. This project does not claim to be an official Microsoft or upstream release.
