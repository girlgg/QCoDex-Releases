"""Check external product language packs and their references."""
import argparse
import json
from pathlib import Path
import re
import tomllib


def placeholders(text):
    return set(re.findall(r"%(?:L?[1-9][0-9]*|L?n)", text))


def unique_entries(pairs):
    entries = {}
    for key, value in pairs:
        if key in entries:
            raise ValueError(f"Duplicate key: {key}")
        entries[key] = value
    return entries


def read_json(path):
    try:
        return json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=unique_entries)
    except ValueError as error:
        raise ValueError(f"{path}: {error}") from error


def read_pack(directory):
    messages = {}
    for path in sorted(directory.glob("*.json")):
        if path.name == "language.json":
            continue
        for key, text in read_json(path).items():
            if key in messages:
                raise ValueError(f"{path}: duplicate message ID {key}")
            if not isinstance(text, str):
                raise ValueError(f"{path}: message must be a string: {key}")
            if any(int(n) > 16 for n in re.findall(r"%L?([1-9][0-9]*)", text)):
                raise ValueError(f"{path}: more than 16 message arguments: {key}")
            messages[key] = text
    return messages


def main():
    parser = argparse.ArgumentParser(__doc__)
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    directory = args.root / "app/resources/i18n/languages"
    english = read_pack(directory / "en-US")
    for manifest in sorted(directory.glob("*/language.json")):
        metadata = read_json(manifest)
        if not metadata["id"] or not metadata["name"] or not metadata["windowsLocales"]:
            raise ValueError(f"Incomplete language metadata: {manifest}")
        for key, text in read_pack(manifest.parent).items():
            base = key.removesuffix(".other")
            if key not in english and base not in english:
                raise ValueError(f"{manifest.parent.name}: no English ID: {key}")
            expected = placeholders(english[key] if key in english else english[base])
            if placeholders(text) != expected:
                raise ValueError(f"{manifest.parent.name}: placeholder mismatch: {key}")

    if not args.check:
        return
    used = set()
    calls = re.compile(r'(?:localization::(?:message|translate))\s*\(\s*"([^"\n]+)"')
    for directory in ("app", "libraries", "modules"):
        for path in (args.root / directory).rglob("*"):
            if path.suffix in (".cpp", ".hpp") and "thirdparty" not in path.parts:
                used.update(calls.findall(path.read_text(encoding="utf-8-sig")))
    def references(value):
        if isinstance(value, dict):
            if "text_id" in value:
                key = value["text_id"]
                used.add(key)
                if key not in english:
                    raise ValueError(f"Unknown declaration ID: {key}")
                if placeholders(english[key]) != {f"%{i+1}" for i in range(len(value.get("args", [])))}:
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
    if any(not english[key] for key in used):
        raise ValueError("Empty UI text must be a literal, not a translation ID")
    print(f"Validated {len(used)} literal IDs")


if __name__ == "__main__":
    main()
