# Contexto da modernização de runtime

**Data:** 2026-12-29. **Status:** rascunho para revisão, não aprovado para Execute.
**Spec:** [spec.md](spec.md).

## Fronteira solicitada

Modernizar o kernel plugin v2 para firmware 6.60/6.61 e ARK-4, PRO-C2 e LME; avaliar RAM e diferenças de PSP-2000, PSP-3000 e PSP Go; suportar `ef0:`; impedir falhas de armazenamento/load; investigar e corrigir perda de áudio; definir validação e instalação sem flash manual. Entregar Specify, Design e Tasks agora, sem código.

## Fatos e origem

- `AGENTS.md` foi fornecido no contexto da sessão. `README.md` e `pspstates_v2_src/readme.txt` descrevem a base experimental 4.01 M33.
- O solicitante já comprovou build/link Docker com GCC 15.2.0, commit `1095597`. Isso não prova execução, compatibilidade, reconstrução dos blobs ou correção do áudio.
- `main.c` restringe modelo a 1 e instala hooks por offsets 4.01. `utils.c` ignora resultados de leitura/gravação; `load_thread` termina após uma carga. As regiões fixas dos blobs exigem validação além de remover o filtro de modelo.
- O README legado relata a perda de áudio e sugere escrita longa como causa. A causa atual continua hipótese; não foi reproduzida nesta sessão.
- Laya MCP: `laya_skill_read(name: spec-driven)` retornou a skill global 3.3.0. `laya_memory_search` consultou ShadowStates e PspStates-Experiment; o fallback local não trouxe precedente técnico pertinente de PSP. Resultados genéricos não fundamentam offsets ou suporte.
- Context7 retornou `/pspdev/pspsdk`; a pesquisa ARK-4 não retornou biblioteca pertinente. Fontes primárias complementares estão no design.
- Não foram localizados testes de produto nem `.specs` prévia. Os Makefiles não definem lint/teste de produto. A governança pede evidência do caminho real.

## Decisões fornecidas pelo usuário

- Manter o escopo integral dos seis grupos de problemas.
- Usar Laya MCP para a skill e consultar memória relevante.
- Criar `.specs/features/` e `STATE.md`.
- Parar para revisão antes de implementar.

## Áreas não discutidas: pressupostos, não aprovações

| Área | Padrão proposto | Consequência a revisar |
| --- | --- | --- |
| Arquitetura | Perfis exatos de ambiente, resolução simbólica quando disponível, padrões de instrução limitados ao módulo conhecido | Menor risco que busca livre; exige homologar cada perfil |
| Estados antigos | Rejeitar v1/v2 sem envelope novo, sem migração automática | Perde carga de saves antigos; evita restaurar plugin/kernel antigo |
| Segurança | Hash de integridade e compatibilidade estrita; sem assinatura criptográfica de estados | Detecta corrupção acidental, não garante autenticidade |
| Estados globais | Preservar local/global e nove slots; global exige mesmo ambiente e mídia/caminhos registrados | Não é portabilidade entre aparelhos, CFWs ou firmwares |
| Armazenamento | Raiz do dispositivo de onde o PRX foi carregado; Go aceita `ef0:` ou `ms0:` | Sem fallback oculto ou cópia entre dispositivos |
| Sobrescrita | Temporário validado e backup recuperável antes de publicar novo slot | Consome espaço adicional e depende de semântica FAT a provar |
| PSP-1000 | Recusa segura; novo mecanismo sem RAM extra fora do escopo | Não anunciar suporte ao 1000 |
| Outros modelos com RAM estendida | Avaliação explícita por capacidade; não habilitar IDs desconhecidos | E1000 e revisões adicionais recebem conclusão documentada, não suporte implícito |
| Testes | Harness C isolado para lógica e I/O injetável; automação Lua/LuaJIT; homologação em hardware | Comandos de teste novos são propostos, ainda inexistentes |
| Hardware | Todas as células válidas 2000/3000/Go × 6.60/6.61 × três CFWs são alvo | Falta de aparelho não transforma célula em aprovada nem reduz o escopo |
| Emulador | PPSSPP apenas para harness user-mode complementar | Não substitui kernel, sleep ou áudio em PSP real |

Não houve entrevista nem delegação de Execute. A solicitação de rascunho completo substitui as aprovações intermediárias apenas para elaborar estes documentos; nenhuma escolha acima foi atribuída ao usuário.

## Revisão necessária

Revisar os padrões acima, a alternativa recomendada no design, a matriz de testes e ferramentas em Tasks. Confirmar tipos de teste e meios de executar os gates antes de Execute. Se o mecanismo seguro de hooks/RAM/commit se mostrar inviável, registrar evidência e revisar o design com o usuário, sem trocar por offsets adivinhados ou reduzir o escopo.
