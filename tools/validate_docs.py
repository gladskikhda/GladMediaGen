#!/usr/bin/env python3
"""Проверка целостности комплекта GladMediaGen без обязательных внешних зависимостей.

Запуск из корня репозитория:
    python3 tools/validate_docs.py

Скрипт проверяет структуру, трассировку R01-R11, граф задач, статусы,
относительные ссылки и синтетические примеры профилей. Он не заменяет
содержательное ревью и не проверяет реальные API.
"""

from __future__ import annotations

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ERRORS: list[str] = []
WARNINGS: list[str] = []

REQUIRED = [
    "README.md",
    "AGENTS.md",
    "PLAN.md",
    "STATUS.md",
    "CHANGELOG.md",
    "docs/BRIEF.md",
    "docs/UX.md",
    "docs/ARCH.md",
    "docs/API.md",
    "docs/DONORS.md",
    "docs/DECISIONS.md",
    "docs/SECURITY.md",
    "docs/RISKS.md",
    "docs/QA.md",
    "docs/REVIEW-v1.1.md",
    "docs/PROVIDER_MATRIX.md",
    "docs/AGENT_REPORT_TEMPLATE.md",
    "tasks/README.md",
    "examples/image.json",
    "examples/video.json",
    "schemas/profile.schema.json",
    "tools/validate_docs.py",
]


def error(message: str) -> None:
    ERRORS.append(message)


def warn(message: str) -> None:
    WARNINGS.append(message)


def read(rel: str) -> str:
    path = ROOT / rel
    if not path.exists():
        error(f"Нет обязательного файла: {rel}")
        return ""
    return path.read_text(encoding="utf-8")


def check_required() -> None:
    for rel in REQUIRED:
        if not (ROOT / rel).is_file():
            error(f"Нет обязательного файла: {rel}")
    for i in range(1, 16):
        rel = f"tasks/G{i:02}.md"
        if not (ROOT / rel).is_file():
            error(f"Нет карточки задачи: {rel}")
    if "GladMediaGen" not in read("docs/BRIEF.md"):
        error("docs/BRIEF.md не похож на исходное ТЗ: отсутствует GladMediaGen")


def check_requirements() -> set[str]:
    text = read("docs/UX.md")
    found = set(re.findall(r"^##\s+(R\d{2})\b", text, flags=re.M))
    expected = {f"R{i:02}" for i in range(1, 12)}
    missing = expected - found
    extra = found - expected
    if missing:
        error("В docs/UX.md нет требований: " + ", ".join(sorted(missing)))
    if extra:
        error("В docs/UX.md лишние требования: " + ", ".join(sorted(extra)))
    if len(re.findall(r"^##\s+R\d{2}\b", text, flags=re.M)) != 11:
        error("В docs/UX.md должно быть ровно 11 заголовков R01-R11")
    return expected


def parse_tasks(expected_requirements: set[str]) -> dict[str, dict]:
    tasks: dict[str, dict] = {}
    for i in range(1, 16):
        gid = f"G{i:02}"
        rel = f"tasks/{gid}.md"
        text = read(rel)
        if not text:
            continue
        m = re.search(r"^#\s+(G\d{2})\s+·\s+(.+)$", text, flags=re.M)
        if not m:
            error(f"{rel}: нет заголовка '# Gxx · Название'")
            continue
        if m.group(1) != gid:
            error(f"{rel}: ID в заголовке {m.group(1)} не совпадает с именем файла")
        title = m.group(2).strip()
        role_m = re.search(r"^- \*\*Роль:\*\*\s*(.+)$", text, flags=re.M)
        deps_m = re.search(r"^- \*\*Зависит от:\*\*\s*(.+)$", text, flags=re.M)
        size_m = re.search(r"^- \*\*Размер:\*\*\s*(.+)$", text, flags=re.M)
        req_m = re.search(r"^- \*\*Требования:\*\*\s*(.+)$", text, flags=re.M)
        if not all([role_m, deps_m, size_m, req_m]):
            error(f"{rel}: неполная шапка (нужны Роль, Зависит от, Размер, Требования)")
            continue
        role = role_m.group(1).strip()
        deps_text = deps_m.group(1).strip()
        deps = re.findall(r"G\d{2}", deps_text) if deps_text not in {"—", "-", ""} else []
        size = size_m.group(1).strip()
        reqs = re.findall(r"R\d{2}", req_m.group(1))
        if size not in {"S", "M", "L"}:
            error(f"{rel}: недопустимый размер {size}")
        if len(reqs) != len(set(reqs)):
            error(f"{rel}: повтор требований в шапке")
        unknown_reqs = set(reqs) - expected_requirements
        if unknown_reqs:
            error(f"{rel}: неизвестные требования {sorted(unknown_reqs)}")
        for dep in deps:
            if dep == gid:
                error(f"{rel}: задача зависит от себя")
        for heading in ["## Цель", "## Что сделать", "## Критерии приёмки", "## Проверки", "## Вне объёма", "## Отчёт"]:
            if heading not in text:
                error(f"{rel}: отсутствует раздел {heading}")
        if "TODO" in text or "TBD" in text:
            warn(f"{rel}: содержит TODO/TBD")
        tasks[gid] = {"title": title, "role": role, "deps": deps, "size": size, "reqs": reqs, "text": text}
    if set(tasks) != {f"G{i:02}" for i in range(1, 16)}:
        error("Набор карточек задач не соответствует G01-G15")
    return tasks


def check_cycles(tasks: dict[str, dict]) -> None:
    state: dict[str, int] = {}

    def visit(node: str, trail: list[str]) -> None:
        state[node] = 1
        for dep in tasks.get(node, {}).get("deps", []):
            if dep not in tasks:
                error(f"{node}: зависимость {dep} не существует")
                continue
            if state.get(dep) == 1:
                cycle = " → ".join(trail + [node, dep])
                error(f"Цикл зависимостей: {cycle}")
            elif state.get(dep, 0) == 0:
                visit(dep, trail + [node])
        state[node] = 2

    for node in tasks:
        if state.get(node, 0) == 0:
            visit(node, [])


def check_plan(tasks: dict[str, dict]) -> None:
    text = read("PLAN.md")
    rows: dict[str, dict] = {}
    pattern = re.compile(r"^\|\s*\[(G\d{2})\]\(tasks/G\d{2}\.md\)\s*\|\s*([^|]+)\|\s*([^|]+)\|\s*([^|]+)\|\s*([SML])\s*\|$")
    for line in text.splitlines():
        m = pattern.match(line.strip())
        if not m:
            continue
        gid, title, deps_text, role, size = [x.strip() for x in m.groups()]
        deps = re.findall(r"G\d{2}", deps_text) if deps_text not in {"—", "-", ""} else []
        rows[gid] = {"title": title, "deps": deps, "role": role, "size": size}
    if set(rows) != {f"G{i:02}" for i in range(1, 16)}:
        error("PLAN.md: таблица карточек должна содержать ровно G01-G15")
    for gid, task in tasks.items():
        row = rows.get(gid)
        if not row:
            error(f"PLAN.md: нет строки для {gid}")
            continue
        if set(row["deps"]) != set(task["deps"]):
            error(f"PLAN.md: зависимости {gid} не совпадают с карточкой")
        if row["size"] != task["size"]:
            error(f"PLAN.md: размер {gid} не совпадает с карточкой")
        if row["role"] != task["role"]:
            error(f"PLAN.md: роль {gid} не совпадает с карточкой")
        if row["title"] != task["title"]:
            error(f"PLAN.md: название {gid} не совпадает с карточкой")


def check_status(tasks: dict[str, dict]) -> None:
    text = read("STATUS.md")
    allowed = {"waiting", "ready", "active", "review", "blocked", "merged"}
    statuses: dict[str, str] = {}
    for line in text.splitlines():
        m = re.match(r"^\|\s*(G\d{2})\s*\|\s*([a-z]+)\s*\|", line.strip())
        if m:
            statuses[m.group(1)] = m.group(2)
    if set(statuses) != {f"G{i:02}" for i in range(1, 16)}:
        error("STATUS.md: таблица должна содержать ровно G01-G15")
    for gid, status in statuses.items():
        if status not in allowed:
            error(f"STATUS.md: недопустимый статус {gid}: {status}")
        if status in {"ready", "active", "review", "merged"}:
            for dep in tasks.get(gid, {}).get("deps", []):
                if statuses.get(dep) != "merged":
                    error(f"STATUS.md: {gid} в статусе {status}, но зависимость {dep} не merged")
    if statuses.get("G01") not in {"ready", "active", "review", "merged"}:
        warn("STATUS.md: G01 ещё не ready; проверьте стартовое состояние")


def check_decisions() -> None:
    text = read("docs/DECISIONS.md")
    for i in range(1, 6):
        if not re.search(rf"\bD{i}\b", text):
            error(f"docs/DECISIONS.md: нет решения D{i}")


def check_provider_matrix() -> None:
    text = read("docs/PROVIDER_MATRIX.md")
    urls = re.findall(r"https://(?:routerai\.ru|kodikrouter\.ru)/[^\s|)]+", text)
    if len(urls) < 8:
        error(f"docs/PROVIDER_MATRIX.md: ожидается 8 адресов, найдено {len(urls)}")
    if "не проверено" not in text:
        warn("docs/PROVIDER_MATRIX.md: не отмечено стартовое состояние «не проверено»")


def check_no_secret_keys(rel: str, value: object, path: str = "") -> None:
    if isinstance(value, dict):
        for key, child in value.items():
            if re.search(r"(api[_-]?key|secret|password|access[_-]?token|refresh[_-]?token)", key, re.I):
                error(f"{rel}: подозрительный ключ '{path}{key}'")
            check_no_secret_keys(rel, child, f"{path}{key}.")
    elif isinstance(value, list):
        for i, child in enumerate(value):
            check_no_secret_keys(rel, child, f"{path}[{i}].")


def check_example_semantics(rel: str, data: dict) -> None:
    modes = data.get("model", {}).get("modes", [])
    if not modes:
        error(f"{rel}: нет режимов")
    for mode in modes:
        keys = [f.get("key") for f in mode.get("fields", [])]
        if len(keys) != len(set(keys)):
            error(f"{rel}: повтор ключей поля в режиме {mode.get('id')}")
        for field in mode.get("fields", []):
            if field.get("type") == "enum":
                options = field.get("options", [])
                if field.get("default") not in options:
                    error(f"{rel}: default поля {field.get('key')} не входит в options")
            if field.get("type") in {"int", "number"}:
                if field.get("min", 0) > field.get("max", 0):
                    error(f"{rel}: min > max у поля {field.get('key')}")
            if field.get("type") == "int" and not isinstance(field.get("default"), int):
                error(f"{rel}: default int-поля {field.get('key')} не целое")
        for inp in mode.get("inputs", []):
            if inp.get("min", 0) > inp.get("max", 0):
                error(f"{rel}: min > max у входа {inp.get('role')}")
    protocol = data.get("protocol", {})
    for key in ["submit", "poll", "download"]:
        value = protocol.get(key)
        if value is not None and (not value.startswith("/") or value.startswith("//")):
            error(f"{rel}: protocol.{key} должен начинаться с одного '/'")


def check_json() -> None:
    schema_path = ROOT / "schemas/profile.schema.json"
    try:
        schema = json.loads(schema_path.read_text(encoding="utf-8"))
    except Exception as exc:  # noqa: BLE001
        error(f"schemas/profile.schema.json: {exc}")
        schema = None
    examples = []
    for rel in ["examples/image.json", "examples/video.json"]:
        try:
            data = json.loads((ROOT / rel).read_text(encoding="utf-8"))
        except Exception as exc:  # noqa: BLE001
            error(f"{rel}: {exc}")
            continue
        examples.append((rel, data))
        if data.get("enabled") is not False:
            error(f"{rel}: пример должен быть выключен (enabled: false)")
        if data.get("provider", {}).get("origin") != "https://demo.invalid":
            warn(f"{rel}: пример должен использовать домен .invalid")
        check_no_secret_keys(rel, data)
        check_example_semantics(rel, data)
    if schema is not None:
        try:
            import jsonschema  # type: ignore
        except ImportError:
            warn("jsonschema не установлен: проверена только структура примеров, не JSON Schema")
        else:
            for rel, data in examples:
                try:
                    jsonschema.validate(data, schema)
                except Exception as exc:  # noqa: BLE001
                    error(f"{rel}: не проходит schemas/profile.schema.json: {exc}")


def check_links() -> None:
    link_re = re.compile(r"\[[^\]]+\]\(([^)]+)\)")
    for path in ROOT.rglob("*.md"):
        text = path.read_text(encoding="utf-8")
        for target in link_re.findall(text):
            if target.startswith(("http://", "https://", "#", "mailto:")):
                continue
            target = target.split("#", 1)[0]
            if not target:
                continue
            if target.startswith(("docs/", "tasks/", "examples/", "schemas/", "tools/")):
                candidate = ROOT / target
            else:
                candidate = path.parent / target
            if not candidate.exists():
                error(f"{path.relative_to(ROOT)}: битая ссылка {target}")


def main() -> int:
    check_required()
    requirements = check_requirements()
    tasks = parse_tasks(requirements)
    covered = set()
    for gid, task in tasks.items():
        if gid != "G15":
            covered.update(task["reqs"])
    missing_coverage = requirements - covered
    if missing_coverage:
        error("Требования не покрыты реализационными задачами G01-G14: " + ", ".join(sorted(missing_coverage)))
    check_cycles(tasks)
    check_plan(tasks)
    check_status(tasks)
    check_decisions()
    check_provider_matrix()
    check_json()
    check_links()
    print(f"Проверено карточек: {len(tasks)}")
    print(f"Требований: {len(requirements)}")
    print(f"Предупреждений: {len(WARNINGS)}")
    for item in WARNINGS:
        print(f"WARN: {item}")
    print(f"Ошибок: {len(ERRORS)}")
    for item in ERRORS:
        print(f"ERROR: {item}")
    return 1 if ERRORS else 0


if __name__ == "__main__":
    sys.exit(main())
