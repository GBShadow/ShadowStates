# Modernização de runtime do ShadowStates — Specification

**Status:** Draft, aguardando revisão. **Escopo:** complexo. **Entrega atual:** Specify + Design + Tasks, sem Execute.
**Base:** v2; build/link informado no commit `1095597`. **Contexto:** [context.md](context.md).

Os títulos estruturais em inglês mantêm compatibilidade com os validadores da skill; o conteúdo de produto está em português. `SHALL` expressa obrigação e os conectores EARS definem gatilho/estado/erro.

## Problem Statement

A v2 compila no toolchain moderno, mas continua acoplada ao kernel 4.01 M33, modelo Slim e `ms0:`. Hooks não validados, acesso a RAM fixa e I/O sem resultado verificado tornam salvar/carregar arriscado em ambientes modernos. A modernização deve estabelecer compatibilidade demonstrável, recusar ambientes desconhecidos e impedir a restauração de dados ausentes, incompletos ou incompatíveis.

## Goals

- [ ] Homologar as combinações válidas de PSP-2000/3000/Go, 6.60/6.61 e ARK-4/PRO-C2/LME, sem equiparar build a suporte.
- [ ] Salvar/carregar os nove slots locais e globais com `ms0:` e `ef0:`, sem carregar RAM residual em erro.
- [ ] Preservar slot anterior em falha de gravação e impedir overflow de staging/compressão/descompressão.
- [ ] Eliminar perda de áudio nos cenários homologados, com diagnóstico reproduzível.
- [ ] Publicar instalação somente GAME, sem substituição de `flash0:/kd/umdcache.prx`, e evidência por requisito.

## Out of Scope

| Recurso | Motivo |
| --- | --- |
| Suporte operacional ao PSP-1000 | Estratégia atual depende de RAM adicional; documentar e recusar |
| VSH, POPS, Vita/ePSP/Adrenaline | Não fazem parte do kernel GAME alvo |
| Migrar estados v1/v2/4.01 ou carregar entre firmwares/CFWs/builds diferentes | Snapshot restaura kernel e o próprio plugin |
| Cloud, compartilhamento de snapshots, criptografia ou assinatura de snapshots | Não necessários para integridade local; snapshots contêm material sensível |
| Instalar/trocar CFW, flashing e reversão de proteções criptográficas | Só integração com CFW já autorizado e instalado |
| Portar para ARK-5 | ARK-4 continua alvo solicitado; referência atual arquivada não altera escopo |
| Reescrever integralmente motor de snapshot ou adotar arquitetura de serviços | Reusar C/assembly e corrigir seams necessários |

## Assumptions & Open Questions

| Assumption / decision | Chosen default | Rationale | Confirmed? |
| --- | --- | --- | --- |
| A1 — arquitetura | Perfis exatos e resolução limitada ao módulo conhecido | Recusar desconhecido antes de escrever código em memória | Não; proposta |
| A2 — compatibilidade de dados | Envelope novo; rejeitar saves legados e identidade de ambiente divergente | Evitar self-downgrade e restauração de kernel incompatível | Não; proposta |
| A3 — raiz de armazenamento | Dispositivo do PRX, apenas `ms0:`/`ef0:`, sem fallback | Previsibilidade no Go com ambos presentes | Não; proposta |
| A4 — commit persistente | Temporário + backup recuperável, condicionado à prova do filesystem | Não prometer atomicidade de rename/substituição sem teste | Não; proposta |
| A5 — espaço | Pior caso admitido pelo staging mais uma unidade de alocação, nunca 20 MB fixos | Compressão varia e o arquivo anterior permanece alocado | Não; proposta |
| A6 — áudio | Corrigir causa após medição, começando por I/O em blocos com yield | Hipótese histórica não prova causa nem solução | Não; proposta |
| A7 — homologação | Toda combinação válida alvo exige hardware; indisponibilidade bloqueia conclusão | Evitar matriz de suporte fictícia | Não; proposta |
| A8 — testes | C isolado + Lua/LuaJIT + hardware; PPSSPP complementar | Não há framework/testes existentes a preservar | Não; proposta |
| A9 — instalação/aparelho | Vincular à instalação local com token não secreto; não prometer atestação física | Impedir mistura acidental; cópia deliberada do token não é barrada por hash | Não; proposta |
| A10 — revisão | Artefatos completos em Draft; sem commits, Execute ou aprovação implícita | Solicitação explícita desta entrega | Sim; pedido do usuário |
| A11 — modelos adicionais | Avaliar capacidade e registrar decisão antes de habilitar | RAM física não garante regiões exclusivas nem ABI correta | Não; proposta |

**Open questions: none** — todas as escolhas não confirmadas têm padrão e justificativa acima. Incertezas de viabilidade são gates de investigação em Tasks, não fatos afirmados de suporte. Revisar pressupostos antes de Execute.

## User Stories

### P1: Inicializar sem corromper o ambiente

**User Story:** Como usuário de PSP com CFW moderno, quero ativar o plugin somente onde hooks e memória forem seguros.
**Prioridade:** P1, bloqueia qualquer save/load.
**Acceptance Criteria**:
1. WHEN o plugin inicia em GAME THEN o ShadowStates SHALL habilitar operações apenas para perfil identificado de firmware 6.60/6.61 e revisão exata de ARK-4, PRO-C2 ou LME registrada no manifesto de homologação. (SS-01)
2. IF um módulo está ausente, o alvo de hook não é único, as instruções esperadas divergem ou a instalação falha THEN o ShadowStates SHALL deixar o conjunto de hooks no estado original, com zero patch parcial ativo. (SS-02)
3. WHEN um PSP-2000, PSP-3000 ou PSP Go é identificado THEN o ShadowStates SHALL decidir a elegibilidade pelo mapa de RAM e capacidade do perfil, sem usar apenas a condição `model == 1`. (SS-03)
4. IF o modelo é PSP-1000, o modelo/perfil é desconhecido, ou qualquer região de staging/scratch não tem exclusividade comprovada THEN o ShadowStates SHALL recusar save/load antes de tocar essas regiões. (SS-04)

**Independent Test:** Iniciar com perfis sintéticos corretos, ausentes, ambíguos e RAM ocupada; observar decisão, bytes originais e ausência de suspend. Confirmar perfis aceitos em hardware.

### P1: Manter os controles previsíveis

**User Story:** Como jogador, quero os mesmos slots sem operações simultâneas ou comandos repetidos.
**Acceptance Criteria**:
1. WHEN HOME está aberto e ocorre uma nova combinação válida THEN o ShadowStates SHALL mapear R para save e L para load, SELECT para global e os nove botões para `u/d/l/r/q/t/x/c/s`, preservando slot local por identidade do conteúdo. (SS-05)
2. WHILE uma operação está ativa ou a combinação anterior continua pressionada THEN o ShadowStates SHALL rejeitar novas operações com `BUSY` sem mudar o slot, caminho ou geração da operação ativa. (SS-06)

**Independent Test:** Exercitar nove slots × local/global × save/load, L+R simultâneos e botão mantido; cada combinação aceita cria exatamente uma operação.

### P1: Persistir com segurança em Memory Stick e PSP Go

**User Story:** Como usuário, quero salvar sem preparar diretórios e sem destruir meu slot anterior.
**Acceptance Criteria**:
1. WHEN o plugin determina o destino THEN o ShadowStates SHALL usar `dispositivo-do-PRX:/seplugins/SAVESTATE/`, aceitando `ms0:` ou `ef0:` e recusando origem indeterminada sem fallback silencioso. (SS-07)
2. WHEN um save encontra o diretório ausente THEN o ShadowStates SHALL criá-lo antes de suspender, tratando diretório existente como sucesso e erro de criação como `STORAGE_UNAVAILABLE`. (SS-08)
3. IF o espaço disponível é desconhecido ou menor que a reserva conservadora definida no design THEN o ShadowStates SHALL recusar o save com `NO_SPACE` ou `SPACE_UNKNOWN` antes de suspender ou truncar arquivos. (SS-09)
 4. IF uma gravação, sincronização, fechamento ou publicação falha antes do commit THEN o ShadowStates SHALL preservar a geração anterior quando válida; se não havia slot válido, nenhum arquivo parcial se torna o slot. (SS-10)

**Independent Test:** Usar dispositivos injetáveis com pasta ausente/existente, apenas `ef0:`, ambos presentes, sem espaço, I/O curto e falhas em cada passo de publicação; reiniciar e recuperar o slot anterior.

### P1: Carregar somente snapshots completos e compatíveis

**User Story:** Como jogador, quero um erro recuperável em vez de tela preta ao selecionar um slot inválido.
**Acceptance Criteria**:
1. IF o slot solicitado não existe THEN o ShadowStates SHALL retornar `SLOT_NOT_FOUND` sem suspender nem restaurar qualquer snapshot residual em RAM, com ou sem save/load anterior na sessão. (SS-11)
2. WHEN um load é solicitado THEN o ShadowStates SHALL habilitar a restauração somente depois de validar o arquivo completo, versão, limites, hash, comprimentos descomprimidos e gramática dos dois fluxos comprimidos. (SS-12)
3. IF firmware, revisão de CFW, modelo/perfil de hardware, instalação local, build do plugin, mapa de memória, mídia/driver ou inventário de plugins diverge THEN o ShadowStates SHALL recusar o snapshot com `STATE_INCOMPATIBLE`, inclusive nos slots globais. (SS-13)
4. WHEN dez ciclos consecutivos de save/load e um sleep normal posterior são executados no mesmo ambiente homologado THEN o ShadowStates SHALL concluir cada operação e o sleep normal sem thread de load perdida, alarme residual ou hook temporário pendente. (SS-14)

**Independent Test:** Carregar slot ausente com RAM vazia e preenchida; mutar arquivo/identidades; completar dez ciclos e sleep real em hardware. Conteúdo global diferente só pode carregar quando mídia/caminhos e demais identidades registradas coincidem.

### P1: Preservar áudio e resposta após o sleep induzido

**User Story:** Como jogador, quero continuar com som e controles depois de salvar.
**Acceptance Criteria**:
 1. WHEN trinta saves seguidos são executados em cada cenário de áudio homologado THEN o ShadowStates SHALL manter o sinal contínuo de teste sem silêncios superiores a 1 segundo, do evento de retomada completa até 10 segundos após concluir cada save, sem exigir load corretivo. (SS-15)
2. WHILE o snapshot está sendo persistido após resume THEN o ShadowStates SHALL limitar cada bloco de escrita a 64 KiB com yield entre blocos e encerrar com erro no primeiro ponto cancelável após 120 segundos de orçamento excedido. (SS-16)

**Independent Test:** Homebrew com sinal contínuo e contador de frames; repetir em mídia rápida/lenta e cenário de jogo que apresentar o sintoma; medir duração, áudio e prioridade, sem capturar material protegido para o repositório. A pausa de áudio durante sleep deliberado não conta como falha.

### P1: Entender erros sem expor a memória

**User Story:** Como usuário, quero saber se o slot foi salvo e por que uma operação foi recusada.
**Acceptance Criteria**:
1. WHEN uma operação conclui ou falha com o kernel em execução normal THEN o ShadowStates SHALL exibir no HOME estado final ou mensagem em português em até 1 segundo após o retorno da etapa, mantendo o último resultado até liberação da combinação e por pelo menos 3 segundos. (SS-17)
2. WHEN diagnóstico está habilitado THEN o ShadowStates SHALL registrar código, fase, perfil, slot, bytes e durações em até 4 KiB por operação e 256 KiB por arquivo, sem conteúdo de RAM, chaves, token de instalação ou snapshot. (SS-18)

**Independent Test:** Provocar cada erro do catálogo; verificar mensagem e metadados limitados sem dumps. Não prometer mensagem dentro da janela em que o kernel está desligado.

### P1: Executar blobs coerentes e limitados

**User Story:** Como mantenedor, quero que o PRX incorpore exatamente os blobs construídos e respeite a RAM disponível.
**Acceptance Criteria**:
1. WHEN os fontes de save/load são reconstruídos THEN o build SHALL incorporar os bytes e tamanhos gerados de ambos os blobs, rejeitando entradas maiores que a região executável/scratch autorizada pelo perfil. (SS-19)
2. IF a compressão encontra saída maior que a capacidade de staging THEN o ShadowStates SHALL abortar a captura sem escrever fora do staging nem publicar o slot. (SS-20)
3. IF um fluxo comprimido contém referência inválida, entrada truncada ou saída diferente de 32 MiB e 4 MiB nas respectivas regiões THEN o ShadowStates SHALL rejeitá-lo antes da primeira escrita de restauração na RAM original. (SS-21)

**Independent Test:** Construir blobs, comparar tamanhos e manifesto; executar corpus sintético incompressível e truncado com sentinelas; provar rejeição pré-restore sem alocar outra cópia integral de 36 MiB no PSP.

### P1: Instalar sem flashing e sem ativação indevida

**User Story:** Como usuário de CFW moderno, quero instruções que não alterem flash ou plugins alheios.
**Acceptance Criteria**:
1. IF uma configuração UMD/ISO ou cache não tem propriedade de memória e retomada comprovadas sem substituir módulo de flash THEN o ShadowStates SHALL recusá-la com `CACHE_CONFLICT`, sem gravar em `flash0:` ou `flash1:`. (SS-22)
2. WHEN o usuário segue a instalação THEN a documentação SHALL fornecer entradas GAME para `PLUGINS.TXT` do ARK-4 em `ms0:` e `ef0:`, alternativas `GAME.TXT` para PRO-C2/LME e remoção reversível, sem reescrever listas existentes nem sugerir VSH/POPS/always. (SS-23)

**Independent Test:** Instalar/remover manualmente em cópia de configuração com plugins alheios e no PSP; diff preserva linhas alheias. Testar recusa em VSH/POPS e conflito de cache. O dummy legado não é requisito de instalação.

### P1: Publicar somente o que foi verificado

**User Story:** Como mantenedor, quero rastrear cada critério à prova de execução correspondente.
**Acceptance Criteria**:
1. WHEN uma tarefa de comportamento é concluída THEN seus testes SHALL executar todos os critérios e casos de borda atribuídos, com asserções sobre saídas observáveis e falhas de I/O/limites pertinentes. (SS-24)
2. WHEN um perfil é declarado suportado THEN o relatório SHALL apresentar hardware, firmware/CFW exatos, armazenamento, mídia/driver, PRX/build, cenários e resultados reais; PPSSPP ou build isolado não contam como homologação de kernel/sleep/áudio. (SS-25)
3. WHEN uma build é entregue THEN seu manifesto SHALL registrar commit, imagem Docker por digest, toolchain e hashes SHA-256 do PRX/blobs sem incluir firmware, jogos ou dumps de RAM. (SS-26)
4. WHEN o planejamento atual termina THEN o repositório SHALL conter spec, contexto, design e tasks em `.specs/features/modernizacao-runtime/` e `STATE.md` apontando o estado canônico, sem implementação e com aprovação pendente registrada. (SS-27)
5. WHEN Execute termina THEN um verificador independente SHALL produzir `validation.md` com evidência por critério e sensor de discriminação em cópia isolada antes de marcar a feature como verificada. (SS-28)
6. WHEN modelos adicionais com RAM estendida são avaliados THEN o relatório SHALL registrar por modelo/revisão mapa, ocupação, retomada e decisão suportado/recusado com motivo, sem habilitar um ID só porque difere de zero. (SS-29)
7. IF uma inicialização parcial, cancelamento ou unload encontra recursos registrados THEN o ShadowStates SHALL liberar recursos próprios e restaurar hooks próprios em ordem inversa, sem remover handler anterior ou patch alheio. (SS-30)

**Independent Test:** Revisar manifesto e cruzamento AC→teste→evidência; injetar falhas de inicialização/unload; verificar células pendentes como pendentes. Verificação futura não está executada nesta entrega.

## Edge Cases

| ID de caso | Entradas/ordens obrigatórias | Resultado definido | Requisitos |
| --- | --- | --- | --- |
| E01 | Módulo ausente; 0/1/2 candidatos; byte divergente; callback antes/depois de module_start | Só 1 candidato exato pode ser instalado; rollback dos demais | SS-01, SS-02, SS-30 |
| E02 | 1000; 2000/3000/Go; E1000/ID desconhecido; RAM extra ocupada por jogo/plugin/cache | Aprovar só perfil com regiões exclusivas; demais recusados sem toque | SS-03, SS-04, SS-22, SS-29 |
| E03 | Nove botões; local/global; L+R; múltiplos slots; HOME fechado; tecla mantida; operação em curso | Ambíguos sem operação; uma borda por combinação; BUSY preserva operação | SS-05, SS-06 |
| E04 | Só ms0; só ef0; ambos; dispositivo removido; origem sem prefixo; nome longo/identidade inválida | Destino explícito ou STORAGE_UNAVAILABLE/INVALID_REQUEST; zero fallback | SS-07, SS-08 |
| E05 | Livre = reserva−1, reserva, reserva+1; clusters inválidos/overflow; devctl falha; mkdir existente/sem permissão | Limite inclusivo permite reserva exata; desconhecido/insuficiente recusa | SS-08, SS-09 |
| E06 | I/O retorna negativo, zero, parcial; close/sync/rename falham; espaço cai durante escrita | Erro sem publicação parcial; geração anterior recuperável | SS-10, SS-16 |
| E07 | Interrupção após cada etapa de tmp/backup/publicação; reinício com tmp órfão | Recuperação determinística de geração validada; nunca restaurar tmp incompleto | SS-10 |
| E08 | Slot inexistente com e sem RAM anterior; arquivo vazio/truncado/extra; magic/versão/hash inválidos | Recusa sem suspend nem restore | SS-11, SS-12 |
| E09 | Comprimentos 0, limite, limite+1, soma com overflow; backref antes da saída; token truncado | STATE_INVALID antes de tocar a RAM original | SS-12, SS-20, SS-21 |
| E10 | Troca de firmware/CFW/build/modelo/instalação/plugins/driver; global com mídia ausente ou caminho alterado | STATE_INCOMPATIBLE, não portar snapshot | SS-13 |
| E11 | Dez loads na sessão; erro seguido de operação válida; sleep normal e unload depois | Estado IDLE ou DISABLED seguro, sem semáforo/alarme/hook pendente | SS-14, SS-30 |
| E12 | Áudio contínuo, mídia lenta/rápida, escrita >120 s e cancelamento em ponto seguro | Sem perda de áudio após retomada; erro de orçamento sem danificar slot | SS-15, SS-16 |
| E13 | Blob no limite/acima; incompressível; erro de validação; diagnóstico excedido | Abort limitado; sem overwrite; log limitado | SS-18, SS-19, SS-20, SS-21 |
| E14 | GAME/VSH/POPS; PLUGINS.TXT com comentários e outros plugins; Go ms0/ef0 | Somente GAME; preservação das listas; zero flashing | SS-01, SS-22, SS-23 |

## Implicit requirements sweep

| Dimensão | Cobertura |
| --- | --- |
| Entradas e limites | SS-02, SS-05, SS-07, SS-12, SS-19 a SS-21 |
| Falha e falha parcial | SS-09 a SS-12, SS-16, SS-30 |
| Idempotência/repetição | SS-06, SS-08, SS-10, SS-14 |
| Autorização/rate limit | N/A para rede/contas: plugin local autorizado; limites GAME e serialização em SS-01/SS-06; nenhum flashing |
| Concorrência/ordenação | SS-02, SS-06, SS-14, SS-30 |
| Ciclo de vida de dados | SS-10, SS-13; slots persistem até sobrescrita/remoção manual, sem expiração |
| Observabilidade | SS-17, SS-18, SS-25, SS-26 |
| Dependências externas | SS-04, SS-07 a SS-10, SS-22 |
| Integridade de transições | SS-06, SS-11 a SS-14, SS-30 |

## Requirement Traceability

| Requirement ID | Story | Tasks | Status |
| --- | --- | --- | --- |
| SS-01 | Inicialização | T1, T2, T17 | In Tasks |
| SS-02 | Hooks | T2, T3, T17 | In Tasks |
| SS-03 | Modelo | T4, T17 | In Tasks |
| SS-04 | RAM | T4, T17 | In Tasks |
| SS-05 | Controles | T16 | In Tasks |
| SS-06 | Concorrência | T15, T16 | In Tasks |
| SS-07 | Dispositivo | T5 | In Tasks |
| SS-08 | Diretório | T7 | In Tasks |
| SS-09 | Espaço | T6, T7 | In Tasks |
| SS-10 | Persistência | T10, T11 | In Tasks |
| SS-11 | Ausência | T12 | In Tasks |
| SS-12 | Validação | T8, T9, T12 | In Tasks |
| SS-13 | Compatibilidade | T8, T12 | In Tasks |
| SS-14 | Repetição/sleep | T15, T18 | In Tasks |
| SS-15 | Áudio | T19, T20, T23 | In Tasks |
| SS-16 | Escrita | T10, T20 | In Tasks |
| SS-17 | Feedback | T21 | In Tasks |
| SS-18 | Diagnóstico | T19, T21 | In Tasks |
| SS-19 | Blobs | T13 | In Tasks |
| SS-20 | Compressão | T14 | In Tasks |
| SS-21 | Descompressão | T9, T18 | In Tasks |
| SS-22 | Cache/flash | T4, T22 | In Tasks |
| SS-23 | Instalação | T22 | In Tasks |
| SS-24 | Testes | T1, T2 a T24 | In Tasks |
| SS-25 | Hardware | T23, T24 | In Tasks |
| SS-26 | Build | T13, T23 | In Tasks |
| SS-27 | Planejamento | Entrega documental atual | In Tasks |
| SS-28 | Verificação final | T24 | In Tasks |
| SS-29 | Outros modelos | T4, T23 | In Tasks |
| SS-30 | Ciclo de vida | T3, T15, T17 | In Tasks |

**Coverage:** 30 requisitos, 29 vinculados a Execute e SS-27 à entrega documental atual; zero sem destino. `In Tasks` indica planejamento, não implementação nem aprovação.

## Coverage (Join)

| Surface Route / Interface | Requirement IDs |
| --- | --- |
| Carregamento GAME, callbacks de módulos, unload | SS-01, SS-02, SS-03, SS-04, SS-29, SS-30 |
| HOME, L/R/SELECT e nove slots | SS-05, SS-06, SS-14, SS-17 |
| ms0:/seplugins/SAVESTATE/ e ef0:/seplugins/SAVESTATE/ | SS-07, SS-08, SS-09, SS-10, SS-16 |
| Arquivo de slot local/global e load | SS-11, SS-12, SS-13, SS-21 |
| Sleep/resume, áudio e mídia/cache | SS-14, SS-15, SS-16, SS-22 |
| Diagnóstico normal e feedback | SS-17, SS-18 |
| Build do PRX e blobs | SS-19, SS-20, SS-26 |
| PLUGINS.TXT / GAME.TXT e manual | SS-22, SS-23 |
| Harness de testes, homologação e relatório independente | SS-24, SS-25, SS-28, SS-29 |
| .specs/features/modernizacao-runtime/ e STATE.md | SS-27 |

## Success Criteria

- [ ] Todos os ACs possuem teste e resultado real; negativos não induzem sleep nem restore indevido.
- [ ] Cada célula válida da matriz alvo possui evidência de save/load/áudio/sleep e instalação; célula pendente impede conclusão integral.
- [ ] Nenhum overwrite fora das regiões reservadas no corpus de limite; nenhum slot anterior perdido nas falhas injetadas recuperáveis.
- [ ] Build principal e blobs têm proveniência; instalação não exige flashing.
- [ ] Verificador independente aprova evidência e discriminação ao final de Execute.
- [ ] Nesta entrega, apenas documentação é produzida e a revisão precede qualquer implementação.
