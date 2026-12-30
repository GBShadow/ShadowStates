# Matriz de Homologação e Hardware — T23

**Status:** Nenhum perfil está homologado em PSP real neste checkout. Todas as células de hardware permanecem **`PENDENTE`** até execução física autorizada dos roteiros `HW-PERFIL`, `HW-STORAGE`, `HW-RUNTIME`, `HW-AUDIO` e `HW-INSTALL`.

> Regra de evidência (SS-25): build Docker e testes de host (C/LuaJIT) **não** equivalem a suporte de kernel, sleep, `ef0:` ou áudio em PSP real. PPSSPP é apenas auxiliar user-mode e não substitui hardware.

---

## 1. Matriz alvo (firmware × CFW × modelo)

| Ambiente | PSP-2000 (`ms0:`) | PSP-3000 (`ms0:`) | PSP Go (`ef0:` / `ms0:`) |
| --- | --- | --- | --- |
| `6.60` / ARK-4 | `PENDENTE` (`HW-PERFIL`) | **`T17 PASS` + `T18 Stage-2B SAVE/LOAD PASS (COM RESSALVA ABERTA)`** (`model=8`, `0x8B7E0000` em `part.9`, `SHSTV1` 36 MiB → `8.529.601 B` com **`SHA256_MATCH=True`**, `comp=3026 ms`, `sleep=1274 ms`, `write=1396 ms`, 2 loads OK `1294/1315 ms`, áudio OK pós-resume). **Pendência crítica aberta:** reset de configurações XMB (`flash1:/registry`) relatado ao sair após teste — isolar se foi do crash anterior (`0x041E0000`) ou de estado `lflash`/`flashfat` em RAM no `LOAD`. **`T20`** (30 saves) ainda pendente. | `PENDENTE` (`HW-PERFIL`) |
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
| `codec` | T9, T14 (SS-12, SS-20, SS-21, E09, E13) | `PASS` (14/14) |
| `runtime` | T15, T16, T19, T21 (SS-05, SS-06, SS-14, SS-17, SS-18, E03, E11, E13) | `PASS` (64/64) |

---

## 3. Roteiros de hardware pendentes (T17–T20, T22, T23)

- **`HW-PERFIL`**: coletar `devkit`, build string exata do CFW, `sceKernelGetModel()`, `argp` em `module_start`, padrões únicos de `sceImpose_Driver` e `scePower_Service`, e ABI de retorno.
- **`HW-STORAGE`**: validar `sceIoDevctl("ms0:" | "ef0:", 0x02425818, ...)` e semântica de `rename`/`sync`/recuperação em FAT real.
- **`HW-RUNTIME`**: 10 ciclos consecutivos de save/load + sleep normal posterior + unload limpo.
- **`HW-AUDIO`**: executar comparadores A/B/C/D com sinal contínuo e 30 saves por cenário (mídia rápida e lenta); medir antes de concluir causa raiz (perda de áudio permanece hipótese).
- **`HW-INSTALL`**: validar entradas GAME em `PLUGINS.TXT` (ARK-4) e `GAME.TXT` (PRO-C2/LME) preservando linhas alheias e sem tocar `flash0:`.

Consulte o manifesto gerado por `luajit scripts/build-manifest.lua` em [build-manifest.md](build-manifest.md).
