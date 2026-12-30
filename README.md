# ShadowStates (Fork Privado de PspStates-Experiment)

![ShadowStates](./assets/shadowstates-banner-pt.jpg)

**[Português (BR)](./README.md)** · **[English](./README.en.md)**

Fork privado de desenvolvimento e modernização do **PspStates Experiment (`pspstates.prx`)**, plugin de *save states* em nível de kernel para jogos e homebrews nativos de **PlayStation Portable (PSP)** com memória estendida (PSP-2000, PSP-3000 e PSP Go).

> **Nota sobre o repositório:** o GitHub não permite forks privados de repositórios públicos. Este repositório é um mirror/espelho privado com o remote `upstream` apontando para o repositório público original [`PSP-Archive/PspStates-Experiment`](https://github.com/PSP-Archive/PspStates-Experiment).

---

## 🎯 Principais Melhorias

Modernização completa do código-fonte original (escrito para **4.01 M33**) para o ecossistema atual de PSP:

- **Build reprodutível e sem warnings** no toolchain moderno [`pspdev/pspdev`](https://github.com/pspdev/pspdev) (`psp-gcc 15.2.0`), com regeneração e embarque direto dos blobs (`ss_blobs/` → `ss_save_blob.c` e `ss_load_blob.c`, resolvendo `DEB-TEC-001`).
- **Zero offsets fixos de firmware:** resolução dinâmica de `sceImpose_Driver` (`sceCtrlPeekBufferPositive`) e `scePower_Service` (`sceSysconPowerSuspend`), validação prévia e rollback de hooks.
- **Snapshot `SHSTV1` de 37 MiB** (`seg0` 32 MiB + `seg1` 5 MiB incluindo **`part.8`** / `sceImpose`), com integridade **SHA-256**, compressão FastLZ limitada à **`part.9`** (24 MiB) e gravação transacional em blocos de 64 KiB com yield (`ms0:` / `ef0:` pela origem real do plugin).
- **Load global frio entre jogos:** usa `$a0`, `$a1` e `$ra` ao vivo do `scePower_Service`, restaura `part.8` (mantendo o menu `HOME` íntegro mesmo trocando entre idiomas diferentes, ex.: JP ↔ EN) e faz re-bind apenas em RAM de `lflash`/`flashfat` no resume de `LOAD` (sem escrita na flash, preservando configurações do XMB).
- **OSD visual no `HOME` e no jogo (zero flicker):** desenha no overlay `p0` (`0xABBBC000`) quando o `HOME` está aberto e via hook `sceDisplaySetFrameBuf` no `p2` durante o jogo, com **símbolos PlayStation** (`↑ ↓ ← → □ △ × ○ ST`), **ícones de escopo** (disco UMD = local / globo = global), **badges verdes** para slots ocupados e exclusão direta pelo `HOME` (**`L + R + slot`**).
- **ID real do jogo:** lê `disc0:/UMD_DATA.BIN` (fallback PVD `umd0:`) ou `sceKernelInitFileName()` (somente leitura, hash único para homebrew) — sem colidir saves locais entre jogos diferentes.
- **Performance otimizada no PSP-3000:** compressão FastLZ `HASH_LOG=12` + varredura/preenchimento 32-bit em runs de zeros (**-38%**), SHA-256 desenrolado em janela `w[16]` com `__builtin_bswap32` (**-37%**) e timeout de segurança de `3,5 s` caso um jogo adie `scePowerRequestSuspend()`.

---

## 🎮 Instalação, Controles e Rollback

Copie `pspstates.prx` para `ms0:/seplugins/` (ou `ef0:/seplugins/` no PSP Go). A pasta `seplugins/SAVESTATE/` é criada automaticamente no primeiro save.

> **Atenção:** habilite **apenas em `GAME`** (nunca em `VSH` ou `POPS`). Não compatível com **PSP-1000** (sem RAM estendida).

**ARK-4 (`PLUGINS.TXT` — não duplicar em `GAME.TXT`):**
```text
game, ms0:/seplugins/pspstates.prx, on
```
*(No PSP Go: `game, ef0:/seplugins/pspstates.prx, on`.)*

**CFW legado (`GAME.TXT`):**
```text
ms0:/seplugins/pspstates.prx 1
```

**Desativação / Rollback (sem editar flash):**
- **ARK-4:** troque `on` por `off` na linha de `PLUGINS.TXT` (ou remova a linha).
- **CFW legado:** troque `1` por `0` na linha de `GAME.TXT`.
- Os saves em `seplugins/SAVESTATE/` são preservados ao desativar o plugin.

**Controles (dentro do menu `HOME` do jogo):**

| Ação | Combinação | Indicador visual |
| --- | --- | --- |
| **Salvar local (jogo atual)** | `HOME` → segure **`R`** + botão do slot | Banner âmbar · disco UMD · `SAVE: ESCOLHA SLOT` |
| **Carregar local (jogo atual)** | `HOME` → segure **`L`** + botão do slot | Banner ciano · disco UMD · `LOAD: ESCOLHA SLOT` |
| **Salvar global** | `HOME` → **`SELECT` + `R`** + botão do slot | Banner âmbar · globo aceso · `SAVE GLOBAL: SLOT` |
| **Carregar global** | `HOME` → **`SELECT` + `L`** + botão do slot | Banner ciano · globo aceso · `LOAD GLOBAL: SLOT` |
| **Apagar slot (local / global)** | `HOME` → **`L` + `R`** (+ `SELECT` p/ global) + slot | Banner vermelho · `DEL: APERTE SLOT` |

- **9 slots disponíveis:** `↑` `↓` `←` `→` `□` `△` `×` `○` `START` (`ST`).
- **Slots já ocupados** aparecem em **verde-esmeralda com borda verde** (e barra branca na base quando selecionados).
- Sempre que atualizar o arquivo `pspstates.prx`, salve um novo estado antes de tentar carregar (o endereço do runtime em RAM precisa bater com o PRX carregado).

Consulte também o guia detalhado em [`docs/INSTALACAO-GAME.md`](./docs/INSTALACAO-GAME.md).

---

## 🖥️ Hardware Testado e Performance Medida

- **Dispositivo validado:** **PSP-3000** (`model=8`, TA-095, `ms0:`)
- **Firmware / CFW:** **6.61 com ARK-4 cIPL** (`devkit=0x06060010`, `se_ver=0x00000004`, `infernocache:lru on`, `PLUGINS.TXT`: `game, ms0:/seplugins/pspstates.prx, on`)
- **Jogos validados:** `ULJM05479` (ISO, `HOME` JP, RGB8888) e `NPJH50588` (ISO, `HOME` EN, RGB565/5551)
- **Artefato validado (`v2.0.0-ss1`):**
  - `pspstates.prx`: **`87.482` bytes**, `sha256=1ddb210700e1078bd31dfc925808796deb8c4a694fc8b57ae1ed94d4cdcf5760`
  - `save_blob.bin`: **`5.936` bytes**, `sha256=e0fe6fe97e5129bfbcd2ec286d5a0f58a2d17fe14f1ef2b181115f2a382bdf21`
  - `load_blob.bin`: **`2.216` bytes**, `sha256=e4c6f3ae78b13610664de1ee661c27dd125fb542cb443b52d3f8929df432bb77`
  - Toolchain: `pspdev/pspdev@sha256:197b0f4e483ad9d1a24cf43a1656d2bd19ab372666421d181c37d2b5fbb0b945` (`psp-gcc 15.2.0`, `0` warnings)

**Ganhos reais medidos no PSP-3000 (`clk=333/166 MHz`):**

| Métrica | Baseline | Versão `v2.0.0-ss1` | Ganho |
| --- | --- | --- | --- |
| **Compressão (~5,6 MB)** | `2411 ms` | **`1490 ms`** | **-38,2%** |
| **Compressão (~8,3–8,9 MB)** | `3255–3266 ms` | **`2018–2023 ms`** | **-38,0%** |
| **SHA-256 (`seal`, ~5,6 MB)** | `1273 ms` | **`827 ms`** | **-35,0%** |
| **SHA-256 (`seal`, ~8,3 MB)** | ~`1950 ms` | **`1210–1229 ms`** | **-37,9%** |
| **`SAVE wall` (standby)** | `8089–8430 ms` (`+8 s`) | **`7043–7461 ms`** (`+4 s`) | **~-1,0 a -1,7 s** |
| **`LOAD`** | `pre=2042 ms` + `wall=5813–6006 ms` | **`pre=1940 ms` + `wall=5971–5974 ms`** (`+2 s`) | **piso HW ≈ 5,9 s** |

> **Não testado em hardware nesta rodada:** **PSP-2000**, **PSP Go (`ef0:`)**, **PSP-1000** (recusa física), **PRO-C2**, **LME**, firmware **6.61** nativo (API reporta `0x06060010`) e **cartão lento alternativo** para `T20`.

---

## 🧪 Testes Host e Matriz de Compatibilidade

```bash
# Suite C99 pura no host (LuaJIT + gcc -Wall -Wextra -Werror)
for g in profile hooks memory path capacity storage format storage_io load_preflight codec runtime osd; do
  luajit scripts/test-shadowstates.lua "$g"
done
```

| Ambiente | Status | Evidência |
| --- | --- | --- |
| **PSP-3000 · 6.61 ARK-4 cIPL (`ms0:`)** | **Validado (`T17`, `T18`, `OSD`, `T20` mídia atual, `Perf R1–R3`)** | **30/30 saves contínuos** sem perda de áudio, `ULJM05479_u.bin` (`SHA256_MATCH=True`), load global frio JP ↔ EN com `HOME` íntegro, exclusão `L+R+slot`, badges verdes, sleep físico e configs XMB intactos, zero `.tmp`/`.bak` |
| **Host (`scripts/test-shadowstates.lua`)** | **PASS (331/331)** | 12 grupos C99 (`profile` 32, `hooks` 35, `memory` 19, `path` 29, `capacity` 12, `storage` 14, `format` 19, `storage_io` 24, `load_preflight` 12, `codec` 19, `runtime` 64, `osd` 52) |
| **PSP-3000 (`ms0:` mídia lenta)** | **PENDENTE** | Aguardando segundo cartão/adaptador |
| **PSP-2000 / PSP Go (`ef0:`) / PSP-1000 / PRO-C2 / LME** | **PENDENTE** | Sem hardware físico disponível nesta rodada |

Veja detalhes completos em [`.specs/features/modernizacao-runtime/hardware.md`](./.specs/features/modernizacao-runtime/hardware.md) e [`.specs/features/modernizacao-runtime/build-manifest.md`](./.specs/features/modernizacao-runtime/build-manifest.md).

---

## 🔧 Build (PSPSDK / pspdev)

O plugin é compilado em kernel-mode (`USE_KERNEL_LIBC = 1`, `USE_KERNEL_LIBS = 1`, `BUILD_PRX = 1`), linkando `-lpspkernel`, `-lpspuser`, `-lpspsystemctrl_kernel`, `-lpsppower` e `-lpsprtc`.

```bash
# 1) Blobs em part.9 (gerados via bin2c em ss_save_blob.c e ss_load_blob.c)
make -C pspstates_v2_src/src/pspstates_v2_src/ss_blobs clean all

# 2) Plugin principal (pspstates.prx)
make -C pspstates_v2_src/src/pspstates_v2_src clean all
```

**Windows (Docker `pspdev/pspdev`):**
```powershell
powershell -ExecutionPolicy Bypass -File scripts/build-psp.ps1 -IncludeBlobs
powershell -ExecutionPolicy Bypass -File scripts/build-psp.ps1 -Clean
```
Também disponível via [`Dockerfile.psp`](./Dockerfile.psp). Os binários prontos e `SHA256SUMS.txt` são publicados automaticamente na aba **Releases** pelo workflow [`.github/workflows/build.yml`](./.github/workflows/build.yml) a cada tag `v*`.

---

## 🗂️ Estrutura Principal

```text
ShadowStates/
├── .github/
│   ├── workflows/build.yml            # CI (testes host + build Docker + Release)
│   └── ISSUE_TEMPLATE/bug_report.yml  # Template de relato de bugs
├── assets/                            # Banners PT-BR e EN
├── docs/
│   ├── INSTALACAO-GAME.md             # Guia de instalação e rollback
│   ├── ROADMAP.md                     # Evoluções e pendências futuras
│   ├── INDEX.md                       # Índice de governança
│   └── debitos-tecnicos/              # DEB-TEC-001 (resolvido)
├── pspstates_v1_src/                  # Código histórico v1 + licença FastLZ (MIT)
├── pspstates_v2_src/
│   ├── readme.txt                     # README original (4.01 M33)
│   └── src/pspstates_v2_src/
│       ├── hw_game_gate.c             # Runtime GAME modernizado (hooks, part.9, part.8, RTC, OSD)
│       ├── osd_ui.{h,c}               # Renderizador OSD (ícones PS, UMD/globo, badges verdes)
│       ├── ss_blobs/                  # Blobs executáveis em 0x8B7E0000 (save/load)
│       ├── runtime_*.{h,c}            # Perfil, rollback de hooks e lease de RAM
│       ├── state_*.{h,c}              # Caminhos, capacidade, SHSTV1/SHA-256, escrita, publicação
│       ├── save_preflight.{h,c}       # Preflight de save
│       ├── load_preflight.{h,c}       # Preflight de load
│       ├── controls_home.{h,c}        # Decodificação HOME (9 slots, borda)
│       ├── save_processing_data_src/  # FastLZ bounded compressor (HASH_LOG=12, 4B runs)
│       └── load_processing_data_src/  # FastLZ validator + decompressor (4B run-fill)
├── scripts/                           # build-psp.ps1, test-shadowstates.lua, build-manifest.lua
└── tests/host/                        # 12 suítes C99 puras (331 testes)
```

---

## 🐛 Reportar Bugs (Issues)

Encontrou algum problema em outro jogo, cartão ou CFW? Abra uma Issue usando o template [`.github/ISSUE_TEMPLATE/bug_report.yml`](./.github/ISSUE_TEMPLATE/bug_report.yml) com modelo do PSP, firmware/CFW, driver ISO/cache, capacidade/`ms0:` ou `ef0:`, ID do jogo, versão/SHA-256 do PRX e o conteúdo sanitizado de `seplugins/shadowstates.log` (**sem anexar dumps de RAM ou ISOs**).

---

## ⚠️ Limitações Conhecidas

- **Piso físico de wakeup (~5,9 s no PSP-3000):** o ciclo standby/backlight/remount impede `LOAD wall` abaixo de ~5,8–6,0 s mesmo reduzindo o alarme RTC para `+2 s`.
- **Margem de `SAVE=+4 s` em jogos muito pesados (>12 MB):** em cenas que levem >3,0 s para comprimir, o alarme pode precisar subir para `+5 s`.
- **Jogos com `scePowerLock(0)`:** quando o jogo adia `scePowerRequestSuspend()`, o plugin desarma o hook após `3,5 s` e exibe `SUSPEND BLOQUEADO`.
- **PSP-1000:** incompatível por falta de RAM estendida.

---

## 📚 Referências e Créditos

- **Repositório original (upstream):** [PSP-Archive/PspStates-Experiment](https://github.com/PSP-Archive/PspStates-Experiment)
- **Documentação original preservada:** [`pspstates_v2_src/readme.txt`](./pspstates_v2_src/readme.txt)
- **Roadmap:** [`docs/ROADMAP.md`](./docs/ROADMAP.md)
- **Licença de terceiros (FastLZ — MIT):** [`pspstates_v1_src/fastlz_license/LICENSE`](./pspstates_v1_src/fastlz_license/LICENSE)
- **Ecossistema:** [ARK-4](https://github.com/PSP-Archive/ARK-4) · [ARK-4 Wiki — Plugins](https://github.com/PSP-Archive/ARK-4/wiki/Plugins) · [pspdev/pspdev](https://github.com/pspdev/pspdev)
- **Créditos originais:** Dark_AleX (*PspStates Experiment v1/v2*), `plum` (reversão v2), organização [PSP-Archive](https://github.com/PSP-Archive) e Ariya Hidayat (*FastLZ*).

## 🔄 Sincronização com Upstream

```bash
git remote -v
# origin    https://github.com/GBShadow/ShadowStates.git (privado)
# upstream  https://github.com/PSP-Archive/PspStates-Experiment.git (público)

git fetch upstream
```
