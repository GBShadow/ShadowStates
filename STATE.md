# Estado do ShadowStates

**Objetivo ativo:** executar a modernização de runtime de `pspstates.prx` (fase Execute autorizada).

- [Estado canônico, restrições e próximo passo](.specs/STATE.md).
- [Specify: requisitos e aceite](.specs/features/modernizacao-runtime/spec.md).
- [Contexto: hipóteses para revisão](.specs/features/modernizacao-runtime/context.md).
- [Design: arquitetura e validação](.specs/features/modernizacao-runtime/design.md).
- [Tasks: tarefas atômicas e gates](.specs/features/modernizacao-runtime/tasks.md).
- [Perfis candidatos (T1)](.specs/features/modernizacao-runtime/profiles.md).

**Progresso:** **T17, T18, OSD visual, T20 (`ms0:` atual) e otimização perf (R1–R3) PASS AO VIVO em PSP-3000 (`model=8`, `0x06060010`, ARK-4)** — `c` **-38%** (`3266 → 2018 ms` @ ~8,3 MB; `2411 → 1490 ms` @ ~5,6 MB), `seal` SHA-256 **-37%** (`~1950 → 1214 ms`), `SAVE wall` **`7,04–7,46 s`** (`+4s`), `LOAD` **`pre=1,94 s` + `wall=5,97 s`** (`+2s`, piso HW ~5,9 s); `ULJM05479_u.bin` (`8.279.066 B`, `SHA256_MATCH=True`), `rm=1 f1=0x0`, áudio e XMB intactos. Mídia lenta e demais aparelhos/CFWs seguem `PENDENTE` em [hardware.md](.specs/features/modernizacao-runtime/hardware.md).
