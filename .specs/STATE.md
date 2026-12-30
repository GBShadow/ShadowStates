# STATE

## Decisions

Nenhuma decisão de implementação aprovada. As alternativas e os padrões propostos estão em [design.md](features/modernizacao-runtime/design.md). Não promover hipóteses a decisões vigentes antes da revisão.

Restrições já fornecidas: trabalhar sobre a v2; manter a v1 histórica; cobrir 6.60/6.61, ARK-4/PRO-C2/LME, PSP-2000/3000/Go e `ef0:`; não implementar nesta entrega; scripts novos em Lua/LuaJIT.

## Handoff

- **Feature**: [modernizacao-runtime](features/modernizacao-runtime/spec.md).
- **Phase / Task**: Execute concluído e **otimização de performance (R1–R3) verificada AO VIVO em PSP-3000 (`model=8`, `devkit=0x06060010`, ARK-4 `0x00000004`)** — `c` **-38%** (`2411→1490 ms` @ 5,6 MB, `3266→2018 ms` @ 8,3 MB), `seal` **-37%** (`1273→827 ms` @ 5,6 MB, `~1950→1214 ms` @ 8,3 MB), `SAVE wall=7043–7461 ms` (`+4s`), `LOAD pre=1940 ms + wall=5971–5974 ms` (`+2s`, piso HW ~5,9s), `ULJM05479_u.bin` (`8.279.066 B`, `SHA256_MATCH=True`).
- **Completed**: T1–T19, T20 (mídia `ms0:` atual), T21–T23 + sensor T24 + otimização R1–R3 (FastLZ `HASH_LOG=12` + 3B hash + 4B runs, SHA-256 `w[16]` desenrolado + `__builtin_bswap32`, telemetria `LOAD` em `part.9`, alarmes `SAVE=+4s`/`LOAD=+2s`).
- **In-progress**: Nenhuma tarefa ativa.
- **Next step**: Opcional — validar `SAVE=+4s` em bateria pesada (>11 MB) ou subir para `+5s` se algum jogo incompressível apertar; opcionalmente substituir SHA-256 por CRC32/XXH32 **somente se** o usuário quiser cortar mais ~1,1 s do `LOAD pre` (mudaria `SHSTV1`). Demais aparelhos/mídias em `hardware.md` seguem `PENDENTE`.
- **Blockers**: Demais combinações de hardware/mídia da matriz (`hardware.md`) aguardam aparelhos/cartões físicos.
- **Baseline**: `pspstates.prx` (`87.482` B), blobs `5936/2216` B (`build_id=t18-part8`, zero warnings, `DEB-TEC-001` resolvido).
- **Notas locais**: `D:\SEPLUGINS\SAVESTATE\` contém `ULJM05479_u.bin` (`8.279.066 B`) e `globalstate_u.bin` (`5.564.201 B`). Plugin ativo apenas em `GAME` em `D:\PSP\SAVEDATA\ARK_01234\PLUGINS.TXT`.
- **Uncommitted files**: documentação prévia preservada (`README.md`, `docs/INDEX.md`, `docs/debitos-tecnicos/DEB-TEC-001-build-blobs-v2.md`, `STATE.md`, `.specs/STATE.md`, `spec.md`, `context.md`, `design.md`, `tools/ss_probe/`).
- **Branch**: `main`.

O [STATE.md da raiz](../STATE.md) é a porta de entrada exigida pelo projeto; este arquivo concentra decisões e handoff spec-driven. Não há `validation.md`: ainda não houve implementação nem verificação de runtime.
