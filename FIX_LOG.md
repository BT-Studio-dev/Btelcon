# Fix Log

Audit of every update imported into this repository (`BT-Studio-dev/Btelcon`), branch `arena/407d2322-btelcon`.

- **Source:** [`BT-Studio-dev/deleted-wrong-`](https://github.com/BT-Studio-dev/deleted-wrong-), branch [`arena/aba32e6d-btelcon`](https://github.com/BT-Studio-dev/deleted-wrong-/tree/arena/aba32e6d-btelcon), tip commit [`858f01f03dcb5c96a79d9890e8e5ae9098f3bef6`](https://github.com/BT-Studio-dev/deleted-wrong-/commit/858f01f03dcb5c96a79d9890e8e5ae9098f3bef6) ("Add 'arena/aba32e6d-btelcon' branch to workflow")
- **Date:** 2027-01-01
- **How:** the source branch was merged in with `--allow-unrelated-histories`, so all 38 source commits (and their authorship) are preserved in this repository's history. The only merge conflict was `README.md` (add/add); it was resolved to the source branch's full README.

## What was imported

- The complete tree of `arena/aba32e6d-btelcon` at `858f01f`: **1,235 files** (C++ game client in `src/` + `include/`, launcher in `launcher/`, Android app in `android/`, website in `website/`, CI workflows in `.github/workflows/`, docs, tests and tools).
- `deleted-wrong-/main` was also checked: its tree is **identical** to `arena/aba32e6d-btelcon` (main is the merge of that branch, PR #2), so nothing exists on source `main` that is missing here.

## Changes made on top of the imported tip

Only three files differ from the source tip tree — everything else is byte-identical to `858f01f`:

| File | Change |
| --- | --- |
| `.github/workflows/android.yml` | Push trigger branch renamed `arena/aba32e6d-btelcon` → `arena/407d2322-btelcon` (this branch), keeping `main`. Without this the Android CI would never run from this branch. |
| `FIX_LOG.md` | This file (new). |
| `README.md` | Appended a "Fix log" section at the end linking here. No other content changed. |

## Checks run

All checks below were run against the imported tree in this repository on 2027-01-01:

1. **Tree identity vs source tip** — `git diff <source-tip>` shows only the three files in the table above. ✅
2. **Source `main` vs source branch** — no tree differences, so no update on source `main` was missed. ✅
3. **Workflow YAML** — all 8 workflow files in `.github/workflows/` parse as valid YAML (`android`, `discord`, `linux`, `macos`, `release-linux`, `vulkan`, `win32`, `windows`). ✅
4. **JSON files** — all 23 tracked `*.json` files parse (including `version.json`, both `package.json`/`package-lock.json`, `CMakePresets.json`). ✅
5. **Website build** — `npm ci && npm run build` in `website/` (`tsc --noEmit && vite build`): **passed**. This covers the website updates: light/OLED themes (`f946719`), light 4K wallpaper (`94b9e1c`), ambient music track (`ff404b0`), looping music + 70% volume (`297b3aa`), website metadata/branding (`7c4350c`, `64a99f4`). ✅
6. **Launcher UI build** — `npm ci && npm run build` in `launcher/ui/` (`tsc --noEmit && vite build`, single-file output): **passed**. This covers the launcher UI updates: Show-more paging UI (`18b1443`), short-screen height (`dfeed94`), removed minimize/close buttons (`12226c0`). ✅
7. **CMake file references** — every local source path named in the `CMakeLists.txt` files (456 files) exists. The single apparent miss, `tools/terrain/aquifer_oracle.java`, is only mentioned in a comment in `tests/CMakeLists.txt`; it is not a build input. ✅
8. **Local includes** — every `#include "falcon/..."` resolves under `include/`, except `falcon/version.hpp`, which CMake generates at configure time from `include/falcon/version.hpp.in` (`CMakeLists.txt`, `configure_file`). Expected, not a missing file. ✅
9. **Standalone C++ compile** — `g++ -std=c++20 -O1 tools/make_blob.cpp` compiles and runs (this is the same first step the Android CI performs before configuring). ✅
10. **Key-fix markers at tip** — spot-checked in the tree: `ModsTask` queue + `shadersSearchGeneration_` + offset paging in `launcher/src/app.cpp`/`app.hpp` and `ModsPage.tsx`/`ShadersPage.tsx` (`18b1443`); music `loop` + `useState(70)` volume in `website/src/MusicToggle.tsx` (`297b3aa`); `ThemeToggle.tsx` (`f946719`); `website/public/wallpaper-light-4k.jpg` (`94b9e1c`); `project(Btelcon` in `CMakeLists.txt` and `website/public/btelcon.png` (`64a99f4`); hidden system navigation in `LauncherActivity.java` (`89132e2`); `"protocol_version": 778` in `version.json` (`16d7969`). ✅
11. **Stale branch references** — repo-wide search for `aba32e6d` / `deleted-wrong` after the workflow fix: none left in the imported files (the only remaining mentions are this log's source links). ✅
12. **Secrets scan** — no `.env`, keystore, private key or credential files in the tree. The only `*.pem` is `certs/cacert.pem`, the public CA bundle the build embeds on purpose; signing keys are git-ignored and supplied to CI as secrets. ✅

### Not verified here (honest limits)

- **Full C++ build / native tests:** not run. A CMake configure was attempted in this sandbox and stopped at GLFW's `wayland-scanner` check — this environment lacks the OpenGL/X11/Wayland development packages (it has no `cmake`/`ninja` either; both were pip-installed for the attempt). This is an environment limit, not a code failure: the imported GitHub workflows (`.github/workflows/windows.yml`, `linux.yml`, `macos.yml`, `android.yml`, `vulkan.yml`, shaderpack/win32) install their own dependencies and will do the full build and test suites on push. Run `cmake --preset release && cmake --build --preset check` on a machine with the deps from `docs/BUILDING.md` for the local equivalent. (Update below, same day: those workflows have now run on PR #1 — see "Final check results".)
- **Running the game/launcher/Android emulator:** not done here (needs a Minecraft installation and the Android SDK/emulator); the Android workflow's emulator step covers the launcher smoke test in CI.

## Findings left as-is (inherited from source, flagged not changed)

- `README.md` download links still point at the upstream Falcon releases (`github.com/itarqos5/Falcon/releases`). Left untouched: changing release URLs is an owner decision (point them at this repo's releases once they exist).
- `DIFF.md` is titled "Falcon vs Minecraft 26.3: what is missing" although the code port (`16d7969`) targets 26.4. The file was completely rewritten in that commit, so the 26.3 title appears to be its comparison baseline — left as written rather than silently retitled.
- Android application id is still `xyz.literaluu.falcon`. Intentional per `.github/workflows/android.yml` ("changing it would make a new app and separate its data") — do not rename casually.
- Comment in `tests/CMakeLists.txt` mentions `tools/terrain/aquifer_oracle.java`, which does not exist (only `noise_oracle.java` does). Comment-only, no build impact.

## Update-by-update audit (38 commits, oldest first)

Every commit on `arena/aba32e6d-btelcon` is in this repository's history via the merge, and its changes are in the tip tree unless a later commit below deliberately superseded them (e.g. branding passes). Grouped highlights: `c2296a3` is the big first import (offline profiles + Microsoft account beta); `89ccd84`–`4e4b7dd` are the Android packaging/CI fix series; `e0ff87a`–`054d6ad` are native-CI logging/test-expectation fixes; `0e4105a`–`7c4350c` are Btelcon branding, launcher and website fixes; `f946719`–`297b3aa` are the website theme/wallpaper/music updates; `16d7969` ports the upstream 26.4 C++ update (255 files) keeping the Btelcon hand merges and CI files; `18b1443` fixes launcher Show-more / empty mod & shader results / stuck busy states; `858f01f` added the old branch name to the Android workflow (renamed here, see above).

| # | Commit | Date | Update | Change size | Status |
| --- | --- | --- | --- | --- | --- |
| 1 | [47e566c](https://github.com/BT-Studio-dev/deleted-wrong-/commit/47e566ccf0c4aa4731dcc7cde1b8c9c41611c0d0) | 2026-12-31 | Initial commit | 1 file changed, 1 insertion(+) | Imported ✓ |
| 2 | [c2296a3](https://github.com/BT-Studio-dev/deleted-wrong-/commit/c2296a39f0a728926c3953bdb2625e9fdf99f8c5) | 2026-12-31 | Add offline profiles and Microsoft account beta | 1162 files changed, 283100 insertions(+), 1 deletion(-) | Imported ✓ |
| 3 | [89ccd84](https://github.com/BT-Studio-dev/deleted-wrong-/commit/89ccd84a58bf1b8cb6605f6efa156dd2fb1b2efc) | 2026-12-31 | Fix Android APK packaging on current SDK | 2 files changed, 20 insertions(+), 2 deletions(-) | Imported ✓ |
| 4 | [c442045](https://github.com/BT-Studio-dev/deleted-wrong-/commit/c44204528388c91a79e0130c0533f081493448e3) | 2026-12-31 | Surface Android packaging failures in CI | 1 file changed, 13 insertions(+) | Imported ✓ |
| 5 | [b676150](https://github.com/BT-Studio-dev/deleted-wrong-/commit/b676150e076fb2158d3cabfca8da0df92bf77102) | 2026-12-31 | Fix Android dark-mode API and stable SDK selection | 2 files changed, 9 insertions(+), 4 deletions(-) | Imported ✓ |
| 6 | [b1a7940](https://github.com/BT-Studio-dev/deleted-wrong-/commit/b1a7940c957a4b026fbcbda4822e974551099830) | 2026-12-31 | Diagnose Android APK verification failures | 1 file changed, 29 insertions(+), 9 deletions(-) | Imported ✓ |
| 7 | [93b7004](https://github.com/BT-Studio-dev/deleted-wrong-/commit/93b700402af7a29343bfab176eba2575eb6b8b39) | 2026-12-31 | Support current aapt2 APK badging output | 1 file changed, 5 insertions(+), 2 deletions(-) | Imported ✓ |
| 8 | [75e686d](https://github.com/BT-Studio-dev/deleted-wrong-/commit/75e686dfa3fb59f3b340c9c5423de628f0b5b54f) | 2026-12-31 | Set Android app display name | 2 files changed, 2 insertions(+), 1 deletion(-) | Imported ✓ |
| 9 | [4b4616d](https://github.com/BT-Studio-dev/deleted-wrong-/commit/4b4616d8813e4df81762f4c79c4e65ad4fbd2c5a) | 2026-12-31 | Update Android and website beta changes | 85 files changed, 1791 insertions(+), 726 deletions(-) | Imported ✓ |
| 10 | [8cecdda](https://github.com/BT-Studio-dev/deleted-wrong-/commit/8cecdda44792f2d0ecec8cde009001d5514d0455) | 2026-12-31 | Fix Android shader version placement | 1 file changed, 16 insertions(+), 3 deletions(-) | Imported ✓ |
| 11 | [4e4b7dd](https://github.com/BT-Studio-dev/deleted-wrong-/commit/4e4b7dd24e8248a369e1aad5028cbc2a07c8bb2f) | 2026-12-31 | Fix Android folder selection and download lifecycle | 15 files changed, 268 insertions(+), 19 deletions(-) | Imported ✓ |
| 12 | [e0ff87a](https://github.com/BT-Studio-dev/deleted-wrong-/commit/e0ff87aa6a21d12c4c03f4ade24acc394ee7271e) | 2026-12-31 | Report native CI test failures | 1 file changed, 11 insertions(+) | Imported ✓ |
| 13 | [2339e21](https://github.com/BT-Studio-dev/deleted-wrong-/commit/2339e21e6553ed3d3c9780afbeeb9ecc3a833372) | 2026-12-31 | Use virtual display for native CI diagnostics | 1 file changed, 1 insertion(+), 1 deletion(-) | Imported ✓ |
| 14 | [38d7777](https://github.com/BT-Studio-dev/deleted-wrong-/commit/38d7777b8565a19e950d436f77705e6b14516886) | 2026-12-31 | Include complete native CI failure annotations | 1 file changed, 1 insertion(+), 1 deletion(-) | Imported ✓ |
| 15 | [7ccdfc7](https://github.com/BT-Studio-dev/deleted-wrong-/commit/7ccdfc7b707f364d98fad53cf63d8ce2d26784dd) | 2026-12-31 | Capture complete native CI test logs | 1 file changed, 10 insertions(+), 2 deletions(-) | Imported ✓ |
| 16 | [72e9085](https://github.com/BT-Studio-dev/deleted-wrong-/commit/72e908513c24f4d0ba7f6821ea28561ea11989a9) | 2026-12-31 | Emit complete native CI log chunks | 1 file changed, 2 insertions(+), 1 deletion(-) | Imported ✓ |
| 17 | [054d6ad](https://github.com/BT-Studio-dev/deleted-wrong-/commit/054d6ad5df0a18caf650b21225d39f53c0311342) | 2026-12-31 | Fix creative search test expectations | 2 files changed, 3 insertions(+), 21 deletions(-) | Imported ✓ |
| 18 | [0e4105a](https://github.com/BT-Studio-dev/deleted-wrong-/commit/0e4105a2102520b52e27fcf336c79dc26cc1f3e8) | 2027-01-01 | Add Steve fallback and default skin choices | 26 files changed, 224 insertions(+), 74 deletions(-) | Imported ✓ |
| 19 | [35ee4e5](https://github.com/BT-Studio-dev/deleted-wrong-/commit/35ee4e51a0ba4ad8617d40f8c55e68556ea724b2) | 2027-01-01 | Update Windows ping protocol regression | 1 file changed, 1 insertion(+), 1 deletion(-) | Imported ✓ |
| 20 | [376da14](https://github.com/BT-Studio-dev/deleted-wrong-/commit/376da143e73b9f01992b6cd09df3e62a91d4787a) | 2027-01-01 | Update visible Btelcon branding and release news | 6 files changed, 14 insertions(+), 14 deletions(-) | Imported ✓ |
| 21 | [62b9eb2](https://github.com/BT-Studio-dev/deleted-wrong-/commit/62b9eb2800fe42f092d0e758333913a645feff08) | 2027-01-01 | Update Android label verification for Btelcon | 1 file changed, 1 insertion(+), 1 deletion(-) | Imported ✓ |
| 22 | [2f24916](https://github.com/BT-Studio-dev/deleted-wrong-/commit/2f24916281cb0961f325e40468d1df2ac7ca4416) | 2027-01-01 | Update Btelcon Android CI | 6 files changed, 72 insertions(+), 34 deletions(-) | Imported ✓ |
| 23 | [8950220](https://github.com/BT-Studio-dev/deleted-wrong-/commit/8950220a2597ba3dfbcd58beb9bc8f7dc983fda5) | 2027-01-01 | Fix Android CI test signing | 3 files changed, 28 insertions(+), 19 deletions(-) | Imported ✓ |
| 24 | [4cf9d10](https://github.com/BT-Studio-dev/deleted-wrong-/commit/4cf9d1055b50c5543327ef2e340951c1f829b322) | 2027-01-01 | Fix Android icon verification | 1 file changed, 4 insertions(+), 1 deletion(-) | Imported ✓ |
| 25 | [758ba96](https://github.com/BT-Studio-dev/deleted-wrong-/commit/758ba96c6d686d5b46bb26c4f0234a452dfa532f) | 2027-01-01 | Rename visible launcher branding to Btelcon | 36 files changed, 165 insertions(+), 128 deletions(-) | Imported ✓ |
| 26 | [9014513](https://github.com/BT-Studio-dev/deleted-wrong-/commit/901451373540cd5b06b97d5b0d0ff89555b1f55f) | 2027-01-01 | Fix window controls and in-game shader layout | 12 files changed, 43 insertions(+), 34 deletions(-) | Imported ✓ |
| 27 | [12226c0](https://github.com/BT-Studio-dev/deleted-wrong-/commit/12226c05efa65c001f5c213ad49493b321e89ace) | 2027-01-01 | Remove launcher minimize and close buttons | 2 files changed, 14 insertions(+), 33 deletions(-) | Imported ✓ |
| 28 | [89132e2](https://github.com/BT-Studio-dev/deleted-wrong-/commit/89132e29d1d978cfee36a6e95f20e67e79f766ad) | 2027-01-01 | Hide Android system navigation in launcher | 1 file changed, 18 insertions(+) | Imported ✓ |
| 29 | [dfeed94](https://github.com/BT-Studio-dev/deleted-wrong-/commit/dfeed943b23beda40405935a7291b46ca1619483) | 2027-01-01 | Fix launcher height on short mobile screens | 2 files changed, 7 insertions(+), 2 deletions(-) | Imported ✓ |
| 30 | [7c4350c](https://github.com/BT-Studio-dev/deleted-wrong-/commit/7c4350c7e2b8c03c535c6580683c9673837b1f16) | 2027-01-01 | Fix website build metadata and Btelcon branding | 14 files changed, 72 insertions(+), 69 deletions(-) | Imported ✓ |
| 31 | [64a99f4](https://github.com/BT-Studio-dev/deleted-wrong-/commit/64a99f4a85b6c935e29a9412cd1a5c8054829d02) | 2027-01-01 | Use the real Btelcon name in the build file and add the Btelcon icon | 5 files changed, 7 insertions(+), 6 deletions(-) | Imported ✓ |
| 32 | [f946719](https://github.com/BT-Studio-dev/deleted-wrong-/commit/f94671904cbb81192da7cc928e8855a7e8ed6a1b) | 2027-01-01 | Add light and OLED themes with a theme switch | 6 files changed, 144 insertions(+), 7 deletions(-) | Imported ✓ |
| 33 | [94b9e1c](https://github.com/BT-Studio-dev/deleted-wrong-/commit/94b9e1cd5d0ef3a0bc60907d10eaf22803fb3581) | 2027-01-01 | Add a light 4K wallpaper to the site | 4 files changed, 19 insertions(+), 1 deletion(-) | Imported ✓ |
| 34 | [ff404b0](https://github.com/BT-Studio-dev/deleted-wrong-/commit/ff404b098be4498745308a7d1f9cf47a2f30859b) | 2027-01-01 | Add an opt-in 8-minute ambient track with the light wallpaper backdrop | 5 files changed, 211 insertions(+), 5 deletions(-) | Imported ✓ |
| 35 | [297b3aa](https://github.com/BT-Studio-dev/deleted-wrong-/commit/297b3aaf36daaebcd221be57eb5c4a297a5f5acc) | 2027-01-01 | Keep the music looping, add a 70% volume control and fix the backdrop layering | 3 files changed, 238 insertions(+), 67 deletions(-) | Imported ✓ |
| 36 | [16d7969](https://github.com/BT-Studio-dev/deleted-wrong-/commit/16d7969cf69ec59ccecbb48952190e2b84d0f59a) | 2027-01-01 | Port upstream 26.4 C++ update, keeping Btelcon hand merges and CI files | 255 files changed, 26686 insertions(+), 2032 deletions(-) | Imported ✓ |
| 37 | [18b1443](https://github.com/BT-Studio-dev/deleted-wrong-/commit/18b144312f2a55530c884e162dd8674627a413a9) | 2027-01-01 | Fix launcher Show more, empty mod/shader results and stuck busy states | 11 files changed, 238 insertions(+), 57 deletions(-) | Imported ✓ |
| 38 | [858f01f](https://github.com/BT-Studio-dev/deleted-wrong-/commit/858f01f03dcb5c96a79d9890e8e5ae9098f3bef6) | 2027-01-01 | Add 'arena/aba32e6d-btelcon' branch to workflow | 1 file changed, 1 insertion(+), 1 deletion(-) | Imported ✓ |

## PR check results — deleted-wrong- PR #2 (checked 2027-01-01 from the owner's screenshots + GitHub API)

PR #2 in `BT-Studio-dev/deleted-wrong-` ("Btelcon launcher fixes and Android workflow trigger", 37 commits) was **merged on 2027-01-01T15:33Z with red checks**. Every workflow failed at the **compile/build step**, on every platform:

| Workflow (deleted-wrong- run) | Duration | Failed step |
| --- | --- | --- |
| Btelcon Android, push `53152251275` (arm64-v8a, armeabi-v7a, x86_64) | 7m40s | `Build` (Configure and all earlier steps passed) |
| Btelcon Android, pull_request `53155717027` | 9m16s | `Build` (all 3 ABIs) |
| Linux, pull_request `53155717056` | 11m21s | `Build the client` |
| Windows, pull_request `53155717081` | 15m21s | `Build the client and the launcher` |
| macOS, pull_request `53155717153` | 15m27s | `Build the client` |

So the imported 26.4 port (`16d7969`) and/or launcher fix (`18b1443`) tree **does not compile as-is** — it was never green at the tip. The same code here in Btelcon fails the same way (runs `53162440148` / `53162450312` on this branch).

Raw step logs could not be downloaded from this sandbox (the log host is outside its egress allowlist; check annotations only said "exit code 1"). To make the compiler errors readable through the API — and to keep them visible in the GitHub UI — the build steps in `android.yml`, `linux.yml`, `macos.yml` and `windows.yml` now `tee` the build log and a `Report build errors` step (`if: failure()`, same pattern as the existing packaging/verification reporters) publishes the `error:` lines as `::error::` annotations.

### Fixes applied on this branch

1. **Register the 26.4 port's new sources in CMake (root cause of the link failures).** Port `16d7969` added 30 new `.cpp` files (dialog/sign/command-edit/debug screens, `game_session_f3/signs/stands`, `game_commands_world/compute/dialog`, world `sign`/`flat_settings`/`vanilla_world`/`feature_coral`/`structure_{mansion,monument,piece,temples,fortress}`, `discord_presence`, the D3D9 SM3 shader-translation files and `shader_translation_stub`) plus 3 test files — but did not touch `CMakeLists.txt` at all, so none of them were ever compiled while ported code already called them. Compared against upstream `itarqos5/Falcon`'s `CMakeLists.txt` (the port's source) and mirrored its registration for exactly the files that exist in this tree: `falcon_core`/`falcon_base` source lists, the `WIN32 AND FALCON_HAS_D3D9` block (7 SM3 sources + glslang/SPIRV-Cross fetch and link + `tools/sm3` executables, with `shader_translation_stub.cpp` in the `else()` branch), `discord_presence.cpp` after `system_info.cpp`, and the 3 `test_logic_*` files in `tests/CMakeLists.txt`. Upstream files that were added upstream *after* the port point (`social_screen`, `saved_hotbars`, `lan_scanner`, `post_effect`, `game_session_creaking`, …) were **not** registered — they do not exist here.

2. **Fix the hand-merge mismatches named by the first build-error annotation harvest** (Android clang, run `53162943326`: 10 unique errors, identical on all 3 ABIs — the annotation surfacing works). All were pre-port signatures kept in `.cpp` files whose headers had moved on (headers verified byte-identical to upstream where noted):
   - `src/game/game_session.cpp`: `explosionDecay` lambda now takes `BlockPhysics::ExplosionSource` (Tnt/PlayerTnt/Block/Mob switch, incl. `block_explosion_drop_decay`); `drops` takes `explosionRadius` and passes it to loot drops; `hurtPlayer` takes `(amount, cause)` and forwards as `DamageKind::Generic`; `projectileHitBlock` takes `const Projectile& shot` and fires the `target_hit` advancement on signal; removed stale `gatewayCooldown_ = 0;` (no such member upstream or here).
   - `src/game/game_session_render.cpp`: deleted the stale pre-split `debugLines` / `debugLinesRight` / `refreshSystemLines` / 2-arg `drawDebugScreen` definitions — upstream moved all of this to `game_session_f3.cpp`, which the port already contains — and the call site now passes `guiHeight`.
   - `include/falcon/render/hand_renderer.hpp` + `src/render/hand_renderer.cpp`: added upstream's `renderCarriedBlock` and `renderItemAt` declarations and implementations (the minecart code already called the first); Btelcon's skin extensions in the same files were kept.

3. **Port `pauseOnLostFocus`** (named by the CMake-registration run's annotations, in the newly compiled `game_session_f3.cpp:410`): added the `GameOptions` member (default `true`, "F3 + P"), its save/load lines in `game_options.cpp`, and gated `client.cpp`'s existing focus-loss pause (`keyPressed(256)`) on it — mirroring upstream, where the F3 toggle in the ported `game_session_f3.cpp` already expected all three.

4. **Port the two members the newly registered files expected** (named by the CMake-registration run's annotations on Android clang and Linux GCC alike): `ScreenServices::dataRoot` — member added to `screen_services.hpp` (between `wasmMods` and `assetText`, as upstream) and wired in `client.cpp` (`services.dataRoot = resources.dataRoot();` next to the `wasmMods` assignment), used by `world_type_screens.cpp` to read flat-preset/biome JSON from the game's data folder; and `MultiplayerClient::sendSignUpdate` — declaration and implementation added from upstream (`send(62, …)` sign_update packet: packed block pos, front flag, 4 lines), used by `game_session_signs.cpp` when finishing a sign edit on a server. Without the wiring, `dataRoot` would have compiled but stayed empty and the world-type screens would have read the wrong folder.

5. **Add the missing `armorEquipSound` definition.** With fixes 1–4 the Android build compiles every translation unit and fails only at link: `undefined symbol: falcon::armorEquipSound(std::string_view)` (run `53164901529`, all 3 ABIs — the only undefined symbol reported). The declaration and both callers (`game_session_blocks.cpp`, `game_session_dispensers.cpp`) were ported; the definition was not. Added it to `src/world/item_registry.cpp` (before `hasItemRegistry()`, upstream's position and code verbatim: suffix/prefix matching on the item name → `item.armor.equip_*` sound names).

6. **Builds green everywhere; the Test step is the remaining failure.** With fixes 1–5: the Android PR run (`53165994787`) passed completely — build on all 3 ABIs, APK packaging (PR disposable key), ABI/min-SDK verification, and the x86_64 emulator smoke test. Linux (`53165994814`), Windows (`53165995180`) and macOS x2 (`53165994797`) PR runs pass both build steps — including the Windows-only SM3/D3D9 sources, which compiled and linked clean — and fail only at `Test`. The Android *push* runs stop at `Package the APK`: "ANDROID_KEYSTORE_BASE64 and ANDROID_KEYSTORE_PASSWORD are required outside pull-request test builds". Those signing secrets lived in `deleted-wrong-` and do not transfer between repositories; re-add them in Settings → Secrets → Actions for signed push builds (PR builds already work with the disposable key). To surface the test failures, the Test steps in `linux.yml`/`macos.yml`/`windows.yml` now tee their log and a `Report test failures` step publishes the `CHECK failed` lines, the ctest summary and any test compile errors as annotations, like the build reporter.

7. **Give the test support header the two lines the ported saved-regions test needs.** The first test harvest (Linux run `53168780762`) showed the Test step failing at *compile* time in `tests/test_client_player_world.cpp`: `SavedRegions` incomplete type (:1275) and `test_saved_regions` undeclared at its call (:945). Upstream's `tests/test_support.hpp` gained `#include "falcon/world/vanilla_world.hpp"` (after `nbt.hpp`) and the `void test_saved_regions();` forward declaration (after `test_player_physics();`) when the test was added; both lines were missing here. Added exactly those two lines (the files are otherwise identical to upstream).

8. **Update the stale water-fog test expectation.** With fix 7 the suites compile and run: 15 of 16 pass (Linux run `53170220246`), with a single `CHECK failed: table.size() == 2` in `tests/test_client_core.cpp:411`. The ported `WaterFogTable::load` (identical to upstream) also records a biome's `visual/sky_color`/`fog_color`, so `plains` (sky colour only in the test data) now counts — size 3, as upstream's updated test expects. The hand merge had kept the old expectation; replaced it with upstream's (`size() == 3` plus the plains-sky/swamp-no-sky check). Implementation was not touched.

Next: re-run the Test steps — remaining steps after Test in the Linux workflow (launcher checks, screenshots, game-data tests) have not been exercised yet either.

## Final check results (2027-01-01, PR #1 head `0c2b954`)

| Workflow | Run | Result |
| --- | --- | --- |
| Btelcon Android (pull_request) | `53171525841` | ✅ **Success** — build ×3 ABIs, package (PR disposable key), verify ABI/min-SDK, x86_64 emulator startup + HTTPS probe |
| Linux (pull_request) | `53171525827` | ✅ **Success** — client + launcher builds, all test suites, launcher checks, window screenshots, game-data download + tests, hidden-window game run |
| Windows (pull_request) | `53171525766` | ✅ **Success** — MinGW client + launcher build (incl. SM3/glslang/SPIRV-Cross), all test suites |
| macOS (pull_request) | `53171525792` | ✅ **Success** — arm64 + x86_64 builds and tests (the arm64 job was first cancelled by GitHub after ~15 min queued with no runner; re-running just that job passed) |
| Btelcon Android (push) | `53171519777` | ❌ Stops at `Package the APK`: signing secrets not present in this repository (see entry 6) — **action for the owner:** add `ANDROID_KEYSTORE_BASE64` and `ANDROID_KEYSTORE_PASSWORD` under Settings → Secrets → Actions. Everything before that step (builds) passes. |

Not yet exercised: `vulkan.yml` and `win32.yml` trigger only on push to `main` (or manual dispatch), so they will first run after PR #1 merges. Their code paths (Vulkan build, 32-bit Windows) compile the same sources that are green above, but they have not been run from this branch.

## Android runtime fixes (device reports, 2027-01-01)

Reported from a physical Android device: terrain and entities render black while sky, hand and fullbright sprites look normal; multiplayer disconnects with "A compressed packet could not be unpacked"; the launcher's Modrinth pages sit on "Loading…" and installing a shader pack answers "That shader pack is already being installed." the whole time. The net/render/launcher code involved is byte-identical to upstream, so these are platform (Android/OpenGL ES) behaviours of the shared code, not merge damage. Items 10–12 are the fixes; 10 and 12 still want an on-device retest, 11 was reproduced locally before fixing.

10. **Black world on Android: the light map texture format.** `WorldRenderer::updateLightmap` uploaded the 16×16 light LUT as RGBA16F and the chunk/sprite/LOD shaders sample it LINEAR-filtered. Half-float linear filtering is core on desktop GL but on OpenGL ES 3.0 needs `OES_texture_half_float_linear`; without the extension the texture is incomplete and every sample reads (0,0,0,1) — exactly the device screenshots (world black, hand/player/items that do not sample the LUT unaffected). Fixed by uploading the LUT as RGBA8 (what the game's own light map is; a 16×16 table loses nothing visible). No other core-path texture uses a half-float filtered format.
11. **Multiplayer disconnect on compressed packets.** Packet unpacking uses the pinned stb's `stbi_zlib_decode_malloc`, which requires the zlib wrapper. Reproduced locally against the pinned stb (`9600522…`): zlib-wrapped streams inflate fine at every level/size tried, raw-deflate (nowrap) streams are rejected outright. Some servers/proxies send the compressed bytes without the wrapper, so the first compressed packet after login killed the connection. Fixed with a fallback: if the wrapped decode fails, retry as a headerless deflate stream using the packet's own uncompressed size (the `dataLength` varint) as the size guess; if both fail, log both sizes before closing with the existing message.
12. **Launcher hangs: unbounded waits on the single mods worker.** Modrinth searches, installs and downloads all run on one worker thread, so one stuck request wedges everything behind it: searches spin on "Loading…" for ever and the install's busy flag never clears ("already being installed"). Two waits were unbounded: `getaddrinfo` in `TlsStream`'s connect (no timeout of its own; on Android a resolver that does not answer can hold for minutes) and the per-wait socket timeouts, which a slow-drip answer resets indefinitely. Fixed by bounding the name lookup by the connect timeout (lookup on its own thread, result freed by whoever loses the race), giving launcher `request()` a 60 s overall deadline ("the server took too long to answer"), and adding a 45 s timeout to the Mods/Shaders page searches in the UI so the spinner gives way to a retryable message. Downloads keep the 30 s idle (per-recv) timeout, which already bounds a stalled file transfer.

13. **Remove the desktop PR workflows (owner request, 2027-01-01).** The device-side work is Android-only now, so `linux.yml`, `windows.yml` and `macos.yml` are deleted from `.github/workflows/` — the runs kept being cancelled from the GitHub UI, and deleting the files stops them being created at all. The code those workflows built is unchanged and was green at `0c2b954`/`79ae905` (see the table above); the Android workflow still builds and tests the same sources on every PR. Restoring desktop CI later is one `git revert` (or copying the files back from `79ae905`). `release-linux.yml`, `vulkan.yml`, `win32.yml` and `discord.yml` were left in place: they do not run on pull requests (`vulkan`/`win32` only on push to `main`).

14. **Zalith feature port, phase 1 — download pages (owner request, 2027-01-01).** The owner asked for ZalithLauncher2's features ported into Btelcon's current launcher (not the Zalith app itself — that runs real Minecraft Java via Pojav, Btelcon is the native Falcon client). Phase 1 adds the two download pages Btelcon lacked, on the existing Modrinth client: **Resource Packs** (`searchResourcePacks`/`installResourcePack`/`removeResourcePack`/`enableResourcePack` native methods; installs into `<game>/resourcepacks`, tracked in `resourcepacks.json` like shader packs, and switching a pack on/off edits the same `resourcePacks` list in `falcon_options.txt` the game's own pack screen uses, ids as `file/<name>`) and **Saves** (`searchWorlds`/`installWorld`: downloads a world zip through the new checked `Modrinth::downloadTo`, unpacks the folder holding `level.dat` into `<game>/saves` with path-safe extraction, and refuses to overwrite an existing world folder). Both pages follow the Shaders page shape (installed list + Modrinth search/install with busy states, 45 s search timeout from item 12) and are reached from new sidebar entries. Verified locally: launcher UI `tsc` + build clean; native side verified by the Android PR build. Remaining Zalith features for later phases: the control-layout editor (layers, snapping, joystick styles — Btelcon's touch controls are currently fixed), game-version/category/sort filters on the download pages, CurseForge as a second source, and launcher-settings extras. The Java-runtime picker does not apply: Falcon is a native client, there is no JVM to pick.

## Re-checking this log later

```sh
git diff <source-tip>          # expect only android.yml, README.md, FIX_LOG.md
grep -rn "aba32e6d" .github/   # expect no hits
(cd website && npm ci && npm run build)
(cd launcher/ui && npm ci && npm run build)
```
