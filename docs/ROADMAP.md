# Roadmap & Sugestões Futuras — ShadowStates

Este documento registra evoluções e pendências fora da entrega validada no **PSP-3000 · 6.61 ARK-4 cIPL (`devkit=0x06060010`, `model=8`, `ms0:`)**.

> **Referência do estado atual:** ver [`.specs/features/modernizacao-runtime/hardware.md`](../.specs/features/modernizacao-runtime/hardware.md), [`.specs/features/modernizacao-runtime/build-manifest.md`](../.specs/features/modernizacao-runtime/build-manifest.md) e [`docs/INDEX.md`](./INDEX.md).

---

## 1. Matriz de hardware / CFW pendente (`PENDENTE`)

| Ambiente | O que validar |
| --- | --- |
| **PSP-3000 · `ms0:` mídia lenta** | Repetir bateria de 30 saves contínuos (`T20`) em cartão/adaptador mais lento para comparar latência de I/O e áudio. |
| **PSP-2000 · `ms0:`** | `HW-PERFIL`, `HW-STORAGE`, `HW-RUNTIME`, `HW-AUDIO` (6.60 e 6.61). |
| **PSP Go · `ef0:` / `ms0:`** | Detecção de raiz por origem (`argp`), `sceIoDevctl("ef0:", 0x02425818, ...)`, rename/sync em FAT real e isolamento sem fallback. |
| **PRO-C2 e LME (6.60 / 6.61)** | Ativação via `GAME.TXT`, resolução dinâmica de stubs e retorno limpo do `sceSysconPowerSuspend`. |
| **PSP-1000 (controle negativo)** | Confirmar recusa segura (`RAM_UNAVAILABLE`) em hardware físico. |

---

## 2. Performance e formato

| Item | Descrição | Complexidade | Notas / cuidados |
| --- | --- | --- | --- |
| **Alternativa leve ao SHA-256 (`SHSTV2`)** | Avaliar checksum não-criptográfico (ex.: CRC32 / XXH32) para reduzir os ~`1,2 s` de verificação no `LOAD pre` (`1,94 s` → ~`0,75 s`). | Baixa | Trade-off entre integridade contra corrupção acidental vs digest SHA-256; exige nova versão de envelope. |
| **Margem dinâmica em saves muito pesados (>12 MB)** | Validar `SAVE=+4s` em títulos que geram >12 MB comprimidos; subir para `+5s` se algum jogo apertar. | Baixa | `SAVE` já teve queda de `3266 → 2018 ms` em `~8,3 MB` (`-38%`). |
| **Otimização adicional do FastLZ** | Avaliar `HASH_LOG=11` (8 KiB, metade do D-cache Allegrex) em jogos reais para medir razão de compressão × tempo. | Baixa | Validar sempre com `test_codec` e em hardware real. |

---

## 3. Usabilidade e manutenção

- **Localização completa do OSD:** permitir alternar textos do banner entre `PT-BR` e `EN` (ex.: em tempo de build ou configuração externa).
- **Confirmação extra em `DELETE` / preview de metadados:** opcionalmente exibir tamanho do slot ocupado (ex.: `8.2 MB`) ao segurar `L+R` ou `R`/`L`.
- **Remoção do utilitário de sondagem (`tools/ss_probe/`):** arquivar ou remover após expansão da matriz de modelos.
- **Compatibilidade com outros plugins de display:** validar convivência do hook `sceDisplaySetFrameBuf` quando outro plugin (`cwcheat`, HUD, etc.) patcheia a syscall antes do ShadowStates.
