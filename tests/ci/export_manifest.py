#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Export what a YAML generator needs to know about `wmbus_radio`, as JSON.

The Home Assistant add-on is meant to build a board's ESPHome YAML from a few
choices (board, listen mode, diagnostics, MQTT). A generator that keeps its own
copy of the option list drifts the day an option is added, renamed or gets a
new default. So the add-on keeps no copy: it reads `examples/manifest.json`,
which this script writes from the two things that define the component -

  * the schema in `components/wmbus_radio/__init__.py` (read with `ast`, the
    same way tests/ci/check_example_defaults.py reads it, so ESPHome need not
    be installed): option name, required or not, default, allowed values,
    numeric range;
  * the board presets, `examples/**/*_clean.yaml`, included verbatim.

The manifest carries no version number on purpose. In this project the version
is the git tag, and the file travels with the tree: the add-on fetches it at a
tag and pins the generated YAML to the same tag, so the options it offers and
the component that will compile them come from one commit.

Run:
  python3 tests/ci/export_manifest.py           # rewrite examples/manifest.json
  python3 tests/ci/export_manifest.py --check   # CI: fail if it is out of date
"""
from __future__ import annotations

import ast
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
COMPONENT = ROOT / "components" / "wmbus_radio"
SCHEMA = COMPONENT / "__init__.py"
EXAMPLES = ROOT / "examples"
OUTPUT = EXAMPLES / "manifest.json"

MANIFEST_FORMAT = 1


class _Unresolved(Exception):
    pass


def _module_constants(tree: ast.Module) -> dict[str, object]:
    """Top-level NAME = <literal> assignments, resolved in file order.

    Dicts may use earlier constants as keys (BASE_CONFIG_DEFAULTS_LR1121 is
    keyed by CONF_* names), so each value is evaluated against what is known so
    far instead of with plain literal_eval.
    """
    known: dict[str, object] = {}
    for node in tree.body:
        if not (isinstance(node, ast.Assign) and len(node.targets) == 1
                and isinstance(node.targets[0], ast.Name)):
            continue
        try:
            known[node.targets[0].id] = _evaluate(node.value, known)
        except _Unresolved:
            pass
    # Built from the driver files at import time, not a literal.
    known["TRANSCEIVER_NAMES"] = sorted(
        p.stem.removeprefix("transceiver_").upper()
        for p in COMPONENT.glob("transceiver_*.cpp") if p.is_file())
    return known


def _evaluate(node: ast.AST, known: dict[str, object]):
    if isinstance(node, ast.Constant):
        return node.value
    if isinstance(node, ast.Name):
        if node.id in known:
            return known[node.id]
        raise _Unresolved(node.id)
    if isinstance(node, (ast.List, ast.Tuple, ast.Set)):
        return [_evaluate(e, known) for e in node.elts]
    if isinstance(node, ast.Dict):
        if any(k is None for k in node.keys):
            raise _Unresolved("dict unpacking")
        return {_evaluate(k, known): _evaluate(v, known)
                for k, v in zip(node.keys, node.values)}
    if isinstance(node, ast.Subscript):
        container = _evaluate(node.value, known)
        key = _evaluate(node.slice, known)
        try:
            return container[key]
        except (KeyError, IndexError, TypeError) as exc:
            raise _Unresolved(str(exc)) from exc
    if isinstance(node, ast.UnaryOp) and isinstance(node.op, ast.USub):
        return -_evaluate(node.operand, known)
    raise _Unresolved(type(node).__name__)


def _call_name(node: ast.AST) -> str:
    if isinstance(node, ast.Call):
        node = node.func
    if isinstance(node, ast.Attribute):
        prefix = _call_name(node.value)
        return f"{prefix}.{node.attr}" if prefix else node.attr
    if isinstance(node, ast.Name):
        return node.id
    return ""


def _describe_validator(node: ast.AST, known: dict[str, object]) -> dict:
    """Type, allowed values and range, as far as they can be read statically."""
    name = _call_name(node)
    short = name.rsplit(".", 1)[-1]
    out: dict = {}
    if short == "boolean":
        out["type"] = "boolean"
    elif short in ("int_range", "float_range") and isinstance(node, ast.Call):
        out["type"] = "integer" if short == "int_range" else "float"
        for kw in node.keywords:
            if kw.arg in ("min", "max"):
                try:
                    out[kw.arg] = _evaluate(kw.value, known)
                except _Unresolved:
                    pass
    elif short == "one_of" and isinstance(node, ast.Call):
        choices: list = []
        try:
            for arg in node.args:
                if isinstance(arg, ast.Starred):
                    value = _evaluate(arg.value, known)
                    choices.extend(value.keys() if isinstance(value, dict) else value)
                else:
                    choices.append(_evaluate(arg, known))
            out["type"] = "choice"
            out["choices"] = choices
        except _Unresolved:
            out["type"] = "choice"
    elif "pin_schema" in name:
        out["type"] = "pin"
    elif short == "string":
        out["type"] = "string"
    elif "time_period" in short:
        out["type"] = "time_period"
    elif short == "ensure_list":
        out["type"] = "list"
    else:
        out["type"] = "other"
    return out


def schema_options() -> list[dict]:
    tree = ast.parse(SCHEMA.read_text(encoding="utf-8"))
    known = _module_constants(tree)

    # The component's own schema is the one dict that declares radio_type;
    # nested schemas (on_frame, buffer_priority, the action) are not offered.
    target = None
    for node in ast.walk(tree):
        if isinstance(node, ast.Dict) and any(
                isinstance(k, ast.Call) and k.args
                and isinstance(k.args[0], ast.Name) and k.args[0].id == "CONF_RADIO_TYPE"
                for k in node.keys):
            target = node
            break
    if target is None:
        raise SystemExit("FAIL: the wmbus_radio schema dict (CONF_RADIO_TYPE) was not found")

    options = []
    for key, value in zip(target.keys, target.values):
        if not isinstance(key, ast.Call):
            continue
        kind = _call_name(key).rsplit(".", 1)[-1]
        if kind not in ("Optional", "Required") or not key.args:
            continue
        try:
            option = _evaluate(key.args[0], known)
        except _Unresolved:
            continue
        if not isinstance(option, str):
            continue
        entry: dict = {"name": option, "required": kind == "Required"}
        for kw in key.keywords:
            if kw.arg == "default":
                try:
                    entry["default"] = _evaluate(kw.value, known)
                except _Unresolved:
                    entry["default_computed"] = True
        entry.update(_describe_validator(value, known))
        options.append(entry)
    return options


def presets() -> list[dict]:
    out = []
    for path in sorted(EXAMPLES.rglob("*_clean.yaml")):
        text = path.read_text(encoding="utf-8")
        radio = re.search(r"^\s+radio_type:\s*([A-Za-z0-9]+)", text, re.M)
        variant = re.search(r"^\s+variant:\s*(\S+)", text, re.M)
        board = re.search(r"^\s+board:\s*(\S+)", text, re.M)
        rel = path.relative_to(ROOT).as_posix()
        out.append({
            "id": path.stem.removesuffix("_clean").lower(),
            "path": rel,
            "radio_type": radio.group(1).upper() if radio else None,
            "board": board.group(1) if board else None,
            "variant": variant.group(1) if variant else None,
            "yaml": text,
        })
    return out


def build() -> str:
    manifest = {
        "format": MANIFEST_FORMAT,
        "component": "wmbus_radio",
        "source": "github://Kustonium/esphome-wmbus-bridge-rawonly",
        "generated_by": "tests/ci/export_manifest.py",
        "options": schema_options(),
        "presets": presets(),
    }
    return json.dumps(manifest, indent=2, ensure_ascii=False, sort_keys=False) + "\n"


def main(argv: list[str]) -> int:
    text = build()
    if "--check" in argv:
        current = OUTPUT.read_text(encoding="utf-8") if OUTPUT.exists() else ""
        if current != text:
            print(f"FAIL: {OUTPUT.relative_to(ROOT).as_posix()} is out of date - "
                  "run: python3 tests/ci/export_manifest.py", file=sys.stderr)
            return 1
        print("manifest up to date")
        return 0
    OUTPUT.write_text(text, encoding="utf-8", newline="\n")
    data = json.loads(text)
    print(f"wrote {OUTPUT.relative_to(ROOT).as_posix()}: "
          f"{len(data['options'])} options, {len(data['presets'])} presets")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
