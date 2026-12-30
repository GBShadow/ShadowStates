# Matriz de Homologação e Hardware — T23

**Status:** Nenhum perfil está homologado em PSP real neste checkout. Todas as células de hardware permanecem **`PENDENTE`** até execução física autorizada dos roteiros `HW-PERFIL`, `HW-STORAGE`, `HW-RUNTIME`, `HW-AUDIO` e `HW-INSTALL`.

> Regra de evidência (SS-25): build Docker e testes de host (C/LuaJIT) **não** equivalem a suporte de kernel, sleep, `ef0:` ou áudio em PSP real. PPSSPP é apenas auxiliar user-mode e não substitui hardware.

---

## 1. Matriz alvo (firmware × CFW × modelo)

| Ambiente | PSP-2000 (`ms0:`) | PSP-3000 (`ms0:`) | PSP Go (`ef0:` / `ms0:`) |
| --- | --- | --- | --- |
| `6.60` / ARK-4 | `PENDENTE` (`HW-PERFIL`) | **`T17 PASS` + `T18 PASS` + `OSD PASS` + `T20 PASS (ms0: atual)`** (`model=8`, `devkit=0x06060010`, `se_ver=0x00000004`, `argp=ms0:/`, `part.9` 24 MiB, blobs em `0x8B7E0000`, `build_id=t18-part8`, `SHSTV1` 37 MiB com `part.8`+`part.11`, IDs reais `ULJM05479`/`NPJH50588`, load global frio JP ↔ EN com `HOME` íntegro, alarme RTC `SAVE=+8s` / `LOAD=+5s`, `s#1..s#30 ok p=0 a=0x0` com `c=2411..3831 ms` e `w=651..1913 ms`, `LOG_BYTES=2644`, `ULJM05479_u.bin` `8.940.830 B` `SHA256_MATCH=True`, `load_ok resume_ms=1754`, `remount=1 f1=0x0`, zero `.tmp`/`.bak`, **áudio retorna junto com o jogo sem silêncio** — leve pausa esperada pela folga `+8s` do RTC —, **sleep físico e configs XMB intactos**); mídia lenta alternativa segue `PENDENTE` | `PENDENTE` (`HW-PERFIL`) |
| `6.61` / ARK-4 | `PENDENTE` (`HW-PERFIL`) | `PENDENTE` (`HW-PERFIL`) | `PENDENTE` (`HW-PERFIL`) |
| `6.60` / PRO-C2 | `PENDENTE` (`HW-PERFIL`) | `PENDENTE` (`HW-PERFIL`) | `PENDENTE` (`HW-PERFIL`) |
| `6.61` / PRO-C2 | `PENDENTE` (`HW-PERFIL`) | `PENDENTE` (`HW-PERFIL`) | `PENDENTE` (`HW-PERFIL`) |
| `6.60` / LME | `PENDENTE` (`HW-PERFIL`) | `PENDENTE` (`HW-PERFIL`) | `PENDENTE` (`HW-PERFIL`) |
| `6.61` / LME | `PENDENTE` (`HW-PERFIL`) | `PENDENTE` (`HW-PERFIL`) | `PENDENTE` (`HW-PERFIL`) |
| PSP-1000 (controle negativo) | Recusa por RAM (`RAM_UNAVAILABLE`) comprovada em host (`test_memory.c`); `PENDENTE` em hardware físico | `NÃO APLICÁVEL` | `NÃO APLICÁVEL` |
| PSP-E1000 / outros com RAM extra | `PENDENTE` — não habilitado por padrão (`ss_mem_model_is_candidate()` retorna 0) | — | — |

---

## 2. Resultado dos gates de host e build (sem hardware)

| Grupo (`scripts/test-shadowstates.lua`) | Tarefas cobertas | Status |
| --- | --- | --- |
| `profile` | T2 (SS-01, SS-02, E01) | `PASS` (32/32) |
| `hooks` | T3 (SS-02, SS-30, E01, E11) | `PASS` (35/35) |
| `memory` | T4 (SS-03, SS-04, SS-22, SS-29, E02) | `PASS` (19/19) |
| `path` | T5 (SS-07, E04) | `PASS` (29/29) |
| `capacity` | T6 (SS-09, E05) | `PASS` (12/12) |
| `storage` | T7 (SS-08, SS-09, E04, E05) | `PASS` (14/14) |
| `format` | T8 (SS-12, SS-13, E08–E10) | `PASS` (19/19) |
| `storage_io` | T10, T11 (SS-10, SS-16, E06, E07, E12) | `PASS` (24/24) |
| `load_preflight` | T12 (SS-11, SS-12, SS-13, E08–E11) | `PASS` (12/12) |
| `codec` | T9, T14 (SS-12, SS-20, SS-21, E09, E13) | `PASS` (19/19) |
| `runtime` | T15, T16, T19, T21 (SS-05, SS-06, SS-14, SS-17, SS-18, E03, E11, E13) | `PASS` (64/64) |
| `test_osd` (`gcc -Wall -Wextra -Werror`) | OSD `p0`/`p2`, mapeamento uncached, TTL, ícones PS/UMD/globo, slots ocupados | `PASS` (52/52) |

---

## 3. Roteiros de hardware pendentes (T17–T20, T22, T23)

- **`HW-PERFIL`**: coletar `devkit`, build string exata do CFW, `sceKernelGetModel()`, `argp` em `module_start`, padrões únicos de `sceImpose_Driver` e `scePower_Service`, e ABI de retorno.
- **`HW-STORAGE`**: validar `sceIoDevctl("ms0:" | "ef0:", 0x02425818, ...)` e semântica de `rename`/`sync`/recuperação em FAT real.
- **`HW-RUNTIME`**: 10 ciclos consecutivos de save/load + sleep normal posterior + unload limpo.
- **`HW-AUDIO`**: executar comparadores A/B/C/D com sinal contínuo e 30 saves por cenário (mídia rápida e lenta); medir antes de concluir causa raiz (perda de áudio permanece hipótese).
- **`HW-INSTALL`**: validar entradas GAME em `PLUGINS.TXT` (ARK-4) e `GAME.TXT` (PRO-C2/LME) preservando linhas alheias e sem tocar `flash0:`.

Consulte o manifesto gerado por `luajit scripts/build-manifest.lua` em [build-manifest.md](build-manifest.md).
