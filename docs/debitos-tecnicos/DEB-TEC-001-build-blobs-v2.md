---
id: "DEB-TEC-001"
title: "Build do PRX v2 não comprova regeneração dos blobs"
date: "2026-12-29"
last_updated: "2026-12-29"
verified_at: "2026-12-29"
severity: "alta"
status: "resolvido"
category: "debitos-tecnicos"
tags: ["debito-tecnico"]
scope: "projeto"
project: "ShadowStates"
immutable: true
evidence: "verificado"
source_refs:
  - repo: "ShadowStates"
    path: "scripts/build-psp.ps1"
  - repo: "ShadowStates"
    path: "pspstates_v2_src/src/pspstates_v2_src/Makefile"
  - repo: "ShadowStates"
    path: "pspstates_v2_src/src/pspstates_v2_src/save_processing_data_src/Makefile"
  - repo: "ShadowStates"
    path: "pspstates_v2_src/src/pspstates_v2_src/load_processing_data_src/Makefile"
---

# DEB-TEC-001: Build do PRX v2 não comprova regeneração dos blobs

## Descrição do problema

O build padrão do PRX compila os arrays C de save/load já presentes no diretório principal. `-IncludeBlobs` chama os subprojetos; seus Makefiles apontam para `C:/pspsdk/bin` e escrevem os arrays gerados em seus diretórios, sem regra que os conecte aos objetos do PRX principal. Essa separação é visível nas regras de build; não foi reproduzida uma falha de execução em PSP.

## Impacto e risco

É possível alterar o codec ou o código de retomada e continuar linkando um PRX que executa bytes diferentes dos novos fontes. O build principal aprovado não valida os blobs regenerados nem garante que suas correções estão no artefato entregue.

## Correção prevista

A tarefa T13 da [modernização de runtime](../../.specs/features/modernizacao-runtime/tasks.md) deve ligar a geração de ambos os blobs ao PRX e provar tamanhos, bytes incorporados e proveniência em build limpo. Até lá, o débito permanece aberto.

## ✅ Resolução

Resolvido em 2026-12-30 com o novo pipeline `ss_blobs/` (`save_blob.c`, `load_blob.c`, `save_entry.S`, `load_entry.S`, `cache_ops.S`, `linkfile.l` em `0x8B7E0000`), gerando `ss_save_blob.c` (5.960 bytes) e `ss_load_blob.c` (1.808 bytes) diretamente via `bin2c` em Docker `pspdev/pspdev:latest` e incluindo-os diretamente em `hw_game_gate.c` (eliminando arrays obsoletos). Validado em hardware real PSP-3000 (`model=8`, ARK-4): `save_selftest st=1`, save de 36 MiB (`SHSTV1` `8.510.616 B`) e load OK (`resume_ms=1683`).
