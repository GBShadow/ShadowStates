# ShadowStates — Guia para Agentes de IA

Repositório configurado com persistência e governança do agent-memory (stack: `generic`).

## 🛠️ Stack & Tecnologias

- **Linguagem & Runtime:** C (MIPS Allegrex / EABI), Assembly MIPS, PSP Kernel Plugin PRX (`USE_KERNEL_LIBC = 1`, `USE_KERNEL_LIBS = 1`, `BUILD_PRX = 1`)
- **Framework Principal:** PSPSDK (`psp-config --pspsdk-path`), `pspkernel`, `pspsystemctrl_kernel`, `psppower`, `psprtc`
- **Build System:** GNU Make + Docker `pspdev/pspdev:latest` (`Dockerfile.psp`, `scripts/build-psp.ps1`)
- **Compressão:** FastLZ (MIT, embarcado em `save_processing_data_src` e `load_processing_data_src`)
- **Testes:** [Definir framework de testes]

## 🚀 Comandos Operacionais

```bash
# Executar aplicação / ambiente de desenvolvimento
# [TODO: comando de dev]

# Compilação / Build
# [TODO: comando de build]

# Suite de testes
# [TODO: comando de teste]

# Lint e checagem de tipos
# [TODO: comando de lint]
```

## 🏛️ Padrões Arquiteturais e Diretrizes do Projeto

1. **Separação de Responsabilidades:**
   - Mantenha isolamento claro entre a camada de apresentação/rotas, lógica de negócio e persistência de dados.
   - Evite acoplamentos desnecessários; utilize injeção de dependências ou interfaces para dependências de I/O externo.
2. **Tratamento de Erros e Validação:**
   - Valide todas as entradas externas na borda do sistema antes de processar.
   - Retorne erros estruturados com códigos e mensagens claras para o consumidor.


## 🎯 Disciplinas de Engenharia (Invariantes Globais)

1. **Verify-Before-Accept (Evidência sobre inferência):**
   - Nenhuma tarefa é dada por concluída sem teste executado ou inspeção direta da superfície funcional alterada.
   - Lidere com o teste que discrimina a causa, não com suposições teóricas.
   - Toda verificação deve cobrir o caminho real de execução.

2. **Anti-Amnésia & Controle de Contexto:**
   - Em tarefas com múltiplos passos, mantenha o arquivo `STATE.md` atualizado na raiz com o objetivo ativo, decisões travadas e próximos passos.
   - Isole investigações extensas em subagentes efêmeros sempre que possível, trazendo apenas o diagnóstico consolidado para o contexto principal.

3. **Convenção de Idioma:**
   - **Código e comentários técnicos:** em **inglês** (nomes de variáveis, funções, classes, tabelas e colunas).
   - **Interface com o usuário e documentação:** em **português** (mensagens de validação/erro da UI, documentação, ADRs, PRs e commits).

4. **Git Hygiene & Conventional Commits:**
   - Todo commit deve seguir o padrão Conventional Commits (`feat:`, `fix:`, `refactor:`, `test:`, `docs:`, `chore:`).
   - Sem trailers de co-autoria gerados por IA.
   - Não realize commits sem atualizar a documentação correspondente quando houver alteração arquitetural ou de regras de negócio.

## 📚 Base de Conhecimento e Governança do Projeto

Este repositório possui uma base de governança versionada em `docs/` para permitir que qualquer desenvolvedor ou agente trabalhe com contexto completo, **mesmo sem ferramentas externas ou acesso ao agent-memory central**.

### 🧭 1. Como Consultar Conhecimento Antes de Agir

- **Modo Autônomo (Padrão para qualquer colaborador / agente sem agent-memory):**
  1. Consulte o índice central em [`docs/INDEX.md`](./docs/INDEX.md) para localizar decisões arquiteturais vigentes, regras de código e postmortems de erros.
  2. Consulte [`docs/CODE-STRUCTURE.md`](./docs/CODE-STRUCTURE.md) para verificar a responsabilidade de pastas e regras de camadas.
  3. Navegue até o arquivo específico em `docs/` para obter a diretriz completa.
- **Modo Integrado (Quando o `agent-memory` estiver disponível no ambiente):**
  - O brief de contexto essencial já está injetado no bloco de memória ao final deste arquivo.
  - Use o CLI rápido para roteamento antes de editar ou ao receber erros:
    ```bash
    python3 ~/projects/agent-memory/scripts/memory.py code "<caminho-do-arquivo>"
    python3 ~/projects/agent-memory/scripts/memory.py symptom "<mensagem-de-erro>"
    ```

### ✍️ 2. Como Registrar Novos Conhecimentos ao Concluir Tarefas

1. **Gravação Local Obrigatória (Sempre):**
   - Crie o registro na pasta correspondente em `docs/` e adicione a linha no [`docs/INDEX.md`](./docs/INDEX.md):
     - **Decisão Técnica Tomada:** `docs/decisoes-tecnicas/DEC-TEC-NNN-<slug>.md`
     - **Decisão de Negócio / Regra de Domínio:** `docs/decisoes-de-negocio/DEC-NEG-NNN-<slug>.md`
     - **Diretriz / Padrão de Código:** `docs/regras/REG-NNN-<slug>.md`
     - **Bug Real Resolvido (com causa comprovada):** `docs/erros/ERR-NNN-<slug>.md`
     - **Débito Técnico Latente / Não Corrigido Agora:** `docs/debitos-tecnicos/DEB-TEC-NNN-<slug>.md`
     - **Lição Prática Reutilizável:** `docs/aprendizados/APR-NNN-<slug>.md`
     - **Novo Contrato / Schema de Integração:** `docs/estruturas/EST-NNN-<slug>.md`
2. **Sincronização com o `agent-memory` Central (Se disponível):**
   - Se `~/projects/agent-memory` estiver presente, registre também na memória central e execute `inject.py` para atualizar os briefs.
3. **Prevenção de Drift e Atualização do Índice:**
   - Após criar ou alterar qualquer arquivo em `docs/`, execute:
     ```bash
     python3 scripts/sync_docs.py          # Atualiza docs/INDEX.md a partir dos arquivos reais
     python3 scripts/sync_docs.py --check  # Modo CI / pre-commit: valida integridade e drift
     ```
   - O script reconstrói as tabelas do catálogo automaticamente, garantindo paridade entre todos os desenvolvedores.
## 🔒 Regras de Imutabilidade e Preservação Histórica

Os documentos em `docs/` seguem regras estritas de ciclo de vida e imutabilidade:

1. **Corpo Congelado (Nunca reescreva o passado):**
   - `decisoes-tecnicas/`, `decisoes-de-negocio/`, `regras/` e `erros/` têm o corpo **congelado**.
   - É terminantemente proibido reescrever o texto de uma decisão antiga ou postmortem para adequá-lo ao presente.
2. **Como Alterar uma Decisão Passada (Superação):**
   - **NUNCA altere o arquivo antigo.**
   - Crie uma nova decisão com o próximo ID (ex: `DEC-TEC-002-...md`).
   - No arquivo antigo, mude o frontmatter para `status: "superada"` e aponte `superseded_by: "DEC-TEC-002"`.
   - Atualize [`docs/INDEX.md`](./docs/INDEX.md) marcando o status da antiga como `superada` e da nova como `vigente`.
3. **Como Encerrar um Débito Técnico:**
   - A descrição original da falha latente em `docs/debitos-tecnicos/` é **imutável**.
   - Ao solucionar o débito, acrescente **apenas** a seção `## ✅ Resolução` ao final do arquivo com data, commit/PR e explicação da estratégia adotada.
   - Mude o frontmatter para `status: "resolvido"` e atualize [`docs/INDEX.md`](./docs/INDEX.md).
4. **Postmortems de Erros (`erros/`):**
   - Fatos históricos comprovados (`evidence: "verificado"`) não são apagados nem editados.
   - Novos aprendizados de um incidente geram novo registro em `erros/` ou em `aprendizados/`.

<!-- BEGIN:AGENT-MEMORY -->
## 🧠 Memória Persistente dos Agentes

> Bloco gerado por `agent-memory/scripts/inject.py`. **Não edite à mão** — as
> alterações vão em `~/projects/agent-memory` e são reinjetadas de lá.

Repositório de memória: `~/projects/agent-memory`
Antes de qualquer tarefa neste projeto, este brief já está carregado. Para o
detalhe completo use a skill `agent-memory` ou os comandos abaixo.

```bash
python3 ~/projects/agent-memory/scripts/memory.py code "<arquivo-que-vou-editar>"
python3 ~/projects/agent-memory/scripts/memory.py symptom "<mensagem-de-erro>"
python3 ~/projects/agent-memory/scripts/memory.py load PspStates-Experiment
```

> ⚙️ Gerado por `scripts/brief.py` — **não edite à mão**. Carregado em toda sessão. Detalhe completo: `memory.py code <arquivo>` / `memory.py symptom "<erro>"`.

### 🚫 Proibições técnicas

- NUNCA publicar `@ApiOperation` sem o campo `description` ou apenas com `summary` raso `REG-DOC-001`
- NUNCA omitir respostas de erro em `@ApiResponse` cobrindo apenas status 200/201 `REG-DOC-001`
- NUNCA usar exemplos genéricos ou fictícios como `example: "string"` ou `example: 0` `REG-DOC-001`
- NUNCA deixar DTOs de entrada ou saída sem decorators de propriedade `REG-DOC-001`
- NUNCA esconder peculiaridades de parâmetros de rota `REG-DOC-001`
- NUNCA usar segredos (Secret Keys) curtos (< 256 bits / 32 caracteres) `REG-SEC-002`
- NUNCA armazenar senhas em texto puro ou com algoritmos obsoletos (MD5, SHA1) `REG-SEC-002`
- NUNCA inverter a ordem dos Middlewares de Autenticação no pipeline HTTP `REG-SEC-002`
- NUNCA incluir dados sensíveis (senhas, dados bancários) no payload do Token JWT `REG-SEC-002`

### 🏛️ Decisões vigentes

- Orquestração de modelos por carga cognitiva com fallback funcional `DEC-TEC-005`
- Filtro de Stack no Roteamento Global da Memória, por Tecnologia Discriminante `DEC-TEC-010`

### ♻️ Já resolvido em outro contexto (aplica-se aqui)

- Aprendizado: Isolamento e Determinismo em Testes Unitários — origem `global` `APR-GER-002`
- Aprendizado: Padronização de Exceções de Domínio e Respostas de Erro HTTP — origem `global` `APR-GER-001`
- Kanban addComment sem verificação de permissão — origem `svelte-app-clean-arch` `DEB-TEC-005`
- _… +15 — `memory.py solve "<problema>"`._

> Padrão agnóstico de stack: confira a equivalência em `index-por-sintoma.md` (♻️) antes de aplicar.

### 🧭 Antes de agir

1. Vou editar um arquivo → `memory.py code <caminho>`
2. Recebi um erro → `memory.py symptom "<mensagem>"`
3. Vou decidir algo → checar `decisoes-tecnicas/` (protocolo `SKI-GER-001`)
4. Ao concluir → registrar com `evidence` + `source_refs`, depois `score.py` e `reindex.py`
<!-- END:AGENT-MEMORY -->
