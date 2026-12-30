# ShadowStates (Private Fork of PspStates-Experiment)

![ShadowStates](./assets/shadowstates-banner-en.jpg)

**[Português (BR)](./README.md)** · **[English](./README.en.md)**

Development and modernization fork of **PspStates Experiment (`pspstates.prx`)**, a kernel-mode save-state plugin for native games and homebrews on extended-memory **PlayStation Portable (PSP)** models (PSP-2000, PSP-3000, and PSP Go).

> **Repository note:** GitHub does not allow private forks of public repositories. This repository is a private mirror with the `upstream` remote pointing to the original public repository [`PSP-Archive/PspStates-Experiment`](https://github.com/PSP-Archive/PspStates-Experiment).

---

## 🎯 Key Improvements

Full modernization of the original codebase (written for **4.01 M33**) for the current PSP ecosystem:

- **Reproducible, warning-free builds** with the modern [`pspdev/pspdev`](https://github.com/pspdev/pspdev) toolchain (`psp-gcc 15.2.0`), rebuilding and embedding both blobs directly (`ss_blobs/` → `ss_save_blob.c` and `ss_load_blob.c`, resolving `DEB-TEC-001`).
- **Zero hardcoded firmware offsets:** dynamic resolution of `sceImpose_Driver` (`sceCtrlPeekBufferPositive`) and `scePower_Service` (`sceSysconPowerSuspend`), preflight checks, and clean hook rollback.
- **37 MiB `SHSTV1` snapshot** (`seg0` 32 MiB + `seg1` 5 MiB including **`part.8`** / `sceImpose`), verified with **SHA-256**, bounded FastLZ compression inside **`part.9`** (24 MiB), and transactional 64 KiB chunked writes with yield (`ms0:` / `ef0:` resolved strictly from plugin load origin).
- **Cold cross-game global loading:** uses live `$a0`, `$a1`, and `$ra` from `scePower_Service`, restores `part.8` (keeping the `HOME` menu intact even across different languages, e.g. JP ↔ EN), and performs an in-RAM-only `lflash`/`flashfat` re-bind on `LOAD` resume (zero flash writes, XMB settings preserved).
- **Flicker-free visual OSD in `HOME` and gameplay:** renders to the `p0` overlay (`0xABBBC000`) while `HOME` is open and via a `sceDisplaySetFrameBuf` syscall hook on `p2` in-game, featuring **PlayStation button icons** (`↑ ↓ ← → □ △ × ○ ST`), **scope icons** (UMD disc = local / globe = global), **emerald-green badges** for occupied slots, and in-menu deletion (**`L + R + slot`**).
- **Real game ID extraction:** reads `disc0:/UMD_DATA.BIN` (with `umd0:` PVD fallback) or `sceKernelInitFileName()` (read-only, unique hash for homebrew) so local slots never collide across titles.
- **Tuned PSP-3000 performance:** FastLZ `HASH_LOG=12` + aligned 32-bit zero-run scan/fill (**-38%**), unrolled `w[16]` SHA-256 with `__builtin_bswap32` (**-37%**), and a `3.5 s` safety timeout if a game defers `scePowerRequestSuspend()`.

---

## 🎮 Installation, Controls & Rollback

Copy `pspstates.prx` to `ms0:/seplugins/` (or `ef0:/seplugins/` on PSP Go). The `seplugins/SAVESTATE/` directory is created automatically on first save.

> **Warning:** enable in **`GAME` mode only** (never in `VSH` or `POPS`). Not compatible with **PSP-1000** (no extended RAM).

**ARK-4 (`PLUGINS.TXT` — do not duplicate in `GAME.TXT`):**
```text
game, ms0:/seplugins/pspstates.prx, on
```
*(On PSP Go: `game, ef0:/seplugins/pspstates.prx, on`.)*

**Legacy CFW (`GAME.TXT`):**
```text
ms0:/seplugins/pspstates.prx 1
```

**Disable / Rollback (no flash edits required):**
- **ARK-4:** change `on` to `off` in `PLUGINS.TXT` (or remove the line).
- **Legacy CFW:** change `1` to `0` in `GAME.TXT`.
- Existing saves in `seplugins/SAVESTATE/` are preserved when disabling the plugin.

**Controls (inside the in-game `HOME` menu):**

| Action | Combo | Visual indicator |
| --- | --- | --- |
| **Save local (current game)** | `HOME` → hold **`R`** + slot button | Amber banner · UMD disc · `SAVE: ESCOLHA SLOT` |
| **Load local (current game)** | `HOME` → hold **`L`** + slot button | Cyan banner · UMD disc · `LOAD: ESCOLHA SLOT` |
| **Save global** | `HOME` → **`SELECT` + `R`** + slot button | Amber banner · lit globe · `SAVE GLOBAL: SLOT` |
| **Load global** | `HOME` → **`SELECT` + `L`** + slot button | Cyan banner · lit globe · `LOAD GLOBAL: SLOT` |
| **Delete slot (local / global)** | `HOME` → **`L` + `R`** (+ `SELECT` for global) + slot | Red banner · `DEL: APERTE SLOT` |

- **9 available slots:** `↑` `↓` `←` `→` `□` `△` `×` `○` `START` (`ST`).
- **Occupied slots** appear in **emerald green with a bright green border** (plus a white bottom bar when highlighted).
- Whenever updating `pspstates.prx`, save a fresh state before loading (the restored runtime RAM must match the active PRX build).

---

## 🖥️ Tested Hardware & Measured Performance

- **Validated device:** **PSP-3000** (`model=8`, TA-095, `ms0:`)
- **Firmware / CFW:** **6.61 with ARK-4 cIPL** (`devkit=0x06060010`, `se_ver=0x00000004`, `infernocache:lru on`, `PLUGINS.TXT`: `game, ms0:/seplugins/pspstates.prx, on`)
- **Games validated:** `ULJM05479` (ISO, JP `HOME`, RGB8888) and `NPJH50588` (ISO, EN `HOME`, RGB565/5551)
- **Validated artifact (`v2.0.0-ss1`):**
  - `pspstates.prx`: **`87,482` bytes**, `sha256=1ddb210700e1078bd31dfc925808796deb8c4a694fc8b57ae1ed94d4cdcf5760`
  - `save_blob.bin`: **`5,936` bytes**, `sha256=e0fe6fe97e5129bfbcd2ec286d5a0f58a2d17fe14f1ef2b181115f2a382bdf21`
  - `load_blob.bin`: **`2,216` bytes**, `sha256=e4c6f3ae78b13610664de1ee661c27dd125fb542cb443b52d3f8929df432bb77`
  - Toolchain: `pspdev/pspdev@sha256:197b0f4e483ad9d1a24cf43a1656d2bd19ab372666421d181c37d2b5fbb0b945` (`psp-gcc 15.2.0`, `0` warnings)

**Real PSP-3000 measurements (`clk=333/166 MHz`):**

| Metric | Baseline | `v2.0.0-ss1` | Gain |
| --- | --- | --- | --- |
| **Compression (~5.6 MB)** | `2411 ms` | **`1490 ms`** | **-38.2%** |
| **Compression (~8.3–8.9 MB)** | `3255–3266 ms` | **`2018–2023 ms`** | **-38.0%** |
| **SHA-256 (`seal`, ~5.6 MB)** | `1273 ms` | **`827 ms`** | **-35.0%** |
| **SHA-256 (`seal`, ~8.3 MB)** | ~`1950 ms` | **`1210–1229 ms`** | **-37.9%** |
| **`SAVE wall` (standby)** | `8089–8430 ms` (`+8 s`) | **`7043–7461 ms`** (`+4 s`) | **~-1.0 to -1.7 s** |
| **`LOAD`** | `pre=2042 ms` + `wall=5813–6006 ms` | **`pre=1940 ms` + `wall=5971–5974 ms`** (`+2 s`) | **HW floor ≈ 5.9 s** |

> **Not tested on hardware in this round:** **PSP-2000**, **PSP Go (`ef0:`)**, **PSP-1000** (physical refusal), **PRO-C2**, **LME**, native **6.61** devkit reporting (`0x06060010` reported), and a secondary slow storage card for `T20`.

---

## 🧪 Host Tests & Compatibility Matrix

```bash
# Pure C99 host suite (LuaJIT + gcc -Wall -Wextra -Werror)
for g in profile hooks memory path capacity storage format storage_io load_preflight codec runtime osd; do
  luajit scripts/test-shadowstates.lua "$g"
done
```

| Environment | Status | Evidence |
| --- | --- | --- |
| **PSP-3000 · 6.61 ARK-4 cIPL (`ms0:`)** | **Validated (`T17`, `T18`, `OSD`, `T20` current media, `Perf R1–R3`)** | **30/30 consecutive saves** without audio loss, `ULJM05479_u.bin` (`SHA256_MATCH=True`), cold cross-game global load JP ↔ EN with intact `HOME`, `L+R+slot` delete, green occupied badges, physical sleep and XMB settings intact, zero `.tmp`/`.bak` |
| **Host (`scripts/test-shadowstates.lua`)** | **PASS (331/331)** | 12 C99 groups (`profile` 32, `hooks` 35, `memory` 19, `path` 29, `capacity` 12, `storage` 14, `format` 19, `storage_io` 24, `load_preflight` 12, `codec` 19, `runtime` 64, `osd` 52) |
| **PSP-3000 (`ms0:` slow media)** | **PENDING** | Waiting for a secondary slow card/adapter |
| **PSP-2000 / PSP Go (`ef0:`) / PSP-1000 / PRO-C2 / LME** | **PENDING** | No physical hardware available in this round |

See full records in [`.specs/features/modernizacao-runtime/hardware.md`](./.specs/features/modernizacao-runtime/hardware.md) and [`.specs/features/modernizacao-runtime/build-manifest.md`](./.specs/features/modernizacao-runtime/build-manifest.md).

---

## 🔧 Build (PSPSDK / pspdev)

Built as a kernel-mode PRX (`USE_KERNEL_LIBC = 1`, `USE_KERNEL_LIBS = 1`, `BUILD_PRX = 1`), linking `-lpspkernel`, `-lpspuser`, `-lpspsystemctrl_kernel`, `-lpsppower`, and `-lpsprtc`.

```bash
# 1) Blobs linked at 0x8B7E0000 in part.9 (bin2c -> ss_save_blob.c / ss_load_blob.c)
make -C pspstates_v2_src/src/pspstates_v2_src/ss_blobs clean all

# 2) Main plugin (pspstates.prx)
make -C pspstates_v2_src/src/pspstates_v2_src clean all
```

**Windows (Docker `pspdev/pspdev`):**
```powershell
powershell -ExecutionPolicy Bypass -File scripts/build-psp.ps1 -IncludeBlobs
powershell -ExecutionPolicy Bypass -File scripts/build-psp.ps1 -Clean
```
Also available via [`Dockerfile.psp`](./Dockerfile.psp). Prebuilt `pspstates.prx` binaries and `SHA256SUMS.txt` are published automatically to **GitHub Releases** by [`.github/workflows/build.yml`](./.github/workflows/build.yml) on every `v*` tag.

---

## 🐛 Reporting Bugs (Issues)

Found an issue on another game, card, or CFW? Open an Issue using [`.github/ISSUE_TEMPLATE/bug_report.yml`](./.github/ISSUE_TEMPLATE/bug_report.yml) including your PSP model, firmware/CFW, ISO driver/cache setup, card capacity and volume (`ms0:`/`ef0:`), game ID, PRX version/SHA-256, and the sanitized contents of `seplugins/shadowstates.log` (**never attach RAM dumps or ISOs**).

---

## ⚠️ Known Limitations

- **Hardware wakeup floor (~5.9 s on PSP-3000):** physical standby/backlight/remount timing prevents `LOAD wall` from dropping below ~5.8–6.0 s even at `+2 s` RTC alarm.
- **`SAVE=+4 s` margin on very heavy titles (>12 MB):** if a scene takes >3.0 s to compress, raising `SAVE` alarm to `+5 s` provides extra headroom.
- **Games holding `scePowerLock(0)`:** when a game defers `scePowerRequestSuspend()`, the hook disarms after `3.5 s` and displays `SUSPEND BLOQUEADO`.
- **PSP-1000:** unsupported due to lack of extended RAM.

---

## 📚 References & Credits

- **Original upstream:** [PSP-Archive/PspStates-Experiment](https://github.com/PSP-Archive/PspStates-Experiment)
- **Preserved original README:** [`pspstates_v2_src/readme.txt`](./pspstates_v2_src/readme.txt)
- **Roadmap:** [`docs/ROADMAP.md`](./docs/ROADMAP.md)
- **Third-party license (FastLZ — MIT):** [`pspstates_v1_src/fastlz_license/LICENSE`](./pspstates_v1_src/fastlz_license/LICENSE)
- **Ecosystem:** [ARK-4](https://github.com/PSP-Archive/ARK-4) · [ARK-4 Wiki — Plugins](https://github.com/PSP-Archive/ARK-4/wiki/Plugins) · [pspdev/pspdev](https://github.com/pspdev/pspdev)
- **Original credits:** Dark_AleX (*PspStates Experiment v1/v2*), `plum` (v2 reverse engineering), [PSP-Archive](https://github.com/PSP-Archive), and Ariya Hidayat (*FastLZ*).

## 🔄 Syncing with Upstream

```bash
git remote -v
# origin    https://github.com/GBShadow/ShadowStates.git (private)
# upstream  https://github.com/PSP-Archive/PspStates-Experiment.git (public)

git fetch upstream
```
