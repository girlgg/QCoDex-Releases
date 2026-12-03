"""Collect pure C++/program specification message IDs for lupdate; validate TS identity and arguments.

This adapter never compiles QM files or selects plural forms: Qt Linguist owns both.
"""
import argparse
import json
from pathlib import Path
import re
import tomllib
import xml.etree.ElementTree as ET


def placeholders(text):
    return set(re.findall(r"%(?:L?[1-9][0-9]*|L?n)", text))


def read(path):
    messages = {}
    for message in ET.parse(path).findall(".//message"):
        key = message.attrib["id"]
        if key in messages:
            raise ValueError(f"Duplicate ID: {path}: {key}")
        messages[key] = message
    return messages


def main():
    parser = argparse.ArgumentParser(__doc__)
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--collect", type=Path)
    args = parser.parse_args()
    paths = sorted((args.root / "app/resources/i18n").glob("*.ts"))
    english = read(args.root / "app/resources/i18n/qcodex_en.ts")
    for path in paths:
        for key, message in read(path).items():
            translation = message.find("translation")
            if translation is not None and translation.attrib.get("type") in ("vanished", "obsolete"):
                continue
            if key not in english:
                raise ValueError(f"No English ID: {key}")
            expected = placeholders(english[key].findtext("source", ""))
            if any(int(n) > 16 for n in re.findall(r"%L?([1-9][0-9]*)", english[key].findtext("source", ""))):
                raise ValueError(f"More than 16 message arguments: {key}")
            translation = message.find("translation")
            if translation is None or translation.attrib.get("type") == "unfinished":
                if path.name == "qcodex_en.ts":
                    raise ValueError(f"Unfinished English ID: {key}")
                continue
            forms = translation.findall("numerusform") or [translation]
            for form in forms:
                if placeholders(form.text or "") != expected:
                    raise ValueError(f"Placeholder mismatch: {path.name}/{key}")
            if message.attrib.get("numerus") != english[key].attrib.get("numerus"):
                raise ValueError(f"Numerus mismatch: {path.name}/{key}")
    if not args.collect:
        return
    used = set()
    calls = re.compile(r'(?:qsTrId|ui_message|localization::(?:message|translate)|L10n\.format)\s*\(\s*"([^"\n]+)"')
    for directory in ("app", "libraries", "modules"):
        for path in (args.root / directory).rglob("*"):
            if path.suffix in (".cpp", ".hpp", ".qml") and "thirdparty" not in path.parts:
                used.update(calls.findall(path.read_text(encoding="utf-8-sig")))
    def references(value):
        if isinstance(value, dict):
            if "text_id" in value:
                key = value["text_id"]
                used.add(key)
                if key not in english:
                    raise ValueError(f"Unknown declaration ID: {key}")
                if placeholders(english[key].findtext("source", "")) != {f"%{i+1}" for i in range(len(value.get("args", [])))}:
                    raise ValueError(f"Declaration arguments mismatch: {key}")
            else:
                for child in value.values():
                    references(child)
        elif isinstance(value, list):
            for child in value:
                references(child)
    for directory in ("modules/material-library/resources", "modules/materials/resources"):
        for path in (args.root / directory).rglob("*"):
            if path.suffix == ".toml":
                references(tomllib.loads(path.read_text(encoding="utf-8")))
            elif path.suffix == ".json":
                references(json.loads(path.read_text(encoding="utf-8")))
    unknown = used - english.keys()
    if unknown:
        raise ValueError(f"Unknown message IDs: {sorted(unknown)}")
    if any(not english[key].findtext("source", "") for key in used):
        raise ValueError("Empty UI text must be a literal, not a translation ID")
    # Retain unused but valid product IDs during lupdate; TS remains the only text source.
    lines = []
    for key, message in english.items():
        if not message.findtext("source", ""):
            continue
        source = json.dumps(message.findtext("source", ""), ensure_ascii=False)
        macro = "QT_TRID_N_NOOP" if message.attrib.get("numerus") == "yes" else "QT_TRID_NOOP"
        lines.extend([f"//% {source}", f"{macro}({json.dumps(key)});"])
    args.collect.parent.mkdir(parents=True, exist_ok=True)
    args.collect.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"Validated {len(used)} literal IDs; collected {len(lines) // 2} active TS entries for lupdate")


if __name__ == "__main__":
    main()
