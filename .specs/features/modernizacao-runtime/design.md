# Modernização de runtime — Design

**Status:** Draft. **Spec:** [spec.md](spec.md). **Pressupostos:** [context.md](context.md). **Estado:** [STATE.md](../../STATE.md).

## Architecture Overview

Recomendação: um PRX para GAME com perfis fechados e adaptadores pequenos para hooks, memória e arquivos. Separar validação que roda com o kernel vivo da captura/restauração durante suspend/resume. Nenhum endereço ou offset moderno está homologado neste rascunho.

| Alternativa | Benefício | Risco/custo | Decisão proposta |
| --- | --- | --- | --- |
| Perfil exato + resolução simbólica/import quando comprovada; padrão contextual limitado como alternativa | Um PRX, recusa verificável e adaptação a cada CFW | Requer qualificar cada alvo e ABI | Recomendada |
| Um PRX distinto por firmware/CFW, offsets em tabelas com prova e verificação das instruções | Menos resolução em runtime | Multiplica artefatos; ainda exige testes por revisão e modelo | Reserva se interfaces de identificação não forem confiáveis |
| Perfis separados por adaptador nativo de CFW (exports/callbacks documentados) | Menos dependência de layout quando disponível | Dependência de APIs divergentes; se não cobrir ambos os hooks em todos os CFWs, não entrega escopo | Preferir como implementação de um perfil quando comprovado, não presumir cobertura |

Busca heurística irrestrita ou reaproveitar offsets 4.01 não são alternativas seguras. Antes de código de atualização, T1 deve confirmar interfaces, revisão e precondições com fontes públicas e saídas sanitizadas de aparelhos autorizados, sem publicar firmware ou material extraído. Termo *assinatura de instrução* aqui significa padrão/máscara de instruções de módulo conhecido, não assinatura criptográfica e não desativa proteção do CFW. Não habilitar candidato com 0 ou >1 resultado. Um offset só pode ser dado de um perfil exato com bytes/máscara e ABI revisados; nunca plano B sem verificação.

```mermaid
stateDiagram-v2
    [*] --> Disabled
    Disabled --> Idle: perfil e hooks conferidos
    Idle --> Preflight: nova combinação aceita
    Preflight --> Idle: recusa sem suspend
    Preflight --> Capture: save autorizado
    Preflight --> Restore: snapshot totalmente validado
    Capture --> Persist: resume normal confirmado
    Capture --> Idle: captura ou suspend falhou
    Restore --> Idle: ambiente restaurado e normalizado
    Persist --> Idle: publicação ou falha recuperável
    Idle --> Disabled: unload
```

Em `Capture` e `Restore`, o código executável, a pilha e os dados críticos não podem estar em regiões sobrescritas. O retorno de restore é parte do contrato de ABI, não retorno convencional ao chamador C. Capturar uma imagem de RAM com a operação em curso preservaria flags, handles e hooks transitórios: o perfil precisa especificar como normalizar estado/geração, alarmes, workers e registros do plugin após restauração, antes de voltar a aceitar comandos. Um novo suspend não pode ser disparado por recomposição de estado antigo. Não anunciar sucesso se a restauração não retornar ao fluxo previsto.

## Code Reuse Analysis

Caminhos desta seção relativos a `pspstates_v2_src/src/pspstates_v2_src/`, salvo indicação.

| Base inspecionada | Reusar | Alterar/medir antes de ativar |
| --- | --- | --- |
| `main.c`: `OnModuleStart`, `module_start`, `module_stop` | Ciclo PRX e encadeamento de handler GAME | Retirar offsets legados do caminho ativo, identificação tardia/antecipada de módulos, rollback e ownership; limitar leitura de identidade sem editar string de boot |
| `lslibrary.c`: `BuildPath`, `GetButtons`, `PspLsLibraryLauncher`, chamadas de save/load | Convenções HOME, nove slots, local/global | Interceptar uma borda por combinação; não reutilizar path/flags globais mutáveis; tratar erro de input e ausência de HOME |
| `utils.c`: `ProcessSignals`, `ReadFile`, `WriteFile`, `InOutThread`, `load_thread` | Hooks de eventos onde o perfil confirmar ABI; operações de filesystem do SDK | Retornos ignorados, load worker de uso único, restauração por RAM residual, prioridade 4 e delay fixo de 600 ms; não presumir que recadastrar drivers seja seguro |
| `pspstates.h`, `extras.S` e `load_processing_data_src/extras.S` | Interfaces locais, partes de transporte de contexto e sincronização de cache que passem revisão | Macro de patch de dois words, salto/ABI, delay slots, contexto de interrupção, scratch e retorno do power devem ser validados por perfil |
| `save_processing_data_src/`, `load_processing_data_src/` | FastLZ no nível existente se capaz de usar saída limitada e validação completa | Compressor sem capacidade de saída; decodificador atual escreve RAM original antes de validar todo input e usa campos assimétricos; build dos blobs não é o build padrão do PRX |
| `../umdcache_src/main.c` | Referência histórica, sem entrar no pacote recomendado | Dummy escreve registradores; não carregar nem substituir arquivo de flash para homologar |

### Integrações e fontes

- [PSPSDK: capacidade por dispositivo](https://github.com/pspdev/pspsdk/blob/master/src/user/pspiofilemgr_devctl.h), [partições/modelo](https://github.com/pspdev/pspsdk/blob/master/src/kernel/pspsysmem_kernel.h). O SDK documenta consulta de capacidade para Memory Stick; não prova o mesmo controlador/comando para `ef0:` em kernel. Confirmar alias e métrica em Go; se não disponível, recusar com `SPACE_UNKNOWN` e bloquear homologação da célula até solução suportada. Comentário do SDK sobre modelo não é fonte suficiente para IDs modernos nem mapa.
- [ARK-4: Plugins](https://github.com/PSP-Archive/ARK-4/wiki/Plugins) documenta CSV `runlevel, path, switch` e locais de configuração. [README ARK-4](https://github.com/PSP-Archive/ARK-4) recomenda 6.61 e indica arquivamento; validar revisão e disponibilidade de 6.60 separadamente. Não presumir que uma edição com rótulo 6.61 de PRO-C2/LME seja a mesma revisão de 6.60. Registrar fonte/release exata por célula antes de testá-la.
- [PPSSPP: Plugins](https://www.ppsspp.org/docs/reference/plugins/) exclui plugins tradicionais que dependem do kernel. Usar somente uma aplicação de teste user-mode quando ela der valor para input/path/codec; nunca carregar o PRX de kernel como prova. Não confundir savestate nativo do emulador com saída deste plugin.
 - `scripts/build-psp.ps1` possui `-Image` e `-IncludeBlobs`; os Makefiles filhos ainda referenciam `C:/pspsdk/bin` e geram C no diretório filho. O Makefile principal linka as tabelas C da raiz e `lslibrary.c` copia tamanhos literais. O [débito DEB-TEC-001](../../../docs/debitos-tecnicos/DEB-TEC-001-build-blobs-v2.md) rastreia a correção em T13. A regeneração não foi executada nesta fase.

## Components

| Componente / âncora | Interface proposta e invariantes | Dependências / requisitos |
| --- | --- | --- |
| Resolvedor de perfil e hooks / `main.c` e módulo de perfis | `resolve_profile → perfil/recusa`; `prepare_hooks → plano sem escrita`; `install/uninstall → instalação inteira ou rollback`. Resolver módulos já carregados e tardios, encadear handler anterior exatamente uma vez, verificar texto/alinhamento, ABI/continuação, instruções substituídas e organização de cache. Armar hook de power apenas para operação autorizada. Unload somente após drenar transação; restaurar só bytes próprios e nunca sobrepor patch alheio. | GAME, fonte de identidade CFW, tabela de evidência; SS-01/02/30 |
| Capacidade de memória / perfil + reserva específica | `reserve_profile_regions → lease` com intervalos de captura, restore, staging, scratch e pilha; checar tamanho, alinhamento, limites e não sobreposição de staging/scratch/escrita com fontes ou regiões de terceiros; exclusividade até conclusão, inclusive entre resume e publicação. Revalidar após mudança de sessão/cache. Sem lease, não tocar as regiões. | Modelo + mapa/ocupação por configuração, não uma lista de IDs; SS-03/04/22/29 |
| Entrada e coordenador / `lslibrary.c` | `submit(kind, scope, slot, identity) → generation/status`. L+R, mais de um botão de slot e HOME fechado não disparam; combinação mantida não enfileira nem reinicia; um único pedido imutável retém lease e dispositivo. O callback de input não executa I/O nem espera worker. | HOME, perfis, worker e catálogo de resultados; SS-05/06/14/30 |
| Caminhos e capacidade / seam de storage | `resolve_root(plugin_origin)`, `slot_path`, `ensure_dir`, `get_free`. Usar prefixo do PRX carregado confirmado pelo CFW, não do título em execução; se não for possível provar a origem, não escolher por tentativa. IDs locais estáveis para UMD/ISO e homebrew com nome canônico, sem manipular argumento de boot, aceitar somente alfabeto seguro e comprimentos medidos; não usar apenas os primeiros nove caracteres para homebrew. Lidar com colisão no lookup via identidade completa no envelope. | PSPSDK/CFW e dispositivo montado; SS-05/07/08/09 |
| Publicador de slots / storage | `recover_slot`, `publish(slot, staged_bytes) → resultado`; arquivos e space check no mesmo volume, contagens exatas, geração anterior retida até commit validado. Um único publicador por vez. | Capacidade, hash/codec, primitivas medidas em FAT; SS-09/10/16 |
| Leitor e validador / storage e codec | `stage_and_validate(slot, expected_env) → snapshot validado ou erro`; leitura com contagem exata, origem do slot e geração atuais; sem suspend, sem modificar RAM original em qualquer recusa. Leitura da mesma operação verifica bounds, compatibilidade e hash antes de passar ao blob. | Envelope, lease e validator do codec; SS-11/12/13/21 |
| Blobs e ABI / subprojetos de save/load | Entradas com descritor validado/memória reservada; compressão recebe capacidade; restore usa a mesma gramática e descritor selados; não remove guards de limite no consumidor final. Tamanhos gerados e código/pilha aprovados como parte do build. | Link manual, compilador, contratos de perfil; SS-12/19/20/21 |
| Retomada e sinais / `utils.c` e `extras.S` | Estado normal, power patch transitório, alarme só do pedido, worker reutilizável. Não interromper sleep normal, callbacks alheios ou drivers não pertencentes ao plugin. Retirar o caminho de remapeamento de drivers, ou demonstrar que é necessário e que não modifica a flash persistente com prova específica antes de aceitar o perfil. | Eventos e ownership do perfil, T18 prova ABI e retorno em aparelho; SS-14/15/16/22/30 |
| Diagnóstico e feedback / HOME | `operation_result(generation, code, phase)` com mensagem PT-BR; estado retido no HOME e visível se voltar antes do TTL, nenhuma atualização em contexto de kernel suspenso. Telemetria opt-in com buffer limitado; sem escrita síncrona na fase crítica. | Renderer disponível no HOME por perfil, sem invasão de contexto; SS-17/18 |

### Análise de RAM e blobs

A base lê 32 MiB e mais 4 MiB em duas janelas distintas, e usa staging com limite de leitura de 28 MiB na v2. Os limites de leitura não provam o tamanho copiável, a exclusividade da região nem que todos os 36 MiB comprimem abaixo de 28 MiB. Reservar a capacidade no perfil e abortar compressão antes do primeiro write fora da janela; caso incompressível demais é `STATE_TOO_LARGE`, não corrupção. O orçamento inclui código e stack (incluindo tabela FastLZ), alinhamento e descritor. Auditar os dois linkfiles, o endereço do scratch e a ABI restaurada contra mapa e alias reais; garantir que nem a RAM restaurada sobrescreve a validação/controle, nem staging/stack sobrepõem jogo, cache ou plugin. Confirmar que estas duas regiões são suficientes por variante: se não, a célula continua bloqueada e o layout deve voltar à revisão; não expandir silenciosamente.

PSP-1000: recusar, falta o staging extra exigido por este desenho. PSP-2000/3000/Go: candidatos, não aprovação automática. E1000 e demais revisões com RAM extra: registrar mapa e ocupação, capability e política de recusa/suporte; nenhum ID desconhecido ganha entrada executável por default. Jogos/homebrews/configurações com RAM adicional em uso concorrem pelo lease, mesmo em aparelho homologado.

## Data Models

| Modelo | Campos e invariantes |
| --- | --- |
| `RuntimeProfile` | ID do perfil; firmware, CFW/revisão exatos, modelo/revisão detectável, mapas/reservas/alias; evidência de hooks e ABI; origem/media/driver/cache admitidos; capacidade de diagnosticar condição desconhecida. Se revisão ou inventário não podem ser provados, recusar, não inventar ID. |
| `Operation` | Geração monotônica na sessão, save/load, local/global, slot, identidade de conteúdo, dispositivo, path e lease imutáveis; resultado iniciado/terminado exatamente uma vez. Novo nome local tem ID de título ou identificador de homebrew derivado de caminho canônico; envelope compara identidade completa. |
| `SnapshotEnvelope v1` | Magic novo, versão e tamanho de cabeçalho fixo/limitado em little-endian; tipo e slot, geração persistente, identidade local/global, ID de instalação, IDs exatos de perfil/build/layout, inventário de módulos/plugins ativo, driver e descritor de mídia, dois segmentos ordenados com offset, comprimento comprimido e comprimento expandido alvo; digest SHA-256 da serialização canônica de cabeçalho sem digest e dos bytes dos fluxos. Campos de retomada são referências/offsets validados e vinculados ao perfil, não ponteiros aceitos de arquivo. Sem fallback de magic v2. |
| `ValidationEvidence` | Data, commit/digest Docker e hashes PRX/blobs, ambiente exato, conteúdo de teste identificado sem anexos protegidos, caso E/SS, comando ou passos e saída/medição, PASS/FAIL/PENDENTE/NÃO APLICÁVEL com justificativa. |

Validar versão, comprimento real, soma sem overflow, segmentos crescentes sem sobreposição, offset inicial e tamanho final exatos, entradas não vazias e output exatamente 32/4 MiB no perfil inicial. O mesmo caminho de gramática usado para restore deve conseguir pré-validar em modo contagem sem emitir bytes originais: valida tokens, limites de input, referências a saída já produzida e output exato. Quando o formato/link mudar, teste invariância entre pré-validação e decodificação. Não alocar uma segunda imagem de 36 MiB. Manter staging validado sob lease até terminar o uso, sem reabrir arquivo ou recarregar source entre as duas etapas. Impedir suspensão disparada por arquivo isolado, formato desconhecido ou dados de outro pedido.

Compatibilidade: o global não exige título corrente igual, mas toda identidade de ambiente deve coincidir e a mídia/caminho salvo deve existir com identidade confirmável. Slots locais exigem identidade do jogo/homebrew. A instalação gera token local não secreto sem identificadores do dispositivo nem chaves na telemetria; copiar dados e token deliberadamente não é atestação de mesmo aparelho. Não recomendar bind por serial ou divulgar RAM. Manter o contrato de estados locais e não importar arquivos de terceiros.

Hashes em três usos distintos: padrão de instruções valida *seleção de hook*; SHA-256 do envelope detecta corrupção acidental, mas não autentica quem consegue regravar o arquivo; SHA-256 do PRX/blobs dá rastreabilidade. Assinatura de release com chave gerida tem valor para cadeia de distribuição, mas não substitui validação de RAM e não é necessária/nem proposta para slots. Não introduzir chave embutida, assinatura obrigatória ou rotina criptográfica própria. Selecionar biblioteca estabelecida/disponível e medir seu custo no gate de build/formato. Não documentar uploads ou testes com snapshots reais fora do dispositivo de teste.

### Espaço e recuperação

**Reserva de pré-save:** arredondar ao cluster `c` o máximo de bytes publicáveis pelo perfil (envelope + segmentos dentro do staging, sem dupla contagem), somar um cluster para metadados/entrada nova, com aritmética verificada. Se a unidade/capacidade não for confiável, `SPACE_UNKNOWN`. Igual à reserva é elegível. Não descontar o tamanho antigo na estimativa de espaço disponível: o arquivo antigo permanece. Confirmar diretório e checar espaço antes de suspender, revalidar no fim da captura para o tamanho real e tratar ENOSPC/erro de dispositivo na escrita. 10–20 MB descrevem arquivos comuns, não margem garantida.

**Publicação:** recuperar resíduo sob lock, escrever temporário no mesmo diretório, conferir bytes/sync/close e integridade, preservar canônico anterior com backup sem truncar, publicar novo canônico, confirmar publicação antes de remover backup. Uma falha até o commit mantém anterior validável se existia; erro de limpeza após commit sinaliza manutenção sem invalidar snapshot publicado. Em reinício, selecionar canônico válido; se ausente/inválido e backup válido, restaurar backup do mesmo slot; temporário isolado nunca substitui slot válido. Se não existe canônico nem backup de commit, `SLOT_NOT_FOUND`; arquivo presente mas inválido retorna `STATE_INVALID`. O critério de recuperação cobre interrupções do processo e falhas nos passos de I/O previstos, não promete durabilidade contra mídia perdida ou desligamento físico sem garantias do controlador. T11 mede rename, sync e visibilidade nos dois volumes e força falha em cada passo. Se não for comprovado, redesign de protocolo antes de habilitar overwrite, sem assumir semântica POSIX.

## Error Handling Strategy

| Classe/resultado | Ação e mensagem |
| --- | --- |
| `UNSUPPORTED_ENV`, `HOOK_MISMATCH`, `RAM_UNAVAILABLE`, `CACHE_CONFLICT` | Não armar operação; diagnóstico conforme o ambiente permita: “Ambiente não compatível”, “Não foi possível ativar os controles”, “Memória estendida indisponível” ou “Configuração de cache não compatível”. |
| `BUSY`, `INVALID_REQUEST` | Não tocar pedido ativo; “Operação em andamento” / “Comando ou título inválido”. Combinação ambígua não inicia trabalho. |
| `STORAGE_UNAVAILABLE`, `NO_SPACE`, `SPACE_UNKNOWN` | Não suspender; “Armazenamento indisponível”, “Espaço insuficiente” ou “Não foi possível verificar o espaço”. |
| `SLOT_NOT_FOUND`, `STATE_INVALID`, `STATE_INCOMPATIBLE`, `STATE_TOO_LARGE` | Não restaurar; “Slot vazio”, “Estado inválido”, “Estado incompatível” ou “Estado excede a memória disponível”. |
| `IO_ERROR`, `IO_TIMEOUT`, `SUSPEND_FAILED` | Liberar recursos próprios em ponto seguro; manter geração anterior; “Não foi possível salvar/carregar o estado”, “Tempo de gravação excedido” ou “Suspensão não concluída”. |
| Sucesso | “Estado salvo” após commit confirmado; “Estado carregado” após o estado restaurado retornar ao fluxo normal. |

Precedência: ambiente → conflito/ocupação → caminho e storage → existência → formato/limites/hash/codec → compatibilidade → restore/publicação. Falha de storage não vira slot vazio por conveniência. Erro após começar restore é falha crítica de homologação: não continuar com RAM parcialmente restaurada. Resposta prevista depende de validação prévia e da prova de ABI, não de tentar “desfazer” RAM já sobrescrita.

### Áudio: medir antes de escolher correção

Instrumentar início/fim de suspend, retomada com kernel vivo, primeiro/último bloco, prioridade, latência dos blocos, frames e ausência de áudio. Parear no mesmo aparelho/título: (A) sleep normal, (B) captura modernizada em build de diagnóstico com persistência desligada e sem publicação, (C) captura e gravação de uma vez, (D) escrita em blocos de até 64 KiB, prioridade normal e yield. B/C são comparadores de diagnóstico, nunca variantes de produção. Controlar volume, mídia, clocks, plugins e sinal contínuo. Se B já perde áudio, investigar ordem de resume, alarme, cache e retomada do áudio; se apenas C perde, priorizar janela de I/O. Não reinicializar driver de áudio globalmente como tentativa genérica. Orçamento de 120 s para persistência, medido desde início da fase; parar em fronteira cancelável, sem matar I/O de kernel em vôo e sem declarar timeout rígido se chamada síncrona não regressar. Homologar apenas quando sequência de 30 saves atende SS-15 e a prova mostra qual intervenção resolveu ou separou as hipóteses.

## Validação e homologação

| Evidência | Propósito | Não substitui |
| --- | --- | --- |
| Harness C de host + Lua/LuaJIT | Parser, limites, erros injetados, slots e state machine; corpora determinísticos sintéticos; executar casos E01–E14 onde aplicáveis | Kernel, cache e controle de retomada no PSP |
| Build Docker limpo e manifesto | Compilar/linkar PRX e blobs, checar tamanhos e que os bytes gerados entraram no PRX; registrar toolchain/imagem por digest/SHA-256 | Execução real, exclusividade de RAM |
| PPSSPP opcional | Aplicação user-mode para controles e codec convencional em dados sintéticos, ou justificar indisponibilidade | PRX CFW, módulos, ef0 real, energia e áudio |
| PSP real | Hook/rollback, GAME, RAM, cache, media, ms0/ef0, saves/loads repetidos, falta de slot, baixo espaço, áudio, sleep normal e remoção | Nenhum cenário de hardware é inferido de build/emulador |

### Matriz alvo — nenhuma célula homologada neste rascunho

| Ambiente | PSP-2000 (ms0) | PSP-3000 (ms0) | PSP Go (ef0 e ms0) |
| --- | --- | --- | --- |
| 6.60 / ARK-4 | Verificar distribuição, depois testar | Idem | Idem |
| 6.61 / ARK-4 | Pendente | Pendente | Pendente |
| 6.60 / PRO-C2 | Confirmar revisão, depois testar | Idem | Idem |
| 6.61 / PRO-C2 | Confirmar revisão, depois testar | Idem | Idem |
| 6.60 / LME | Confirmar revisão, depois testar | Idem | Idem |
| 6.61 / LME | Confirmar revisão, depois testar | Idem | Idem |
| PSP-1000 / combinação de controle | Recusa por RAM comprovada em PSP-1000 real e por fixtures | Não se aplica | Não se aplica |
| E1000 / outras revisões com RAM extra | Avaliar separadamente; suporte somente se mapa, ABI e testes completos | — | — |

Célula = aparelho/revisão, CFW/firmware exatos, volume e classe de mídia/driver liberada. Para cada célula válida testar homebrew próprio e jogo PSP nativo via mídia autorizada, apenas em configurações avaliadas; no Go, testar sem cartão, e com ambos os volumes, e habilitação explícita por `ms0:`. Em PSP com UMD físico, testar UMD e ISO em cada modo que se pretende anunciar; recusar os demais e documentar disposição, sem mascarar falta de aparelho. Incluir meio rápido e lento nos cenários de áudio de cada perfil anunciado; repetir 10 ciclos para load e 30 saves por cenário de áudio, não computar retry, e testar sleep natural antes/depois. `NÃO APLICÁVEL` exige evidência de que a combinação não é distribuída ou o hardware não oferece a mídia; indisponibilidade do equipamento fica `PENDENTE`. Matriz sem lacunas não significa suportar todas as configurações de cache; significa que cada variante recebe resultado e motivação.

### Instalação proposta para futura documentação de uso

Configuração manual: acrescentar **uma** entrada GAME no local ativo de `PLUGINS.TXT` por instalação; exemplos para os caminhos padrão, a validar nas células:

```text
game, ms0:/seplugins/pspstates.prx, on
game, ef0:/seplugins/pspstates.prx, on
```

No Go escolher apenas a linha do PRX instalado. Não duplicar entre pasta `seplugins` e savedata de ARK; não editar arquivo alheio pelo plugin. Para PRO-C2/LME, verificar arquivo `GAME.TXT` e sintaxe `ms0:/seplugins/pspstates.prx 1` ou `ef0:/seplugins/pspstates.prx 1` na revisão testada. Desabilitar/remover só a linha do ShadowStates em sessão seguinte, sem apagar slots por padrão. Não habilitar VSH, POPS ou `always`. Nunca instalar o dummy em `flash0:/kd` para passar no gate. Preferir saves nativos do jogo como dados duráveis.

## Risks & Concerns

| Evidência | Consequência | Mitigação e gate |
| --- | --- | --- |
| `main.c`: offsets, módulos possivelmente ainda não iniciados, ausência de rollback simétrico | Patch de kernel errado/confuso com outro plugin | T1–T3/T17: casos ausente/ambíguo/ABI divergente e rollback; zero write antes de conferir plano |
| `main.c`: extrai ID por setor/parte do path sem prova dos retornos | Identidade ou slot incorretos | T5: identificador canônico, validação de limites e stubs para fontes falhantes |
| `extras.S` e blobs: registradores, retorno copiado e regiões fixas | Salto inválido, stack sobre snapshot, RAM de terceiros | T4/T13/T14/T18: orçamento, regiões disjuntas, codec limitado, artefato no PRX e sleep real |
| `utils.c`: resultados ignorados, flags globais e worker finaliza após primeiro load | Tela preta, slot trocado ou load subsequente perdido | T8–T12/T15/T18: resultado explícito, lease e geração, pré-validação sem suspend |
| `utils.c`: save truncante, prioridade alta, delay fixo e recadastro de drivers | Perda de slot/áudio e efeito no firmware | T10/T11/T18–T20: commit recuperável, persistência cooperativa, evidência e eliminação/justificativa de interferência |
| README v2: RAM inclui conteúdo sensível e restaura a própria versão | Vazamento e self-downgrade | T8/T21/T22: envelope estrito, logs reduzidos, nenhum dump em relatório e não compartilhar slots |
| Distintas revisões CFW e capacidade de dispositivo | Perfil falso-positivo e Go não homologado | T1/T6/T23: evidência por combinação e origem, testes em hardware, sem reduzir matriz de forma implícita |
| Sem testes atuais e build dos blobs desacoplado | Regressão silenciosa ou blobs antigos | T13/T23/T24: build limpo, manifestação de hashes, testes por AC e verificador fresco |

## Tech Decisions

| Proposta para aprovação | Escolha | Trade-off |
| --- | --- | --- |
| Habilitação | Perfis fechados com verificação pré-patch e capability RAM | Mais evidência por variante, recusa conservadora |
| Setup e persistência | Raiz do PRX; temporário e geração anterior preservada no mesmo volume | Exige espaço adicional e prova do filesystem |
| Formato | Envelope novo e fixo, validação de codec e SHA-256, sem migração | Estados antigos incompatíveis por segurança de restauração |
| Kernel e áudio | Manter pipeline suspend/resume com I/O cooperativo fora da fase crítica | Investigar o sintoma com controles; sem prometer desempenho da mídia |
| Prova | Testes de host + hardware obrigatório; PPSSPP somente auxiliar | Custo de aparelhos, não substituível por build |

Nenhum ADR entra como vigente antes da aprovação. Alteração futura de pacotes ou fronteiras exige atualizar `docs/CODE-STRUCTURE.md` e registrar a decisão aprovada conforme `AGENTS.md`.
