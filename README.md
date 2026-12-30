# ShadowStates (Fork Privado de PspStates-Experiment)

Fork privado de desenvolvimento e modernização do **PspStates Experiment**, plugin de *save states* em nível de kernel para jogos e homebrews nativos de **PlayStation Portable (PSP)** com memória estendida (PSP-2000, PSP-3000 e PSP Go).

> **Nota sobre o repositório:** o GitHub não permite forks privados de repositórios públicos. Este repositório é um mirror/espelho privado com o remote `upstream` apontando para o repositório público original [`PSP-Archive/PspStates-Experiment`](https://github.com/PSP-Archive/PspStates-Experiment).

---

## 🎯 Objetivo do Fork

Modernizar o código-fonte original (escrito para **4.01 M33**) para o ecossistema atual de PSP:

- Compilação limpa no toolchain moderno [`pspdev/pspdev`](https://github.com/pspdev/pspdev) (`pspsdk`).
- Compatibilidade estável com **6.60 / 6.61** e CFWs atuais (**ARK-4**, PRO-C2, LME) e **PSP Go (`ef0:`)**.
- Melhoria de estabilidade em *save/load state* (áudio após salvar, checagem de espaço livre, criação automática da pasta `SAVESTATE/`, feedback visual de erro).
- Documentação clara dos offsets/hooks específicos de firmware e do módulo `umdcache.prx`.

---

## 📚 Referências do Projeto

### Upstream e Código-Fonte
- **Repositório original (upstream):** [PSP-Archive/PspStates-Experiment](https://github.com/PSP-Archive/PspStates-Experiment)
- **Origem histórica do código importado:** [axfc.net/u/2538406](https://www.axfc.net/u/2538406) (import v1–v2 para PSP Slim)
- **Documentação original preservada:**
  - [`pspstates_v2_src/readme.txt`](./pspstates_v2_src/readme.txt)
- **Licença de terceiros (FastLZ — MIT):**
  - [`pspstates_v1_src/fastlz_license/LICENSE`](./pspstates_v1_src/fastlz_license/LICENSE)

### Ecossistema e Toolchain
- **ARK-4 CFW (padrão atual de CFW para PSP/Vita):** [PSP-Archive/ARK-4](https://github.com/PSP-Archive/ARK-4)
- **Documentação de plugins do ARK-4:** [PSP-Archive/ARK-4 Wiki — Plugins](https://github.com/PSP-Archive/ARK-4/wiki/Plugins)
- **Toolchain / SDK oficial moderno:** [pspdev/pspdev](https://github.com/pspdev/pspdev) e [pspdev/pspsdk](https://github.com/pspdev/pspsdk)
- **Biblioteca FastLZ:** usada para compressão/descompressão dos dumps de RAM (~36 MB → ~10–20 MB)
- **Lista curada da cena PSP:** [jeromeberg/awesome-psp](https://github.com/jeromeberg/awesome-psp)

### Créditos Originais
- **Autor original:** Dark_AleX (PspStates Experiment v1 e v2 para PSP Slim / 4.01 M33).
- **Preservação:** organização [PSP-Archive](https://github.com/PSP-Archive).
- **Compressão:** FastLZ (Ariya Hidayat, licença MIT).

---

## 🗂️ Estrutura do Repositório

```text
PspStates-Experiment/
├── pspstates_v1_src/                  # Código-fonte histórico da v1
│   ├── fastlz_license/LICENSE         # Licença MIT da FastLZ
│   ├── seplugins/                     # Binário legado e game.txt de referência
│   └── src/                           # Kernel plugin + subprojetos save/load_processing_data
└── pspstates_v2_src/                  # Base principal (v2: estados locais por jogo e globais)
    ├── readme.txt                     # README original completo (4.01 M33)
    ├── umdcache.prx                   # Módulo dummy legado para UMD/ISO normal mode
    ├── seplugins/                     # Binário legado e game.txt de referência
    └── src/
        ├── pspstates_v2_src/          # Plugin principal pspstates.prx
        │   ├── main.c                 # Entry point, hooks e controle de botões (HOME + L/R)
        │   ├── lslibrary.c            # Rotinas de load/save state
        │   ├── utils.c                # Utilitários auxiliares
        │   ├── save_processing_data.c # Blob embarcado de dump/compressão
        │   ├── load_processing_data.c # Blob embarcado de leitura/descompressão
        │   ├── save_processing_data_src/
        │   ├── load_processing_data_src/
        │   ├── pspstates.h
        │   ├── exports.exp
        │   ├── extras.S
        │   ├── stub.S
        │   └── Makefile
        └── umdcache_src/              # Módulo dummy umdcache.prx
```

---

## 🔧 Build (PSPSDK / pspdev)

O projeto usa módulos **kernel-mode** (`USE_KERNEL_LIBC = 1`, `USE_KERNEL_LIBS = 1`, `BUILD_PRX = 1`), com dependências em `-lpspkernel`, `-lpspuser`, `-lpspsystemctrl_kernel`, `-lpsppower` e `-lpsprtc`.

```bash
# 1) (Se alterar os blobs de compressão/descompressão)
cd pspstates_v2_src/src/pspstates_v2_src/save_processing_data_src && make
cd ../load_processing_data_src && make

# 2) Compilar o plugin principal (pspstates.prx)
cd pspstates_v2_src/src/pspstates_v2_src && make

# 3) (Opcional) Compilar o módulo dummy umdcache.prx
cd pspstates_v2_src/src/umdcache_src && make
```

> **Ambiente Windows (Docker `pspdev/pspdev`):**
```powershell
powershell -ExecutionPolicy Bypass -File scripts/build-psp.ps1
powershell -ExecutionPolicy Bypass -File scripts/build-psp.ps1 -IncludeBlobs -IncludeUmdCache
powershell -ExecutionPolicy Bypass -File scripts/build-psp.ps1 -Clean
```
> Também disponível via [`Dockerfile.psp`](./Dockerfile.psp).

---

## 🎮 Uso e Instalação (Referência)

Copie `pspstates.prx` e crie a pasta `SAVESTATE/` dentro de `ms0:/seplugins/` (ou `ef0:/seplugins/` no PSP Go).

**ARK-4 (`PLUGINS.TXT`):**
```text
game, ms0:/seplugins/pspstates.prx, on
```

**CFW legado (`GAME.TXT`):**
```text
ms0:/seplugins/pspstates.prx 1
```

**Controles (menu HOME no jogo):**
- **Salvar estado local:** `HOME` → `R` + slot (`↑ ↓ ← → □ △ × ○ START`)
- **Carregar estado local:** `HOME` → `L` + slot
- **Salvar estado global:** `HOME` → `R` + `SELECT` + slot
- **Carregar estado global:** `HOME` → `L` + `SELECT` + slot

*(Atenção: não compatível com PSP-1000 por falta de RAM extra, nem com jogos/homebrews que usam memória estendida do Slim.)*

---

## ⚠️ Limitações Conhecidas (Base v2)

- Hooks e comportamentos feitos especificamente para **4.01 M33** (incompatível com firmwares mais novos sem atualização).
- Não cria automaticamente a pasta `SAVESTATE/`.
- Não valida espaço livre no Memory Stick antes de gravar dumps (10–20 MB).
- Carregar um slot inexistente sem estado prévio em RAM resulta em tela preta.
- Possível perda de áudio após salvar estado devido à escrita longa do arquivo após retorno do sleep mode.
- Suporte apenas a `ms0:` (não trata `ef0:` do PSP Go).
- Não deve ser usado em `vsh` ou `pops`.

---

## 🔄 Sincronização com Upstream

```bash
git remote -v
# origin    https://github.com/GBShadow/ShadowStates.git (privado)
# upstream  https://github.com/PSP-Archive/PspStates-Experiment.git (público)

git fetch upstream
```
