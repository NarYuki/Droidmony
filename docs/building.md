# Building

Done on a Mac so far; the scripts use nothing of macOS on purpose, but Linux is untested.

**Needed:** clang, LLVM's linker (Rust's `rust-lld` or the NDK's `ld.lld`), `glslangValidator`, Python 3, JDK 21, the Android SDK (platform 37) and NDK, Docker. For Mesa also meson, ninja, bison 3 (macOS' own is too old), flex, and Python 3.10 or later with mako and pyyaml (without them meson says that Python itself is missing). Paths that differ go into `local.env` (not in git), see the head of `tools/env.sh`.

Once:

1. `sh tools/sysroot.sh` puts the headers for HarmonyOS' side into `build/sysroot`.
2. `MESA=GIT_CHECKOUT sh drivers/mesa/mesa.sh` builds Turnip and OpenGL ES (`build/vulkan.tu.so`, `build/gles`). The commit is named in the script.
3. The security chip: put `libcrypto_openssl.z.so`, `libsec_shared.z.so`, `libutils.z.so`, `libc++.so`, `libbegetutil.z.so`, `libhilog.so` and `ld-musl-aarch64.so.1` of your own firmware into `build/sysroot/firmware`. They are only linked against. Then `sh chip/build.sh` fetches OpenHarmony's sources and builds `build/chip`. The sources are those of the branch `master`, so the patch may need care one day; `REF=` names another branch.

Then:

* `sh build.sh all` builds runtime, drivers, Android's side and the app, runs the tests, and leaves `build/droidmony.apk`.
* `sh build.sh` is enough when only `app/`, `shared/`, `overlay/` or `tools/` changed.

**The key.** The first build makes `build/debug.jks`, or `DROIDMONY_KEY` names one. Android accepts an update only with the same key; with another one the app has to be removed first, and every container goes with it.

## Tests
* `./gradlew :shared:jvmTest` (part of `build.sh`). `DROIDMONY_SIGNER=hap-sign-tool.jar` also checks signed HAPs with OpenHarmony's own tool, `DROIDMONY_HAP=FILE` with a real package.
* `sh tools/try.sh UPDATE.zip DIR` makes a HarmonyOS out of an update package on the computer, with the code that runs on the phone.
* `sh tools/licenses.sh` after changing a dependency: is every library on the app's page of licences?
* `tests/` holds small programs for the runtime, each with its use in its head.

## Folders
| Folder | What |
|---|---|
| `app/` | the Android app: pages, the screen HarmonyOS runs in, recovery |
| `shared/` | the app's logic without Android (firmware, containers, HAP signing), with tests |
| `native/` | Android's side of screen, sound, video, camera and terminal; reader of firmware images |
| `runtime/` | the kernel's parts: system calls, binder, paths, devices, network |
| `drivers/` | HarmonyOS' side of the hardware, and the patch for Mesa |
| `protocol/` | what `native/` and `drivers/` say to each other |
| `chip/` | the security chip as software |
| `overlay/` | files laid over a firmware's |
