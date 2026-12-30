#!/usr/bin/env python3
"""
Sincronizador e Validador de Documentação Local — Anti-Drift.

Varre os arquivos em docs/ (decisões, regras, erros, débitos, aprendizados e estruturas),
extrai seus metadados de frontmatter e regenera o docs/INDEX.md de forma determinística.
Garante paridade e consistência entre múltiplos desenvolvedores e agentes.

Uso:
    python3 scripts/sync_docs.py          # Sincroniza docs/INDEX.md a partir dos arquivos
    python3 scripts/sync_docs.py --check  # Modo CI / pre-commit: sai 1 se houver drift
"""
import os
import re
import sys
import subprocess
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
DOCS_DIR = REPO_ROOT / "docs"

CATEGORIAS = [
    ("decisoes-tecnicas",   "🏛️ Decisões Técnicas (ADRs)", [
        ("ID", lambda m, f: f"`{m.get('id', 'N/A')}`"),
        ("Título", lambda m, f: f"[{m.get('title', f.stem)}](./decisoes-tecnicas/{f.name})"),
        ("Status", lambda m, f: f"`{m.get('status', 'vigente')}`"),
        ("Data", lambda m, f: str(m.get('date', '—'))),
        ("Arquivo", lambda m, f: f"`{f.name}`"),
    ]),
    ("decisoes-de-negocio", "📋 Decisões de Negócio (BDRs)", [
        ("ID", lambda m, f: f"`{m.get('id', 'N/A')}`"),
        ("Título", lambda m, f: f"[{m.get('title', f.stem)}](./decisoes-de-negocio/{f.name})"),
        ("Status", lambda m, f: f"`{m.get('status', 'vigente')}`"),
        ("Data", lambda m, f: str(m.get('date', '—'))),
        ("Arquivo", lambda m, f: f"`{f.name}`"),
    ]),
    ("regras",              "🚫 Regras & Diretrizes Técnicas", [
        ("ID", lambda m, f: f"`{m.get('id', 'N/A')}`"),
        ("Título", lambda m, f: f"[{m.get('title', f.stem)}](./regras/{f.name})"),
        ("Escopo", lambda m, f: str(m.get('scope', 'global'))),
        ("Arquivo", lambda m, f: f"`{f.name}`"),
    ]),
    ("erros",               "🔥 Erros Conhecidos & Postmortems", [
        ("ID", lambda m, f: f"`{m.get('id', 'N/A')}`"),
        ("Sintoma / Título", lambda m, f: f"[{m.get('title', f.stem)}](./erros/{f.name})"),
        ("Data", lambda m, f: str(m.get('date', '—'))),
        ("Arquivo", lambda m, f: f"`{f.name}`"),
    ]),
    ("debitos-tecnicos",    "⚠️ Débitos Técnicos Abertos", [
        ("ID", lambda m, f: f"`{m.get('id', 'N/A')}`"),
        ("Título", lambda m, f: f"[{m.get('title', f.stem)}](./debitos-tecnicos/{f.name})"),
        ("Severidade", lambda m, f: f"**{m.get('severity', 'media')}**"),
        ("Status", lambda m, f: f"`{m.get('status', 'aberto')}`"),
        ("Arquivo", lambda m, f: f"`{f.name}`"),
    ]),
    ("aprendizados",        "💡 Aprendizados Consolidados", [
        ("ID", lambda m, f: f"`{m.get('id', 'N/A')}`"),
        ("Título / Padrão", lambda m, f: f"[{m.get('title', f.stem)}](./aprendizados/{f.name})"),
        ("Transferível", lambda m, f: str(m.get('transferivel', 'universal'))),
        ("Arquivo", lambda m, f: f"`{f.name}`"),
    ]),
    ("estruturas",          "📐 Estruturas & Contratos", [
        ("ID", lambda m, f: f"`{m.get('id', 'N/A')}`"),
        ("Descrição", lambda m, f: f"[{m.get('title', f.stem)}](./estruturas/{f.name})"),
        ("Arquivo", lambda m, f: f"`{f.name}`"),
    ]),
]


def parse_frontmatter(texto):
    """Extrai metadados do bloco YAML delimitado por '---'."""
    meta = {}
    corpo = texto
    if texto.startswith("---"):
        partes = texto.split("---", 2)
        if len(partes) >= 3:
            raw_yaml = partes[1]
            corpo = partes[2]
            for linha in raw_yaml.splitlines():
                if ":" in linha and not linha.startswith((" ", "\t", "-")):
                    k, v = linha.split(":", 1)
                    k = k.strip()
                    v = v.strip().strip("\"'")
                    if v.startswith("[") and v.endswith("]"):
                        meta[k] = [x.strip().strip("\"'") for x in v[1:-1].split(",") if x.strip()]
                    else:
                        meta[k] = v
    return meta, corpo


def carregar_registros():
    """Varre as subpastas e retorna dicionário categoria -> lista de (path, meta, corpo)."""
    registros = {cat: [] for cat, _, _ in CATEGORIAS}
    if not DOCS_DIR.is_dir():
        return registros

    for cat, _, _ in CATEGORIAS:
        pasta = DOCS_DIR / cat
        if not pasta.is_dir():
            continue
        for arq in sorted(pasta.glob("*.md")):
            if arq.name.startswith((".", "_")) or arq.name == ".template.md":
                continue
            texto = arq.read_text(encoding="utf-8")
            meta, corpo = parse_frontmatter(texto)
            registros[cat].append((arq, meta, corpo))
    return registros


def validar_invariantes(registros):
    """Verifica regras de imutabilidade e integridade mínima."""
    erros = []
    for cat, itens in registros.items():
        for arq, meta, corpo in itens:
            mid = meta.get("id", arq.stem)
            status = str(meta.get("status", "")).lower()

            # 1. Decisão superada exige superseded_by
            if status == "superada" and not meta.get("superseded_by"):
                erros.append(f"{arq.relative_to(REPO_ROOT)}: marcada como 'superada' mas sem campo 'superseded_by'")

            # 2. Débito resolvido exige seção de resolução
            if cat == "debitos-tecnicos" and status == "resolvido":
                if "## ✅ Resolução" not in corpo:
                    erros.append(f"{arq.relative_to(REPO_ROOT)}: status é 'resolvido' mas falta seção '## ✅ Resolução'")

    return erros


def gerar_index_md(projeto_nome, registros):
    """Constrói o conteúdo completo do docs/INDEX.md."""
    L = [
        f"# 🧭 Índice de Conhecimento e Governança — {projeto_nome}",
        "",
        "Este documento é o catálogo central de governança, arquitetura e histórico deste repositório.",
        "Qualquer desenvolvedor ou agente de IA que trabalhar neste projeto deve consultar e alimentar as tabelas abaixo.",
        "",
        "> ⚙️ Gerado e sincronizado automaticamente por `scripts/sync_docs.py`. Para atualizar, execute o script.",
        "",
        "---",
        "",
    ]

    for cat, titulo_secao, colunas in CATEGORIAS:
        itens = registros.get(cat, [])
        L.append(f"## {titulo_secao}")
        L.append("")

        headers = [col[0] for col in colunas]
        header_line = "| " + " | ".join(headers) + " |"
        sep_line = "| " + " | ".join([":---"] * len(headers)) + " |"
        L.append(header_line)
        L.append(sep_line)

        for arq, meta, _ in itens:
            row_vals = [col[1](meta, arq) for col in colunas]
            L.append("| " + " | ".join(row_vals) + " |")

        L.append("")
        L.append("---")
        L.append("")

    return "\n".join(L).rstrip() + "\n"


def sync_agent_memory(repo):
    """Se o agent-memory central estiver acessível, reinjeta o brief no AGENTS.md."""
    mem_root = Path(os.environ.get("AGENT_MEMORY_ROOT") or (Path.home() / "projects" / "agent-memory"))
    inject_script = mem_root / "scripts" / "inject.py"
    if inject_script.is_file():
        try:
            res = subprocess.run([sys.executable, str(inject_script), repo.name, "--repo", str(repo)],
                                 capture_output=True, text=True, timeout=15)
            if res.returncode == 0:
                print("  ✓ Brief do AGENTS.md sincronizado com a memória central (inject.py)")
        except Exception:
            pass


def main():
    check_mode = "--check" in sys.argv
    alvo_index = DOCS_DIR / "INDEX.md"

    if not DOCS_DIR.is_dir():
        print(f"❌ Diretório docs/ não encontrado em {REPO_ROOT}")
        return 1

    registros = carregar_registros()
    total_registros = sum(len(v) for v in registros.values())

    # 1. Validar integridade
    invariantes_quebradas = validar_invariantes(registros)
    if invariantes_quebradas:
        print("❌ Erros de integridade encontrados:")
        for err in invariantes_quebradas:
            print(f"  ✗ {err}")
        return 1

    # 2. Gerar novo índice
    novo_conteudo = gerar_index_md(REPO_ROOT.name, registros)
    conteudo_atual = alvo_index.read_text(encoding="utf-8") if alvo_index.is_file() else ""

    if check_mode:
        if novo_conteudo != conteudo_atual:
            print(f"❌ Drift detectado em docs/INDEX.md! Os arquivos em docs/ e o índice estão dessincronizados.")
            print("   Execute: python3 scripts/sync_docs.py")
            return 1
        print(f"✅ docs/INDEX.md em dia ({total_registros} registros verificados). Zero drift.")
        return 0

    if novo_conteudo != conteudo_atual:
        alvo_index.write_text(novo_conteudo, encoding="utf-8")
        print(f"✓ docs/INDEX.md atualizado com sucesso ({total_registros} registros catalogados).")
    else:
        print(f"= docs/INDEX.md já está atualizado ({total_registros} registros).")

    # 3. Sincronizar com a memória central se disponível
    sync_agent_memory(REPO_ROOT)
    return 0


if __name__ == "__main__":
    sys.exit(main())
