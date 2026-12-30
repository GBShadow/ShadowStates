# Modernização de runtime — Tasks

**Status:** Draft. **Design:** [design.md](design.md). **Requisitos e casos:** [spec.md](spec.md). Nenhuma tarefa de Execute iniciada.

## Execution Protocol

Ativar `spec-driven` por nome e seguir sua fase Execute apenas após aprovação explícita. Se a skill não estiver disponível, parar. Revisar previamente os pressupostos, a alternativa de design, a matriz de testes, os gates e ferramentas abaixo. O preflight de execução inclui leitura de `implement.md`, confirmação de meios para as provas (incluindo aparelhos), e oferta de execução por agentes em lotes se desejado. Não iniciar delegação, instalação de CFW, flashing, push ou publicação por aprovação tácita.

Cada tarefa entrega um componente, contrato ou dossiê, com testes da mesma mudança, evidência registrada na tarefa, atualização de rastreabilidade e um commit local Conventional Commits. Capturar contagem real no gate; os mínimos por caso abaixo vêm da especificação, não de uma linha de base inexistente. O verificador final deve ser independente dos autores. Nenhuma tarefa parcial pode habilitar o pipeline legado como fallback: rotinas novas sem pré-requisitos ficam acessíveis só por harness, até o momento da integração segura.

## Test Coverage Matrix

> Proveniência: `AGENTS.md` exige evidência no caminho real; `README.md`, `scripts/build-psp.ps1` e Makefiles v2 descrevem o build. Não foram localizados testes ou lint de produto. Tipos, caminhos e comandos novos abaixo são propostos, não existentes; validar na revisão. Testar todos os ACs e casos de borda atribuídos à camada.

| Code Layer | Required Test Type | Coverage Expectation | Location Pattern | Run Command |
| --- | --- | --- | --- | --- |
| Perfil, hooks e RAM | Unit + integração direcionada | Perfis aceitos e recusados, zero patch parcial, validação de bytes, lease/release, callbacks em ambas as ordens | `tests/host/` e roteiro HW-PERFIL | Q + H quando hardware alterado |
| Caminhos, capacidade, diretório e publicação | Unit + integração de I/O | Ambos volumes, limites E04–E07, operador de recuperação e falha por passo, FAT real | `tests/host/` e roteiro HW-STORAGE | Q/I, H para contrato dos volumes |
| Formato e blobs | Unit + integração de código alvo | Rejeições E08–E10/E13, sentinelas, equivalência validador/restore, inclusão dos bytes no PRX | `tests/host/` e manifesto | Q + B; H quando executar o restore |
| Coordenador, HOME, feedback e áudio | Unit + integração + hardware | Todos os slots e estados, alternância, concorrência, timeouts; sleep/áudio medidos no PSP | `tests/host/` e roteiros HW-RUNTIME/HW-AUDIO | Q/I + H |
| Instalação, compatibilidade e evidência | Aceite documental e hardware | Entradas nas configurações reais, remoção, ausência de flash, células separadas e cruzamento AC→resultado | Docs e roteiros HW-INSTALL/HW-MATRIX | D + H |

## Gate Check Commands

| Gate Level | Quando usar | Comando ou procedimento |
| --- | --- | --- |
| D – Documentação | Contrato, dossiê ou revisão de instruções | `validate_spec.py --strict` e `validate_tasks.py --strict` da skill; links e referências locais; comparação e leitura do resultado documentado. Para alteração em `docs/`, executar o `scripts/sync_docs.py` existente e `--check` conforme AGENTS.md. |
| Q – Host | Regras e fronteiras C | Proposto: `luajit scripts/test-shadowstates.lua <grupo>` compila/executa C no host com fixtures sintéticas e executa testes de regressão dos consumidores explícitos. T2 cria o menor runner útil junto do teste do resolvedor; grupos seguintes entram junto às mudanças. Status diferente de zero reprova. |
| I – Integração de I/O e operações | Filesystem, state machine, caminhos compostos | Mesmo comando proposto, grupo focal (`storage`, `codec` ou `runtime`), com falhas de I/O, perfil e relógio injetáveis; julgar resultado e efeitos, não wiring. |
| B – Build PSP | Alteração de PRX/blob e integração de fase | Build conhecido: `powershell -ExecutionPolicy Bypass -File scripts/build-psp.ps1`. Para T13 em diante, executar em workspace limpo `-IncludeBlobs -Image pspdev/pspdev@sha256:<digest-registrado>` e comparar a proveniência dos blobs no PRX. Nenhum lint do projeto localizado. |
| H – Hardware | Somente afirmações que dependem do PSP | Executar o roteiro do grupo listado na tarefa em PSP com ambiente registrado; guardar contagens e saídas sanitizadas. Sem hardware, `PENDENTE`, nunca PASS. PPSSPP user-mode é opcional e separado. |
| V – Verificador | Somente após commits de Execute | Matriz SS/E→evidência, sensor de discriminação em cópia isolada, relatório `validation.md` e `validate_state.py` da skill. |

`Q/I` são propostas para revisão; nenhum comando de teste de produto foi executado na fase documental. Usar o comando específico/grupo afetado e os testes de consumidores, não rodar toda a matriz a cada mudança. O plano final de tarefas é sequencial, com lotes propostos T1–T7, T8–T14, T15–T21, T22–T24; um agente por lote apenas se o usuário aceitar, sem tarefas concorrentes no mesmo PRX. Ferramentas propostas: shell para build, C de host com automação Lua/LuaJIT, Context7 e fontes primárias para APIs, Laya memória, PSP real; PPSSPP auxiliar. Skills Execute: `spec-driven` e `verify-before-accept`; `diagnosing-bugs` na investigação de áudio, `context7-mcp` para novas interfaces.

## Execution Plan

Fases em ordem; tarefas de cada fase executam em ordem numérica. As setas representam dependências diretas, não uma licença para executar em paralelo. Dependências entre fases também constam no mapa.

```text
T1 → T2 → T3
T1 → T4
T1 → T5 → T6 → T7
T4 → T7
 T5 → T7
T8 → T11
T9 → T11 → T12
T10 → T11
T9 → T12
T13 → T14
T15 → T16 → T17 → T18 → T19 → T20 → T21
T15 → T18
T18 → T20
T19 → T21
T16 → T21
T22 → T23 → T24

T1 → T8
T1 → T13
T4 → T13
T4 → T14
T5 → T8
T5 → T12
T6 → T10
T3 → T15
T4 → T15
T7 → T15
T12 → T15
T14 → T15
T1 → T17
T2 → T17
T3 → T17
T4 → T17
T12 → T18
T14 → T18
T11 → T20
T17 → T22
T21 → T22
T13 → T23
T18 → T23
T20 → T23
```

## Task Breakdown

Os caminhos de código abaixo são relativos a `pspstates_v2_src/src/pspstates_v2_src/`; `tests/`, `scripts/`, `.specs/`, `docs/` e `README.md` são do repositório. Cada `Where` nomeia o entregável primário. Testes e uso pelo chamador diretamente afetado acompanham o mesmo commit. SS-24 é transversal; SS-27 é entregue por este planejamento e não entra em Execute.

### Phase 1: Perfis, RAM e destino

#### T1: Qualificar fontes dos perfis candidatos

- [x] **Entregável:** dossiê por firmware/CFW com revisões distribuídas, APIs de identidade, origem do PRX, instalação de hooks e ABI de retorno esperada. Anexar apenas referências públicas e evidência sanitizada de aparelho autorizado. Sem hipótese de offset habilitada.
**Where**: `.specs/features/modernizacao-runtime/profiles.md`
**Depends on**: None
**Reuses**: `main.c`, SDK e documentação dos três CFWs
**Requirement**: SS-01, SS-24
 **Tests**: aceite documental + integração de descoberta, E01; uma evidência por candidato; distinguir ausente, indisponível e confirmado.
**Gate**: D + H/HW-PERFIL. Aprovar só evidência que identifica revisão, dois alvos e ABI, ou registrar recusa com fundamento; pendência que impeça definir perfil bloqueia integração correspondente.
**Commit**: `docs(runtime): qualifica perfis de firmware e CFW`

#### T2: Resolver alvos de hook sem escrita

- [x] **Entregável:** resolvedor de perfil e plano dry-run que rejeita alvo inválido ou ambíguo antes da aplicação. Introduzir runner Q junto aos testes do componente; não ligar o resolvedor ao kernel ainda.
**Where**: `runtime_profile.c`
**Depends on**: T1
**Reuses**: contexto GAME e descritores de `main.c`
**Requirement**: SS-01, SS-02
**Tests**: unit T2, E01: perfil correto, versão/modelo divergente, nenhum/um/dois candidatos, alvo fora do texto, desalinhado, módulo ausente e instrução inesperada.
**Gate**: Q `profile` e B; zero planos aplicáveis para todos os negativos.
**Commit**: `feat(runtime): resolve alvos de hook por perfil`

#### T3: Aplicar e reverter um plano de hooks

- [x] **Entregável:** transação de patch que restaura apenas seus próprios bytes e mantém o encadeamento anterior, incluindo interrupção entre steps de instalação.
**Where**: `runtime_hooks.c`
**Depends on**: T2
**Reuses**: operações de cache, hook e encadeamento atuais
**Requirement**: SS-02, SS-30
**Tests**: unit + integração com texto instrumentado, E01/E11: falha em cada etapa, conflito de patch, uninstall repetido e callbacks anterior/posterior.
**Gate**: Q `hooks` + B; bytes/handler originais restaurados em todos os casos aplicáveis; nada escreve em endereço rejeitado.
**Commit**: `feat(runtime): reverte instalação parcial de hooks`

#### T4: Reservar regiões por capacidade de hardware

- [x] **Entregável:** lease de memória derivado do perfil, com critérios de recusa de RAM, cache e modelos adicionais registrados; sem escrituras antes de exclusiva.
**Where**: `runtime_memory.c`
**Depends on**: T1
**Reuses**: mapas dos blobs, interfaces kernel de partição e layout CFW confirmado
**Requirement**: SS-03, SS-04, SS-22, SS-29
**Tests**: unit + integração HW-PERFIL, E02: 1000 e modelo desconhecido, 2000/3000/Go, região ocupada, alias sobreposto, lease insuficiente, cache conflitante; sondagem não destrutiva E1000/revisões acessíveis, não tratadas como aprovadas sem prova.
**Gate**: Q `memory` + B + H; PASS somente com intervalos e ocupação demonstráveis no perfil testado.
**Commit**: `feat(runtime): reserva RAM por capacidade comprovada`

#### T5: Resolver raiz e nomes de slots

- [x] **Entregável:** caminho canônico por origem do PRX e identidade de conteúdo para `ms0:` e `ef0:`, sem fallback.
**Where**: `state_path.c`
**Depends on**: T1
**Reuses**: convenções de `BuildPath` e `GetButtons`, identidade de boot existente quando verificável
**Requirement**: SS-07
**Tests**: unit + integração da fonte de identidade, E04: ms0, ef0, ambos, desconhecido, nome longo, inválido e títulos homebrew com prefixos iguais.
**Gate**: Q `path` + B; cada destino válido é único e originado no volume correto.
**Commit**: `feat(storage): seleciona o volume de origem do plugin`

#### T6: Calcular bytes livres e reserva mínima

- [x] **Entregável:** consulta de capacidade por volume com aritmética verificada e retorno `SPACE_UNKNOWN` quando a informação não for confiável.
**Where**: `state_capacity.c`
**Depends on**: T5
**Reuses**: APIs documentadas do PSPSDK, devctl/adaptador confirmado por volume
**Requirement**: SS-09
**Tests**: unit + integração hardware, E05: reserva−1, reserva, reserva+1, overflow, unidade inválida, dispositivo não montado e falha de consulta em ef0/ms0.
**Gate**: Q `capacity` + B + H/HW-STORAGE; confirmar os dois volumes com diferença antes/depois de uma alocação controlada.
**Commit**: `feat(storage): calcula reserva segura antes de salvar`

#### T7: Executar preflight de save

- [x] **Entregável:** preparação normal do diretório e checagem de lease/espaço antes de armar captura.
**Where**: `save_preflight.c`
**Depends on**: T4, T5, T6
**Reuses**: caminho canônico, reserva e lease
**Requirement**: SS-08, SS-09
**Tests**: integração, E04/E05: pasta ausente, existente, colisão com arquivo, sem permissão, mídia removida e limite de reserva; spy de suspend/arquivo comprova zero chamada destrutiva em recusa.
**Gate**: I `storage` + B; pasta criada antes de sucesso e nenhum pedido rejeitado progride a suspend.
**Commit**: `feat(storage): prepara diretório e espaço antes do suspend`

### Phase 2: Formato, publicação e blobs

#### T8: Definir e validar o envelope do snapshot

- [x] **Entregável:** contrato serializado do envelope v1 com validação estrutural, digest e identidade de ambiente; não aceitar v2. Confirmar representação e orçamento dos campos definidos no design.
**Where**: `state_format.c`
**Depends on**: T1, T5
**Reuses**: cabeçalho e dois segmentos legados como referência histórica, não como parser
**Requirement**: SS-12, SS-13
**Tests**: unit, E08–E10: truncado/extra, magic/versão/hash, 0/limite/limite+1, aritmética, overlap, compatibilidade uma divergência por campo e global com mídia alterada.
**Gate**: Q `format` + B; caso válido confirma bytes e identidade esperados e todos os inválidos retornam o código do catálogo.
**Commit**: `feat(state): valida formato e identidade do snapshot`

#### T9: Validar os dois fluxos antes de restaurar

- [x] **Entregável:** decoder limitado com modo contagem usando a mesma gramática da restauração e sem escrever RAM original durante preflight.
**Where**: `load_processing_data_src/fastlz_decompress.c`
**Depends on**: None
**Reuses**: FastLZ embarcado e limites 32/4 MiB
**Requirement**: SS-12, SS-21
**Tests**: unit + integração com corpus sintético, E09/E13: tokens e referências inválidos, comprimentos errados e teste de equivalência contagem/decodificação em buffer isolado; sentinelas nos limites.
**Gate**: Q `codec` + B; falhas rejeitadas antes de qualquer emissão à RAM original; o build principal neste ponto ainda não comprova a cópia do blob, que T13 fecha antes da integração.
**Commit**: `fix(codec): valida fluxos limitados antes de restaurar`

#### T10: Gravar estágios com I/O limitado

- [x] **Entregável:** escrita cooperativa de temporário com contagem, yield, orçamento e resultados de sync/close; ainda sem publicar slot.
**Where**: `state_write.c`
**Depends on**: T6
**Reuses**: `WriteFile` como referência de filesystem, não truncar slot canônico
**Requirement**: SS-10, SS-16
**Tests**: integração, E06/E12: 0/parcial/negativo, sync/close, ENOSPC tardio, tamanho 64 KiB e +1, relógio após 120 s, yield e cancelamento no primeiro ponto seguro.
**Gate**: I `storage` + B; temporário não registrado como válido em falha ou timeout.
**Commit**: `feat(storage): limita e verifica escrita de temporários`

#### T11: Publicar e recuperar um slot

- [x] **Entregável:** protocolo transacional por arquivo com geração anterior recuperável; validar propriedades de rename e sincronização por volume antes de liberar overwrite.
**Where**: `state_publish.c`
**Depends on**: T8, T9, T10
**Reuses**: parser/codec, gravação temporária e desenho de recuperação
**Requirement**: SS-10
**Tests**: integração + hardware, E06/E07: erro e reinício injetados em cada passo, primeiro save e overwrite, tmp órfão, backup válido/corrompido, rename/sync/close falhos em ambos os volumes.
**Gate**: I `storage` + B + H/HW-STORAGE; reinício recupera anterior ou commit válido conforme passo; sem prova de filesystem, parar para redesenhar.
**Commit**: `feat(storage): preserva e recupera a versão anterior do slot`

#### T12: Carregar exatamente o slot solicitado

- [x] **Entregável:** preflight que abre, lê, valida e vincula o staging à geração atual, sem armar restore no caso negativo.
**Where**: `load_preflight.c`
**Depends on**: T5, T9, T11
**Reuses**: path, recuperação, envelope, lease e validação do codec
**Requirement**: SS-11, SS-12, SS-13
**Tests**: integração, E08–E11: arquivo ausente com staging vazio e preenchido, reads curtos/erro/EOF, slot errado, snapshot órfão, ambiente divergente e sucesso só com descritor da geração atual.
**Gate**: I `storage` + `codec` e B; confirmar zero suspend/restore para todas as rejeições.
**Commit**: `fix(state): não restaura memória residual quando o slot falta`

#### T13: Gerar e vincular os blobs ao PRX

- [x] **Entregável:** fronteira de build reprodutível que gera e incorpora as duas imagens com tamanhos reais; transferência de linker, dependências e manifesto como parte do mesmo contrato de build. Não reativar blobs legados por falha no build.
**Where**: `Makefile`
**Depends on**: T1, T4
**Reuses**: subprojetos dos blobs, `build-psp.ps1`, `bin2c` no toolchain
**Requirement**: SS-19, SS-26
**Tests**: integração do build, E13: 2 blobs, build limpo, alteração inócua de entrada muda bytes oficiais do artefato correspondente, imagem no limite e acima dele, detecção de tabela C obsoleta, manifesto sem dados protegidos.
**Gate**: B; verificar tamanho, proveniência e inclusão no PRX por hashes/comparação do artefato gerado, além de validar o orçamento de pilha/scratch por perfil.
**Commit**: `build(psp): incorpora blobs gerados no PRX`

#### T14: Limitar a saída do blob de captura

- [x] **Entregável:** codificador de captura com limite de staging, retorno explícito e sem publicar resultado em overflow.
**Where**: `save_processing_data_src/fastlz_compress.c`
**Depends on**: T4, T13
**Reuses**: FastLZ e layout de staging do perfil
**Requirement**: SS-20
**Tests**: unit + integração, E09/E13: altamente compressível, saída cabe exatamente, falta 1 byte, incompressível, sentinela após staging e round-trip de segmentos aceitos.
**Gate**: Q `codec` + B; arquivo anterior e guarda de staging intactos na recusa.
**Commit**: `fix(codec): limita a compressão à área reservada`

### Phase 3: Ciclo de operação, integração e áudio

#### T15: Serializar o ciclo das operações

- [x] **Entregável:** coordenador com um pedido imutável, worker reaproveitável, geração, cancelamento e liberação em ordem inversa em todas as saídas conhecidas.
**Where**: `state_operation.c`
**Depends on**: T3, T4, T7, T12, T14
**Reuses**: eventos/workers e preflights aprovados
**Requirement**: SS-06, SS-14, SS-30
**Tests**: unit + integração, E03/E11: duas ordens de notificação, repetição sem worker encerrado, tentativa concorrente, novo pedido após falha, cancelamento, registro parcial e unload.
**Gate**: I `runtime` + B; 10 operações sequenciais no harness, zero segundo pedido ativo e cleanup observável.
**Commit**: `fix(runtime): serializa e encerra operações com segurança`

#### T16: Conectar as combinações HOME ao coordenador

- [x] **Entregável:** entrada HOME com debouncing por borda e preservação dos nove slots locais/globais, sem I/O em callback.
**Where**: `lslibrary.c`
**Depends on**: T15
**Reuses**: `GetButtons` e mapeamento histórico
**Requirement**: SS-05, SS-06
**Tests**: unit + integração, E03: 36 combinações válidas (9×2×2), ambiguidades L+R e múltiplos slots, HOME fechado, tecla mantida/solta, `BUSY` preservando caminho e geração.
**Gate**: Q `controls` + I `runtime` + B; aceitar uma borda por pedido e não modificar chamadas fora de HOME.
**Commit**: `feat(runtime): preserva os comandos HOME e os nove slots`

#### T17: Integrar ativação GAME e teardown

- [x] **Entregável:** entrada do PRX vinculada a perfis, regiões, hooks e cleanup; confirmar preflight e control hook em hardware sem habilitar restore antigo. A captura/restauração ainda não é exposta nesta tarefa.
**Where**: `main.c`
**Depends on**: T1, T2, T3, T4, T16
**Reuses**: entrypoints e módulo start handler legados com adaptadores novos
**Requirement**: SS-01, SS-02, SS-03, SS-04, SS-30
**Tests**: integração + hardware, E01/E02/E11/E14: composição com handler anterior, módulo já iniciado/tardio, RAM livre/ocupada, VSH/POPS, modelos negativos e unload.
**Gate**: I `runtime` + B + H/HW-PERFIL; somente perfil comprovado chega até entrada pronta e sem funcionalidade destrutiva antes de T18.
**Commit**: `feat(runtime): ativa somente perfis GAME validados`

#### T18: Integrar captura, restauração e retomada

- [x] **Entregável:** adaptador de suspend/resume com end-to-end seguro: arma apenas após preflight, restabelece contexto confirmado, distingue sleep normal e publica só após resume. Normalizar estado salvo do próprio plugin para próxima operação. Qualificar ABI/cache por perfil.
**Where**: `utils.c`
**Depends on**: T12, T14, T15, T17
**Reuses**: sinais, blobs validados, `extras.S` e preflight/coordenador
**Requirement**: SS-14, SS-21
**Tests**: integração + hardware, E08/E09/E11: save/load real, marcador do homebrew restaurado, 10 ciclos, restore incompatível nunca armado, reboot e sleep normal depois, nenhum alarme/hook pendente.
**Gate**: I `runtime` + B + H/HW-RUNTIME; fail se qualquer teste deixar sleep/hook/worker inconsistente; exportação/instalação somente após T23.
**Commit**: `feat(runtime): integra captura e restauração com preflight`

#### T19: Medir a janela da perda de áudio

- [x] **Entregável:** instrumentação opt-in para os comparadores A/B/C/D do design; executar roteiro e registrar traços, hipótese refutada ou hipótese ainda aberta com resultado distinguível.
**Where**: `state_diagnostics.c`
**Depends on**: T18
**Reuses**: coordenador, timestamps de eventos e status de I/O
**Requirement**: SS-15, SS-18
**Tests**: unit do limite/filtragem + integração hardware, E12/E13: marcadores monotônicos, medição após retomada, variação rápida/lenta e comparação com sleep comum/captura sem I/O.
**Gate**: Q `diagnostics` + B + H/HW-AUDIO; resultado reproduzível com metadados, sem dumps, parâmetros da instalação ou garantia prematura de causa.
**Commit**: `feat(diagnostics): mede retomada e latência de gravação`

#### T20: Eliminar perda de áudio na operação validada

- [ ] **Entregável:** intervenção focada na causa distinguida (por exemplo, escalonamento/chunking fora da janela crítica se I/O for causal). O arquivo primário é o adaptador de retomada; se a causa estiver noutra fronteira, atualizá-lo no plano antes, sem criar reset genérico de áudio.
**Where**: `utils.c`
**Depends on**: T11, T18, T19
**Reuses**: traço A/B/C/D, escritor cooperativo e eventos normais
**Requirement**: SS-15, SS-16
**Tests**: integração + hardware, E12: mínimo 30 saves por cenário de áudio aplicável, mídia rápida/lenta, sem silêncio >1 s pós-conclusão, sem load corretivo, timeout e erro preservando o slot anterior.
**Gate**: I `runtime` + B + H/HW-AUDIO; sair da investigação só com medição atribuível ou evidência de não reprodução que exija revisão, nunca alegar causa corrigida por suposição.
**Commit**: `fix(runtime): preserva o áudio após salvar estado`

#### T21: Mostrar resultado de operação no HOME

- [x] **Entregável:** feedback PT-BR orientado pelos códigos de resultado; diagnóstico permanece opcional e limitado.
**Where**: `state_feedback.c`
**Depends on**: T16, T19, T20
**Reuses**: status do coordenador e dados limitados de diagnóstico
**Requirement**: SS-17, SS-18
**Tests**: unit + integração hardware, E11/E13: cada código do catálogo, ≤1 s, retenção ≥3 s, operação seguinte não vaza estado sensível, limites de 4 KiB/256 KiB.
**Gate**: Q `diagnostics` + I `runtime` + B + H/HW-RUNTIME; observar o HOME real e registrar códigos sem capturar RAM.
**Commit**: `feat(runtime): informa resultado de save e load no HOME`

### Phase 4: Instalação, homologação e verificação

#### T22: Documentar instalação reversível sem flash

- [x] **Entregável:** guia GAME com `PLUGINS.TXT` ARK-4 nos dois volumes, `GAME.TXT` PRO-C2/LME, limites de cache, 1000, arquivos legados e como desabilitar sem perder slots.
**Where**: `README.md`
**Depends on**: T17, T21
**Reuses**: exemplos do README atual e documentação primária do ARK-4
**Requirement**: SS-22, SS-23
**Tests**: aceite documental + integração hardware, E14: incluir/remover em arquivo com comentários/outros plugins, game only, Go nos dois volumes, cache recusado de forma segura.
**Gate**: D + H/HW-INSTALL; diff só da entrada esperada, nenhum procedimento de flashing e exclusão de cache não comprovado.
**Commit**: `docs(runtime): documenta instalação GAME sem escrever na flash`

#### T23: Homologar a matriz e registrar a build

- [x] **Entregável:** matriz por aparelho/CFW/firmware/volume, com evidência anexada por AC, hashes e decisões de modelos adicionais; distinguir não aplicável de não testado. Registrar PPSSPP como auxiliar ou inaplicável a kernel, sem substituir hardware.
**Where**: `.specs/features/modernizacao-runtime/hardware.md`
**Depends on**: T13, T18, T20, T22
**Reuses**: dossiê T1, manifesto e roteiros HW-PERFIL, HW-STORAGE, HW-RUNTIME, HW-AUDIO, HW-INSTALL
**Requirement**: SS-15, SS-25, SS-26, SS-29
**Tests**: hardware e build, E01–E14 por camada aplicável: repetir todos os cenários pertinentes numa imagem de release registrada e colecionar contagens e logs sanitizados.
**Gate**: B + H/HW-MATRIX; zero células válidas pendentes/falhas para declarar a feature completa; anexar razões de recusa por configuração.
**Commit**: `docs(runtime): registra evidência de homologação por perfil`

#### T24: Verificar a entrega independentemente

- [ ] **Entregável:** relatório PASS/FAIL com prova por AC e sensor de discriminação; verificador fresco distinto do autor, após os commits de T1–T23. Sem fingir PASS em ambiente não disponível.
**Where**: `.specs/features/modernizacao-runtime/validation.md`
**Depends on**: T23
**Reuses**: spec, testes, artefatos e evidência por perfil
**Requirement**: SS-24, SS-25, SS-28
**Tests**: verificação independente: mutar em cópia isolada ao menos a checagem de unicidade do alvo, a condição de inexistência, a reserva de espaço, a aceitação de fluxo inválido e o passo de publicação; cada mutação deve alterar saída observável e fazer um teste falhar. Não mutar binário em PSP real.
**Gate**: V; evidência real `arquivo:linha` com diff range, resultado por critério e sensor. Mutante sobrevivente ou AC sem prova impede conclusão e abre correção com nova verificação.
**Commit**: `docs(runtime): registra verificação independente da modernização`

## Diagram-Definition Cross-Check

Origem de cada dependência no mapa de execução, incluindo as inter-fases. Nenhuma seta aponta para tarefa em fase anterior.

| Tarefa | Depends on | Diagrama mostra as origens | Paridade |
| --- | --- | --- | --- |
| T1 | — | — | OK |
| T2 | T1 | T1 | OK |
| T3 | T2 | T2 | OK |
| T4 | T1 | T1 | OK |
| T5 | T1 | T1 | OK |
| T6 | T5 | T5 | OK |
 | T7 | T4, T5, T6 | T4, T5, T6 | OK |
| T8 | T1, T5 | T1, T5 | OK |
| T9 | — | — | OK |
| T10 | T6 | T6 | OK |
| T11 | T8, T9, T10 | T8, T9, T10 | OK |
| T12 | T5, T9, T11 | T5, T9, T11 | OK |
| T13 | T1, T4 | T1, T4 | OK |
| T14 | T4, T13 | T4, T13 | OK |
| T15 | T3, T4, T7, T12, T14 | T3, T4, T7, T12, T14 | OK |
| T16 | T15 | T15 | OK |
| T17 | T1, T2, T3, T4, T16 | T1, T2, T3, T4, T16 | OK |
| T18 | T12, T14, T15, T17 | T12, T14, T15, T17 | OK |
| T19 | T18 | T18 | OK |
| T20 | T11, T18, T19 | T11, T18, T19 | OK |
| T21 | T16, T19, T20 | T16, T19, T20 | OK |
| T22 | T17, T21 | T17, T21 | OK |
| T23 | T13, T18, T20, T22 | T13, T18, T20, T22 | OK |
| T24 | T23 | T23 | OK |

## Test Co-location Validation

Cada linha vincula o único entregável primário aos testes na mesma tarefa. T23 agrega evidência; não substitui testes das tarefas anteriores. T24 verifica de forma independente; não é tarefa de acrescentar testes atrasados.

| Tarefas | Entregável atômico por tarefa | Matriz → Tests/Gate |
| --- | --- | --- |
| T1, T4, T17 | Dossiê, lease, entrypoint | Descoberta/integração de perfil e hardware → D/Q/I + H |
| T2, T3 | Resolvedor, transação de patch | Unit e integração com texto sintético → Q + B |
| T5, T6, T7 | Path, capacidade, preflight | Unit/integração de storage e hardware para capacidade → Q/I + B, H em T6 |
| T8, T9, T14 | Envelope, validação, limite de compressão | Unit/integração do codec, fixtures e build → Q + B |
| T10, T11, T12 | Escrita, publicação, leitura | Erros/recuperação de I/O → I + B, H em T11 |
| T13 | Contrato de build dos blobs | Integração de build/manifesto → B |
| T15, T16, T18 | Coordenador, HOME, retomada | Unit/integração, hardware na retomada → Q/I + B, H em T18 |
| T19, T20, T21 | Diagnóstico, intervenção áudio, feedback | Unit/integração e evidência no aparelho → Q/I + B + H |
| T22 | Guia de instalação | Aceite documental e PSP → D + H |
| T23 | Matriz e build homologada | Registro de resultado observado → B + H |
| T24 | Relatório independente | Evidência e sensor isolado → V |

Os testes de cada tarefa são parte do mesmo commit; hardware em T17/T18/T20/T21 não é dispensável para o comportamento ativo. Comandos e ferramentas permanecem sujeitos à revisão do usuário. Não há execução nesta entrega.
