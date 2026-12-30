# Guia de Instalação GAME (sem escrita na flash)

> Este guia cobre **apenas** escopo `GAME` para `ShadowStates` (`pspstates.prx`). Não substitui `flash0:/kd/umdcache.prx`, não habilita `VSH`/`POPS`/`always` e preserva entradas de plugins existentes.

> **Aviso de homologação:** o runtime moderno ainda possui pendências de hardware (`HW-PERFIL`, `HW-STORAGE`, `HW-RUNTIME`, `HW-AUDIO`). Nenhum perfil está homologado em PSP real até a execução da matriz em [hardware.md](../.specs/features/modernizacao-runtime/hardware.md).

## 1. Copiar o PRX

- **PSP-2000 / PSP-3000 (`ms0:`):** `ms0:/seplugins/pspstates.prx`
- **PSP Go (`ef0:` interno ou `ms0:` cartão):** escolha **apenas um** volume (`ef0:/seplugins/pspstates.prx` ou `ms0:/seplugins/pspstates.prx`).
- **PSP-1000 (Fat):** **não suportado** — o plugin recusa inicialização por ausência de RAM estendida (`RAM_UNAVAILABLE`).

Não copie `umdcache.prx` para `flash0:/kd/`.

## 2. Habilitar apenas em `GAME`

### ARK-4 (`PLUGINS.TXT`)

Acrescente **uma** linha no arquivo ativo (`??0:/SEPLUGINS/PLUGINS.TXT` ou `??0:/PSP/SAVEDATA/ARK_01234/PLUGINS.TXT`), mantendo comentários e demais plugins intactos:

```text
game, ms0:/seplugins/pspstates.prx, on
```

Ou, no PSP Go instalado na memória interna:

```text
game, ef0:/seplugins/pspstates.prx, on
```

### PRO-C2 / LME (`GAME.TXT`)

Acrescente **uma** linha em `??0:/SEPLUGINS/GAME.TXT`, mantendo demais linhas intactas:

```text
ms0:/seplugins/pspstates.prx 1
```

Ou, no PSP Go instalado na memória interna:

```text
ef0:/seplugins/pspstates.prx 1
```

## 3. Controles (com menu HOME aberto)

- **Salvar:** `R` + botão de slot (`u/d/l/r/q/t/x/c/s`).
- **Carregar:** `L` + botão de slot (`u/d/l/r/q/t/x/c/s`).
- **Slot global:** adicione `SELECT`.
- Os slots ficam em `<dispositivo-do-PRX>:/seplugins/SAVESTATE/` (sem fallback entre `ms0:` e `ef0:`).

## 4. Remoção reversível

1. Remova ou desabilite (`off` / `0`) **apenas** a linha do `pspstates.prx` em `PLUGINS.TXT` ou `GAME.TXT`.
2. Reinicie o jogo/sessão.
3. Os arquivos de slot em `SAVESTATE/` são preservados por padrão; apague-os manualmente apenas se desejar liberar espaço.
