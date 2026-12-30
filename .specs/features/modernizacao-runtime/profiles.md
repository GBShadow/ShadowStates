# Perfis Candidatos de Runtime — Dossiê T1

**Status:** Draft técnico de qualificação documental. **Nenhum perfil está homologado em hardware neste commit.**
**Requisitos:** SS-01, SS-24. **Caso de borda:** E01.
**Base inspecionada:** `pspstates_v2_src/src/pspstates_v2_src/main.c`, `pspstates.h`, `lslibrary.c`, `utils.c`, PSPSDK e fontes públicas de ARK-4, PRO-C2 e LME.

> Regra de integridade: nenhum offset legado (`4.01 M33`) e nenhum offset moderno inferido é habilitado por este dossiê. Cada célula abaixo distingue o que foi **confirmado** em fonte pública/código do que permanece **ausente**, **indisponível** ou **pendente** de coleta sanitizada em PSP real (`HW-PERFIL`).

---

## 1. Resumo dos candidatos (firmware × CFW)

| Perfil candidato | Firmware | CFW | Distribuição pública | APIs de identidade | Dois alvos de hook | ABI de retorno | Estado T1 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `660-ark4` | `6.60` (`0x06060010`) | ARK-4 (`0x00000004`) | Confirmada em hardware real PSP-3000 (`model=8`) | Confirmadas em hardware (`argp=ms0:/seplugins/ss_probe.prx`, `sctrlHENFindFunction` OK) | `sceImpose_Driver`: `j sceCtrlPeekBufferPositive` único (`j_count=1`, `j_off=0x9348`, `target_j=0x0A039C78`); `scePowerRequestSuspend` resolvido em `0x880EC7DC` | Pendente (`HW-RUNTIME`) | **ALVO IMPOSE CONFIRMADO (sem offset fixo)** |
| `661-ark4` | `6.61` (`0x06060110`) | ARK-4 | Confirmada em releases `PSP-Archive/ARK-4` | Confirmadas em API pública (`systemctrl`) | Pendente (`HW-PERFIL`) | Pendente (`HW-PERFIL`) | **PENDENTE (hardware)** |
| `660-proc2` | `6.60` (`0x06060010`) | PRO-C2 | Confirmada em arquivo histórico (`Coldbird/procfw` / `PSP-Archive`) | Confirmadas em API pública (`systemctrl`) | Pendente (`HW-PERFIL`) | Pendente (`HW-PERFIL`) | **PENDENTE (hardware)** |
| `661-proc2` | `6.61` (`0x06060110`) | PRO-C2 | Confirmada em arquivo histórico (`PSP-Archive` / forks 6.61) | Confirmadas em API pública (`systemctrl`) | Pendente (`HW-PERFIL`) | Pendente (`HW-PERFIL`) | **PENDENTE (hardware)** |
| `660-lme` | `6.60` (`0x06060010`) | LME | Confirmada em arquivo histórico (ME/LME) | Confirmadas em API pública (`systemctrl`) | Pendente (`HW-PERFIL`) | Pendente (`HW-PERFIL`) | **PENDENTE (hardware)** |
| `661-lme` | `6.61` (`0x06060110`) | LME | Confirmada em arquivo histórico (ME/LME 6.61) | Confirmadas em API pública (`systemctrl`) | Pendente (`HW-PERFIL`) | Pendente (`HW-PERFIL`) | **PENDENTE (hardware)** |

> Revisão exata (hash/release/build string) de cada CFW instalado deve ser coletada diretamente do ambiente autorizado no roteiro `HW-PERFIL`. Um rótulo genérico `6.61` não basta para ativar perfil em `runtime_profile.c`.

---

## 2. APIs públicas de identificação e resolução

| Finalidade | Interface | Origem | Evidência / Status |
| --- | --- | --- | --- |
| Runlevel GAME | `sceKernelInitKeyConfig() == PSP_INIT_KEYCONFIG_GAME` | `pspinit.h` (PSPSDK), `main.c:96,115` | **Confirmado** (fonte do repositório e SDK) |
| Modelo de hardware | `sceKernelGetModel()` | `pspsysmem_kernel.h` (PSPSDK), NID `0x07C586A1` | **Confirmado** (API existe; mapeamento exato de IDs modernos exige validação no aparelho — ver tabela de modelos abaixo) |
| Partições de memória | `sceKernelQueryMemoryPartitionInfo()` / `sceKernelAllocPartitionMemory()` | `pspsysmem_kernel.h` / `pspsysmem.h` | **Confirmado** (contrato do SDK; ocupação real por CFW/cache é **pendente** de `T4`/`HW-PERFIL`) |
| Resolução dinâmica por módulo/lib/NID | `sctrlHENFindFunction(modname, libname, nid)` | `systemctrl.h` (ARK-4 / PRO / ME) | **Confirmado** em fonte pública (`PSP-Archive/ARK-4`) |
| Configuração do CFW | `sctrlSEGetConfig(SEConfig *config)` | `systemctrl.h` (ARK-4 / PRO / ME) | **Confirmado** em fonte pública (`core/stargate/gamefix.c`) |
| Handler de início de módulo | `sctrlHENSetStartModuleHandler(STMOD_HANDLER)` | `systemctrl.h`, `main.c:139` | **Confirmado** (encadear `previous(module)` exatamente uma vez) |
| Espaço livre em armazenamento | `sceIoDevctl("ms0:" \| "ef0:", 0x02425818, &pbuf, sizeof(pbuf), NULL, 0)` | `pspiofilemgr_devctl.h` / uso PSPSDK | **Confirmado** como comando de consulta de clusters; semântica exata em kernel para `ef0:` no PSP Go é **pendente** de `T6`/`HW-STORAGE` |
| Versão de firmware | `sceKernelDevkitVersion()` | `pspsysmem_kernel.h` | **Confirmado** (API do SDK; comparação exata com `0x06060010`/`0x06060110` a confirmar em aparelho) |

### Modelos de hardware (referência inicial, não habilitação automática)

| Modelo | Retorno comum reportado | Política de T1 | Observação |
| --- | --- | --- | --- |
| PSP-1000 (Fat) | `0` | **Recusar** (`RAM_UNAVAILABLE`) | 32 MiB; sem região de staging exigida pelo desenho |
| PSP-2000 (Slim) | `1` | Candidato (`HW-PERFIL` obrigatório) | Base legada usava `model == 1` (`main.c:115`) |
| PSP-3000 (Brite) | `2` | Candidato (`HW-PERFIL` obrigatório) | Não aceitar apenas por `model != 0` |
| PSP Go (N1000) | `4` | Candidato (`HW-PERFIL` obrigatório) | Possui `ef0:` interno; validar ambos `ms0:` e `ef0:` |
| PSP-E1000 (Street) | Variável em literatura pública (`5`/`10`/etc.) | **Recusar** até prova em `T4`/`T23` | Literatura pública diverge; não codificar ID sem coleta real |
| Desconhecido | Qualquer outro | **Recusar** (`UNSUPPORTED_ENV`) | Falha segura obrigatória |

---

## 3. Origem do PRX (armazenamento)

- A assinatura padrão `int module_start(SceSize args, void *argp)` recebe os argumentos de inicialização do módulo pelo loader do CFW.
- Quando carregado como plugin de `PLUGINS.TXT` (`ARK-4`) ou `GAME.TXT` (`PRO-C2`/`LME`), a origem esperada é um caminho completo iniciando por `ms0:/` ou `ef0:/`.
- **Invariante SS-07:** não inferir o volume a partir do jogo em execução (`sceKernelInitFileName()`), nem usar fallback automático `ef0:` → `ms0:` ou vice-versa.
- **Pendente (`HW-PERFIL`):** confirmar em cada um dos três CFWs (`ARK-4`, `PRO-C2`, `LME`) se `argp` carrega sempre a string NUL-terminada com o prefixo `ms0:/` ou `ef0:/` e se `args` inclui o terminador. Caso ausente ou inválido em um perfil, `state_path.c` (T5) deve recusar com `STORAGE_UNAVAILABLE`.

---

## 4. Alvos de hook e ABI de retorno (sem offsets habilitados)

Na base legada `4.01 M33` (`main.c:96-152`), dois alvos são modificados:

| Alvo legado (`main.c`) | Módulo | Offset legado (PROIBIDO em 6.60/6.61) | Estratégia moderna (T2/T3) | Status em 6.60/6.61 |
| --- | --- | --- | --- | --- |
| Patch de input (`sceCtrlPeekBufferPositivePatched`) | `sceImpose_Driver` | `text_addr + 0x7E74` | Resolver dinamicamente por perfil exato (export/import ou padrão contextual único e mascarado dentro de `sceImpose_Driver`) | **Ausente / Pendente (`HW-PERFIL`)** |
| Patch de suspend (`HijackPowerModuleForSaveState` / `LoadState`) | `scePower_Service` | `text_addr + 0x25A0` (continuação `+0x25A8`) | Resolver dinamicamente por perfil exato; conferir 2 words originais, alinhamento de 4 bytes, ausência de delay slot perigoso e endereço de continuação | **Ausente / Pendente (`HW-PERFIL`)** |

### Pré-condições de segurança para T2/T3 (E01)

1. Módulo ausente → rejeitar plano (`HOOK_MISMATCH`), zero escritas.
2. `0` candidatos ou `>= 2` candidatos → rejeitar plano (`HOOK_MISMATCH`), zero escritas.
3. Endereço desalinhado (`& 3 != 0`) ou fora de `[text_addr, text_addr + text_size - 8]` → rejeitar plano.
4. Instruções no alvo divergem do padrão/máscara do perfil → rejeitar plano.
5. Ordem de carregamento: tratar tanto módulo já carregado antes de `module_start` quanto módulo iniciado posteriormente via `OnModuleStart` (encadeando `previous(module)` exatamente uma vez).
6. ABI de retorno de `HijackPowerModuleForSaveState` / `LoadState`: o salto de retorno (`power_jump_addr`) e a preservação de registradores/contexto só podem ser habilitados após confirmação em hardware real (`T18`).

---

## 5. Formatos de instalação documentados (referência para T22)

- **ARK-4** (`??0:/SEPLUGINS/PLUGINS.TXT` ou `??0:/PSP/SAVEDATA/ARK_01234/PLUGINS.TXT`): CSV `runlevel, path, switch`, ex.:
  - `game, ms0:/seplugins/pspstates.prx, on`
  - `game, ef0:/seplugins/pspstates.prx, on`
- **PRO-C2 / LME** (`??0:/SEPLUGINS/GAME.TXT`): sintaxe tradicional `<path> <switch>`, ex.:
  - `ms0:/seplugins/pspstates.prx 1`
  - `ef0:/seplugins/pspstates.prx 1`
- Escopo estritamente `GAME`; nunca `VSH`, `POPS` ou `always`. Sem substituição de `flash0:/kd/umdcache.prx`.

---

## 6. Referências públicas

- Repositório e Wiki ARK-4 (`Plugins`, `Releases`, `core/stargate/gamefix.c`): https://github.com/PSP-Archive/ARK-4 e https://github.com/PSP-Archive/ARK-4/wiki/Plugins
- PSPSDK (`pspsysmem_kernel.h`, `pspiofilemgr_devctl.h`): https://github.com/pspdev/pspsdk
- Código legado do projeto: `pspstates_v2_src/src/pspstates_v2_src/main.c`, `pspstates.h`, `lslibrary.c`, `utils.c`.

---

## 7. Checklist de pendências para `HW-PERFIL` (desbloqueia ativação em T17/T18)

- [ ] Coletar revisão exata (`devkit`, build/release string CFW, `sceKernelGetModel()`, `argp` de `module_start`) em cada célula acessível de `PSP-2000/3000/Go × 6.60/6.61 × ARK-4/PRO-C2/LME`.
- [ ] Validar assinatura/padrão único de `sceImpose_Driver` e `scePower_Service` por célula (sem gravar dumps de firmware no repositório).
- [ ] Confirmar ABI de retorno, preservação de delay slot e política de cache (`sceKernelDcacheWritebackAll`/`sceKernelIcacheClearAll`).
- [ ] Confirmar em PSP Go real o comportamento de `sceIoDevctl("ef0:", 0x02425818, ...)` em kernel mode.
- [ ] Confirmar política de recusa para `PSP-1000` e avaliar `PSP-E1000` (se hardware estiver disponível).

**Disposição T1:** qualificação documental concluída com fontes públicas verificadas e **zero offsets hipotéticos habilitados**. O código de host (`T2–T16`) pode prosseguir usando perfis sintéticos nos testes; a ativação real em kernel (`T17/T18`) permanece bloqueada para qualquer perfil sem linha `HW-PERFIL` preenchida.
