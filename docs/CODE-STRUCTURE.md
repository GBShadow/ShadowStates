# 🗺️ Estrutura de Código e Arquitetura — PspStates-Experiment

> Este mapa orienta humanos e agentes de IA sobre a responsabilidade de cada diretório e as fronteiras arquiteturais do projeto. Mantenha este arquivo sincronizado sempre que criar novos módulos.

---

## 🏗️ Visão Geral da Arquitetura

- **Padrão Arquitetural:** [Ex: Clean Architecture / Ports & Adapters / MVC / Modular Monolith]
- **Linguagem & Runtime:** [Ex: C# / .NET 8, TypeScript / Node.js, Python 3.11]
- **Ponto de Entrada:** [Ex: src/main.ts, Program.cs, app/main.py]

---

## 📂 Mapa de Diretórios e Responsabilidades

```
PspStates-Experiment/
├── src/                    # Código-fonte principal da aplicação
│   ├── domain/             # Entidades, regras puras de negócio e interfaces
│   ├── application/        # Casos de uso, DTOs e orquestração de serviços
│   ├── infrastructure/     # Acesso a banco de dados, clientes HTTP e I/O externo
│   └── presentation/       # Controllers, rotas, views ou endpoints da API
├── tests/                  # Testes automatizados
│   ├── unit/               # Testes unitários isolados
│   └── integration/        # Testes de integração e e2e
└── docs/                   # Governança, decisões e histórico do projeto
```

### Detalhamento dos Módulos

| Diretório | Responsabilidade | O que PODE conter | O que NÃO PODE conter |
| :--- | :--- | :--- | :--- |
| `src/domain/` | Núcleo de domínio | Entidades, Value Objects, interfaces | Dependências de I/O, ORM ou HTTP |
| `src/application/` | Regras de aplicação | Casos de uso, commands, queries, DTOs | Acesso direto a tabelas sem repositório |
| `src/infrastructure/` | Implementação técnica | DbContext, migrations, chamadas HTTP | Regras de validação de negócio |
| `src/presentation/` | Borda externa | Rotas, controllers, middlewares | Lógica de negócio ou queries de banco |

---

## 🔒 Invariantes de Isolamento de Camadas

1. **Direção das Dependências:** Camadas externas dependem de camadas internas. O Domínio não depende de nada externo.
2. **DTOs na Borda:** Nunca exponha modelos internos ou entidades de banco diretamente na resposta da API.
3. **Mudanças Arquiteturais:** Se alterar a responsabilidade de pastas ou criar novos pacotes, atualize esta tabela e registre uma decisão em `docs/decisoes-tecnicas/`.
