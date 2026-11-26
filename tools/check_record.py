#!/usr/bin/env python3
"""Check that the project record is complete.

The record is the set of documents that say what is being built and how far it
has got: specs, progress logs, requirements, standing pages and the agent's
instruction files. The rules are listed in docs/process.md. Standard library
only, so the gate runs on a machine with nothing but Python 3.
"""

from __future__ import annotations

import argparse
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path

FRONTMATTER_FIELDS = ("title", "summary", "category", "audience", "tags")
STEP_STATES = ("Done", "In progress", "Not started", "Blocked")
READ_ONLY_AGENTS = ("spec-reviewer", "verifier")
EDIT_TOOLS = ("Write", "Edit", "NotebookEdit")
MAX_INSTRUCTION_LINES = 60
CLARIFICATION_MARKER = "[NEEDS CLARIFICATION"
ROOT_PAGES = ("AGENTS.md", "CLAUDE.md", "README.md", "CHANGELOG.md")
TRACEABILITY = "docs/traceability.md"

RECORD_NAME = re.compile(r"^(\d{3})-[a-z0-9][a-z0-9-]*\.md$")
LINK = re.compile(r"\[[^\]]*\]\(\s*<?([^)\s>]+)>?(?:\s+\"[^\"]*\")?\s*\)")
SCHEME = re.compile(r"^[a-zA-Z][a-zA-Z0-9+.-]*:")
HEADING = re.compile(r"^(#{1,6})\s+(.+?)\s*#*\s*$")
STATUS = re.compile(r"^\*\*Status:\*\*\s*(.+)$", re.MULTILINE)
REQUIREMENTS_LINE = re.compile(r"^\*\*Requirements:\*\*\s*(.+)$", re.MULTILINE)
REQUIREMENT_HEADING = re.compile(r"^###\s+(R\d+)\s+-\s+(.+?)\s*$", re.MULTILINE)
SCENARIO = re.compile(r"\*\*(S\d+)\.(\d+)\*\*")
SCENARIO_ID = re.compile(r"\bS\d+\.\d+\b")
SMALL_SCENARIO = re.compile(r"^-\s+\*\*(\d+)\*\*", re.MULTILINE)
IMPORT = re.compile(r"^@(\S+)\s*$", re.MULTILINE)

# Each pattern matches the fixed prefix of a credential format, never a value.
SECRET_PATTERNS = (
    ("private key", re.compile(r"-----BEGIN [A-Z ]*PRIVATE KEY-----")),
    ("GitHub token", re.compile(r"\bgh[pousr]_[A-Za-z0-9]{36,}\b")),
    ("GitHub token", re.compile(r"\bgithub_pat_[A-Za-z0-9_]{22,}\b")),
    ("Anthropic key", re.compile(r"\bsk-ant-[A-Za-z0-9_-]{20,}")),
    ("AWS access key", re.compile(r"\bAKIA[0-9A-Z]{16}\b")),
    ("Slack token", re.compile(r"\bxox[abprs]-[A-Za-z0-9-]{10,}")),
)


@dataclass
class Report:
    """Findings of one run."""

    errors: list[str] = field(default_factory=list)
    warnings: list[str] = field(default_factory=list)

    def error(self, path: Path | str, message: str) -> None:
        self.errors.append(f"{path}: {message}")

    def warn(self, path: Path | str, message: str) -> None:
        self.warnings.append(f"{path}: {message}")


@dataclass
class Spec:
    """What the checker reads from one file in docs/features."""

    path: Path
    number: str
    label: str
    kind: str
    status: str
    requirements: list[str]
    scenarios: list[str]
    verified: list[str]


def read(path: Path) -> str:
    return path.read_text(encoding="utf-8")


def strip_fences(text: str) -> str:
    """Blank out fenced code blocks, keeping the line count."""
    kept: list[str] = []
    fence = ""
    for line in text.splitlines():
        marker = line.strip()[:3]
        if fence:
            if marker == fence:
                fence = ""
            kept.append("")
        elif marker in ("```", "~~~"):
            fence = marker
            kept.append("")
        else:
            kept.append(line)
    return "\n".join(kept)


def strip_code(text: str) -> str:
    """Blank out fenced blocks and inline code, where links are examples."""
    return re.sub(r"`[^`\n]*`", "", strip_fences(text))


def frontmatter(text: str) -> dict[str, str] | None:
    """Return the top-level keys of the page's frontmatter, or None."""
    lines = text.splitlines()
    if not lines or lines[0].strip() != "---":
        return None
    fields: dict[str, str] = {}
    for line in lines[1:]:
        if line.strip() == "---":
            return fields
        match = re.match(r"^([A-Za-z][A-Za-z0-9_-]*):\s*(.*)$", line)
        if match:
            fields[match.group(1)] = match.group(2).strip()
    return None


def slug(heading: str) -> str:
    """The anchor GitHub gives a heading."""
    heading = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", heading)
    heading = heading.replace("`", "").replace("*", "").strip().lower()
    heading = re.sub(r"[^\w\s-]", "", heading)
    return re.sub(r"\s", "-", heading)


def anchors(text: str) -> set[str]:
    found: set[str] = set()
    for line in strip_fences(text).splitlines():
        match = HEADING.match(line)
        if not match:
            continue
        base = slug(match.group(2))
        candidate, count = base, 0
        while candidate in found:
            count += 1
            candidate = f"{base}-{count}"
        found.add(candidate)
    return found


def section(text: str, heading: str) -> str | None:
    """Body of a level-two section, without its fenced blocks."""
    body: list[str] = []
    inside = False
    for line in strip_fences(text).splitlines():
        if line.startswith("## "):
            if inside:
                break
            inside = line[3:].strip().lower().startswith(heading.lower())
            continue
        if inside:
            body.append(line)
    return "\n".join(body) if inside or body else None


def table_rows(text: str) -> list[list[str]]:
    """Cells of every table row, header and separator rows included."""
    rows = []
    for line in text.splitlines():
        line = line.strip()
        if line.startswith("|"):
            rows.append([cell.strip() for cell in line.strip("|").split("|")])
    return rows


def is_separator(row: list[str]) -> bool:
    return all(re.fullmatch(r":?-{3,}:?", cell) for cell in row)


def relative(path: Path, root: Path) -> str:
    return path.relative_to(root).as_posix()


def is_template(path: Path) -> bool:
    return path.name.startswith("_")


def doc_pages(root: Path) -> list[Path]:
    docs = root / "docs"
    if not docs.is_dir():
        return []
    return sorted(page for page in docs.rglob("*.md") if not is_template(page))


def agent_pages(root: Path) -> list[Path]:
    folder = root / ".claude"
    return sorted(folder.rglob("*.md")) if folder.is_dir() else []


def records(root: Path, folder: str) -> list[Path]:
    path = root / "docs" / folder
    if not path.is_dir():
        return []
    return sorted(page for page in path.glob("*.md") if RECORD_NAME.match(page.name))


def check_frontmatter(root: Path, report: Report) -> None:
    for page in doc_pages(root):
        fields = frontmatter(read(page))
        if fields is None:
            report.error(relative(page, root), "no frontmatter")
            continue
        for name in FRONTMATTER_FIELDS:
            if not fields.get(name):
                report.error(relative(page, root), f"frontmatter has no {name}")


def check_links(root: Path, report: Report) -> None:
    pages = doc_pages(root) + agent_pages(root)
    pages += [root / name for name in ROOT_PAGES if (root / name).is_file()]
    for page in pages:
        text = read(page)
        for target in LINK.findall(strip_code(text)):
            if SCHEME.match(target):
                continue
            path_part, _, anchor = target.partition("#")
            resolved = (page.parent / path_part).resolve() if path_part else page
            if not resolved.exists():
                report.error(relative(page, root), f"link to missing file: {target}")
                continue
            if anchor and resolved.is_file() and resolved.suffix == ".md":
                if anchor.lower() not in anchors(read(resolved)):
                    report.error(relative(page, root), f"link to missing heading: {target}")
        if page.name == "CLAUDE.md":
            for target in IMPORT.findall(strip_fences(text)):
                if not (page.parent / target).is_file():
                    report.error(relative(page, root), f"import of missing file: @{target}")


def check_pairs(root: Path, report: Report) -> None:
    specs = {page.name: page for page in records(root, "features")}
    logs = {page.name: page for page in records(root, "progress")}
    for name in sorted(specs.keys() - logs.keys()):
        report.error(f"docs/features/{name}", "spec has no progress log with the same name")
    for name in sorted(logs.keys() - specs.keys()):
        report.error(f"docs/progress/{name}", "progress log has no spec with the same name")
    seen: dict[str, str] = {}
    for name in sorted(specs):
        number = name[:3]
        if number in seen:
            report.error(f"docs/features/{name}", f"number {number} is also used by {seen[number]}")
        seen[number] = name


def parse_spec(path: Path, root: Path, report: Report) -> Spec:
    text = read(path)
    where = relative(path, root)
    title = re.search(r"^#\s+((Feature|Change)\s+\d{3}:.*)$", text, re.MULTILINE)
    kind = "feature"
    label = path.stem
    if title is None:
        report.error(where, "title is not '# Feature NNN: <Name>' or '# Change NNN: <Name>'")
    else:
        label = title.group(1).strip()
        kind = title.group(2).lower()
    status = STATUS.search(text)
    if status is None:
        report.error(where, "no **Status:** line")
    status_text = status.group(1).strip() if status else ""
    if status and not status_text.lower().startswith("draft") and CLARIFICATION_MARKER in strip_code(text):
        report.error(where, "clarification marker in a spec that is past Draft")

    cited = REQUIREMENTS_LINE.search(text)
    requirements = sorted(set(re.findall(r"\bR\d+\b", cited.group(1)))) if cited else []

    if kind == "change":
        scenarios, verified = check_change(text, where, report)
    else:
        if cited is None:
            report.error(where, "no **Requirements:** line (write None when the feature cites none)")
        scenarios, verified = check_feature(text, where, report)
    return Spec(path, path.name[:3], label, kind, status_text, requirements, scenarios, verified)


def check_feature(text: str, where: str, report: Report) -> tuple[list[str], list[str]]:
    plain = strip_fences(text)
    scope_start = plain.find("**Scope:**")
    out_start = plain.find("**Not in scope:**")
    items: list[str] = []
    if scope_start < 0:
        report.error(where, "no **Scope:** table")
    else:
        scope_end = out_start if out_start > scope_start else len(plain)
        scope_body = plain[scope_start:scope_end].split("\n## ")[0]
        items = [row[0] for row in table_rows(scope_body) if re.fullmatch(r"S\d+", row[0])]
        if not items:
            report.error(where, "Scope table has no numbered item (S1, S2 ...)")
    if out_start < 0:
        report.error(where, "no **Not in scope:** list")
    else:
        out_body = plain[out_start:].split("\n## ")[0]
        if not re.search(r"^- \S", out_body, re.MULTILINE):
            report.error(where, "Not in scope lists nothing")

    scenarios: list[str] = []
    body = section(text, "Acceptance scenarios")
    if body is None:
        report.error(where, "no Acceptance scenarios section")
    else:
        scenarios = [f"{item}.{number}" for item, number in SCENARIO.findall(body)]
    with_scenario = {scenario.split(".")[0] for scenario in scenarios}
    for item in items:
        if item not in with_scenario:
            report.error(where, f"scope item {item} has no acceptance scenario")
    for item in sorted(with_scenario - set(items)):
        report.error(where, f"acceptance scenario cites {item}, which is not in Scope")

    proven: set[str] = set()
    verified: list[str] = []
    body = section(text, "Verification plan")
    if body is None:
        report.error(where, "no Verification plan section")
    else:
        for row in table_rows(body):
            ids = SCENARIO_ID.findall(row[0])
            proven.update(ids)
            if ids and has_result(row[-1]):
                verified.extend(ids)
        for scenario in scenarios:
            if scenario not in proven:
                report.error(where, f"scenario {scenario} has no row in the Verification plan")
        for scenario in sorted(proven - set(scenarios)):
            report.error(where, f"Verification plan cites {scenario}, which is not a scenario")
    return scenarios, verified


def check_change(text: str, where: str, report: Report) -> tuple[list[str], list[str]]:
    scenarios: list[str] = []
    body = section(text, "Acceptance scenarios")
    if body is None:
        report.error(where, "no Acceptance scenarios section")
    else:
        scenarios = SMALL_SCENARIO.findall(body)
        if not scenarios:
            report.error(where, "Acceptance scenarios lists nothing")
    verified: list[str] = []
    body = section(text, "Verification")
    if body is None:
        report.error(where, "no Verification section")
    else:
        rows = [row for row in table_rows(body) if re.fullmatch(r"\d+", row[0])]
        named = {row[0] for row in rows}
        verified = [row[0] for row in rows if has_result(row[-1])]
        for scenario in scenarios:
            if scenario not in named:
                report.error(where, f"scenario {scenario} has no row in Verification")
    return scenarios, verified


def has_result(cell: str) -> bool:
    return bool(cell) and cell.lower() != "pending" and not cell.startswith("<")


def check_logs(root: Path, report: Report) -> None:
    for page in records(root, "progress"):
        text = read(page)
        where = relative(page, root)
        if STATUS.search(text) is None:
            report.error(where, "no **Status:** line")
        for heading in ("Waiting on a decision", "Log"):
            if section(text, heading) is None:
                report.error(where, f"no {heading} section")
        body = section(text, "Steps")
        rows = table_rows(body) if body else []
        if not rows:
            report.error(where, "no Steps table")
            continue
        header = [cell.lower() for cell in rows[0]]
        if "state" not in header:
            report.error(where, "Steps table has no State column")
            continue
        column = header.index("state")
        for row in rows[1:]:
            if is_separator(row) or len(row) <= column:
                continue
            if row[column] not in STEP_STATES:
                report.error(
                    where,
                    f"step {row[0]} has state '{row[column]}'; "
                    f"states are {', '.join(STEP_STATES)}",
                )


def parse_requirements(root: Path) -> dict[str, tuple[str, bool]]:
    """Requirement id to its title and whether it is marked deferred."""
    page = root / "docs" / "requirements.md"
    if not page.is_file():
        return {}
    text = strip_fences(read(page))
    matches = list(REQUIREMENT_HEADING.finditer(text))
    found: dict[str, tuple[str, bool]] = {}
    for index, match in enumerate(matches):
        end = matches[index + 1].start() if index + 1 < len(matches) else len(text)
        body = text[match.end():end]
        found[match.group(1)] = (match.group(2), "**Deferred" in body)
    return found


def check_requirements(root: Path, specs: list[Spec], report: Report) -> None:
    requirements = parse_requirements(root)
    cited: set[str] = set()
    for spec in specs:
        for requirement in spec.requirements:
            cited.add(requirement)
            if requirement not in requirements:
                report.error(
                    relative(spec.path, root),
                    f"cites {requirement}, which is not in docs/requirements.md",
                )
    for requirement, (title, deferred) in requirements.items():
        if requirement not in cited and not deferred:
            report.error(
                "docs/requirements.md",
                f"{requirement} ({title}) is cited by no spec and is not marked deferred",
            )


def short_status(status: str) -> str:
    return re.split(r"[.,;]", status, maxsplit=1)[0].strip() or "None"


def render_traceability(root: Path, specs: list[Spec]) -> str:
    requirements = parse_requirements(root)
    lines = [
        "---",
        "title: Traceability",
        "summary: Generated table linking each requirement to the features that cite it and to how many "
        "of their acceptance scenarios have a recorded result.",
        "category: General",
        "audience: Developers",
        "tags: [traceability, requirements, generated]",
        "order: 90",
        "---",
        "",
        "# Traceability",
        "",
        "Generated by `python3 tools/check_record.py --write` from [requirements.md](requirements.md) and the",
        "specs in [features/](features/). This page is never edited by hand; the record check fails when it is",
        "out of date.",
        "",
        "## Requirements to features",
        "",
        "| Requirement | Title | Feature | Feature status | Scenarios | With a result |",
        "| --- | --- | --- | --- | --- | --- |",
    ]
    for requirement, (title, deferred) in requirements.items():
        citing = [spec for spec in specs if requirement in spec.requirements]
        if not citing:
            state = "Deferred" if deferred else "Not cited"
            lines.append(f"| {requirement} | {title} | None | {state} | 0 | 0 |")
        for spec in citing:
            lines.append(
                f"| {requirement} | {title} | [{spec.label}](features/{spec.path.name}) "
                f"| {short_status(spec.status)} | {len(spec.scenarios)} | {len(spec.verified)} |"
            )
    if not requirements:
        lines.append("| None | | | | 0 | 0 |")
    lines += ["", "## Features that cite no requirement", ""]
    uncited = [spec for spec in specs if not spec.requirements]
    for spec in uncited:
        lines.append(f"- [{spec.label}](features/{spec.path.name}), {short_status(spec.status)}")
    if not uncited:
        lines.append("None.")
    return "\n".join(lines) + "\n"


def check_traceability(root: Path, specs: list[Spec], report: Report) -> None:
    page = root / TRACEABILITY
    if not page.is_file():
        report.error(TRACEABILITY, "missing; run python3 tools/check_record.py --write")
    elif read(page) != render_traceability(root, specs):
        report.error(TRACEABILITY, "out of date; run python3 tools/check_record.py --write")


def check_secrets(root: Path, report: Report) -> None:
    pages = [page for page in (root / "docs").rglob("*.md")] if (root / "docs").is_dir() else []
    pages += agent_pages(root)
    pages += [root / name for name in ROOT_PAGES if (root / name).is_file()]
    for page in pages:
        text = read(page)
        for name, pattern in SECRET_PATTERNS:
            if pattern.search(text):
                report.error(relative(page, root), f"text that looks like a secret ({name})")


def check_agents(root: Path, report: Report) -> None:
    folder = root / ".claude" / "agents"
    for page in sorted(folder.glob("*.md")) if folder.is_dir() else []:
        where = relative(page, root)
        fields = frontmatter(read(page))
        if fields is None:
            report.error(where, "no frontmatter")
            continue
        for name in ("name", "description"):
            if not fields.get(name):
                report.error(where, f"frontmatter has no {name}")
        if fields.get("name") in READ_ONLY_AGENTS:
            tools = [tool.strip() for tool in fields.get("tools", "").split(",") if tool.strip()]
            if not tools:
                report.error(where, "a review agent must list its tools")
            for tool in tools:
                if tool in EDIT_TOOLS:
                    report.error(where, f"a review agent must not have the {tool} tool")
    folder = root / ".claude" / "commands"
    for page in sorted(folder.glob("*.md")) if folder.is_dir() else []:
        fields = frontmatter(read(page))
        if fields is None or not fields.get("description"):
            report.error(relative(page, root), "frontmatter has no description")


def check_instructions(root: Path, report: Report) -> None:
    page = root / "AGENTS.md"
    if not page.is_file():
        report.error("AGENTS.md", "missing")
        return
    count = len(read(page).splitlines())
    if count > MAX_INSTRUCTION_LINES:
        report.warn(
            "AGENTS.md",
            f"{count} lines, over {MAX_INSTRUCTION_LINES}; move detail into the page that owns it",
        )


def load_specs(root: Path, report: Report) -> list[Spec]:
    return [parse_spec(page, root, report) for page in records(root, "features")]


def check(root: Path) -> Report:
    """Run every rule against the repository at root."""
    report = Report()
    check_frontmatter(root, report)
    check_links(root, report)
    check_pairs(root, report)
    specs = load_specs(root, report)
    check_logs(root, report)
    check_requirements(root, specs, report)
    check_traceability(root, specs, report)
    check_secrets(root, report)
    check_agents(root, report)
    check_instructions(root, report)
    return report


def write_traceability(root: Path) -> None:
    specs = load_specs(root, Report())
    (root / TRACEABILITY).write_text(render_traceability(root, specs), encoding="utf-8")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--write", action="store_true", help=f"regenerate {TRACEABILITY} first")
    args = parser.parse_args(argv)
    root = args.root.resolve()
    if args.write:
        write_traceability(root)
    report = check(root)
    for line in report.warnings:
        print(f"WARN  {line}")
    for line in report.errors:
        print(f"ERROR {line}")
    print(f"record check: {len(report.errors)} errors, {len(report.warnings)} warnings")
    return 1 if report.errors else 0


if __name__ == "__main__":
    sys.exit(main())
