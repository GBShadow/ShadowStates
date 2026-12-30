# Relatório de Verificação — modernizacao-runtime (T24)

**Veredito geral:** `PARTIAL / PENDENTE HARDWARE` — **100% dos módulos de host, codec, storage, formato, build portátil e sensor de discriminação passaram** (`274/274` asserções C/LuaJIT + compilação cruzada MIPS `-std=c99 -O2 -G0 -Wall -Wextra -Werror` + `5/5` mutantes mortos). As tarefas que exigem PSP físico (`T17`, `T18`, `T20` e células `HW-PERFIL`/`HW-STORAGE`/`HW-RUNTIME`/`HW-AUDIO`/`HW-INSTALL`) permanecem **`PENDENTE`** (nenhum suporte de kernel foi declarado sem hardware real).

**Diff range:** `1095597..fb61085` (branch `main`, commits locais atômicos por tarefa, sem push).

---

## 1. Sensor de discriminação (cópia isolada em `%TEMP%`)

Executado em diretórios temporários descartados ao final, sem `git stash` e sem tocar a árvore real:

| Mutante | Arquivo mutado | Alteração | Teste | Resultado |
| --- | --- | --- | --- | --- |
| `M1_hook_uniqueness` | `runtime_profile.c` | `matches > 1U` → `matches > 99U` | `profile` | **KILLED** (exit 1) |
| `M2_missing_slot` | `load_preflight.c` | `ex == 0` → `ex == 99` | `load_preflight` | **KILLED** (exit 1) |
| `M3_space_reserve` | `state_capacity.c` | `free_bytes < reserve_bytes` → `free_bytes < 0U` | `capacity` | **KILLED** (exit 1) |
| `M4_codec_backref` | `load_processing_data_src/fastlz_decompress.c` | desabilita `dist == 0U \|\| dist > produced` | `codec` | **KILLED** (exit 1) |
| `M5_publish_rollback` | `state_publish.c` | remove `rename_file(bak → canonical)` | `storage_io` | **KILLED** (exit 1) |

**Total:** `5/5` mutantes mortos.

---

## 2. Evidência por grupo de testes (host C + LuaJIT)

| Grupo | Testes passados | Requisitos / Casos | Referência principal |
| --- | --- | --- | --- |
| `profile` | 32/32 | SS-01, SS-02, E01 | `tests/host/test_profile.c` |
| `hooks` | 35/35 | SS-02, SS-30, E01, E11 | `tests/host/test_hooks.c` |
| `memory` | 19/19 | SS-03, SS-04, SS-22, SS-29, E02 | `tests/host/test_memory.c` |
| `path` | 29/29 | SS-07, E04 | `tests/host/test_path.c` |
| `capacity` | 12/12 | SS-09, E05 | `tests/host/test_capacity.c` |
| `storage` | 14/14 | SS-08, SS-09, E04, E05 | `tests/host/test_preflight.c` |
| `format` | 19/19 | SS-12, SS-13, E08–E10 | `tests/host/test_format.c` |
| `storage_io` | 24/24 | SS-10, SS-16, E06, E07, E12 | `tests/host/test_storage_io.c` |
| `load_preflight` | 12/12 | SS-11, SS-12, SS-13, E08–E11 | `tests/host/test_load_preflight.c` |
| `codec` | 14/14 | SS-12, SS-20, SS-21, E09, E13 | `tests/host/test_codec.c` |
| `runtime` | 64/64 | SS-05, SS-06, SS-14, SS-17, SS-18, E03, E11, E13 | `tests/host/test_runtime.c` |
| **Total** | **274/274** | **0 falhas** | `scripts/test-shadowstates.lua` |

---

## 3. Build, proveniência e invariantes de segurança

- **Build PRX (`scripts/build-psp.ps1`):** aprovado em Docker `pspdev/pspdev:latest`.
- **Cross-compilação MIPS (`psp-gcc -std=c99 -O2 -G0 -Wall -Wextra -Werror -c`):** aprovada para todos os 14 novos módulos C.
- **Manifesto SHA-256:** [build-manifest.md](build-manifest.md) gerado por `luajit scripts/build-manifest.lua` (sem firmware, jogos ou dumps de RAM).
- **Offsets modernos:** tabela embutida `ss_builtin_profiles()` permanece vazia até evidência sanitizada de `HW-PERFIL`.
- **Flash:** zero escrita em `flash0:`/`flash1:`; guia GAME reversível em [`docs/INSTALACAO-GAME.md`](../../../docs/INSTALACAO-GAME.md).

---

## 4. Pendências abertas (bloqueadas por PSP real)

- **T17 (`hw_game_gate.c` / `main.c`) e T18 (suspend/resume 36 MiB em `part.9` `0x8B7E0000` + re-bind `flash1:` em RAM + alarme RTC `+5s/+4s`):** **`PASS` ao vivo no PSP-3000 (`model=8`, `devkit=0x06060010`, ARK-4 `0x00000004`, `infernocache:lru on`)** — save `8.510.616 B`, `SHA256_MATCH=True`, load OK (`resume_ms=1683`, `remount=1 f1=0x0`), configs XMB intactas e áudio normal pós-resume.
- **T20 (estresse de 30 saves de áudio × mídia rápida/lenta)** e demais células de hardware (`PSP-2000`, `PSP Go`/`ef0:`, `PRO-C2`, `LME`, `6.61` real): permanecem **`PENDENTE`** em [hardware.md](hardware.md).
- **DEB-TEC-001:** resolvido com `ss_blobs/` compilados via `bin2c` e incluídos diretamente em `hw_game_gate.c`.
