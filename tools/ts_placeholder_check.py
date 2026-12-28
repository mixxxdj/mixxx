#!/usr/bin/env python3
# -*- coding: utf-8 -*-

import argparse
from collections import Counter
from contextlib import redirect_stderr
import io
import os
from pathlib import Path
import re
import subprocess
import sys

from lxml import etree

import githelper

TRANSLATION_FILE = re.compile(r"res/translations/mixxx_[\w-]+\.ts")
PLACEHOLDER = re.compile(r"%L?(?:[0-9]{1,2}|n)")
PERCENT_NUMBER = r"[0-9]+(?:[.,][0-9]+)?"
LITERAL_PERCENT = re.compile(rf"({PERCENT_NUMBER})\s*%")
PREFIX_PERCENT = re.compile(rf"%({PERCENT_NUMBER})")
URL = re.compile(r"https?://[^\s<>\"']+", re.IGNORECASE)
URL_ESCAPE = re.compile(r"%[0-9A-Fa-f]{2}")
INACTIVE = {"unfinished", "obsolete", "vanished"}

# Qt's numerus rules distinguish exact counts from modulo/range-based forms.
# See Qt qttools/src/linguist/shared/numerus.cpp (getCountNeed).
# This is an exemption for exact-count forms, not a list of files to check.
# The following languages in Mixxx have a form used only for n == 1.
# Portuguese without a territory uses the same 0/1 form as pt_BR.
# Latvian's final form is used only for zero.
IMPLICIT_SINGULAR_LANGUAGES = set(
    "bg ca cs da de el en eo es et eu fi gl he hi it lb ml mn mr nb nl "
    "nn oc pl pt ro si sk sn sq sv ta te uz".split()
)


def count_can_be_implicit(language, form):
    language = language.replace("-", "_").lower()
    if language in {"pt", "pt_br"}:
        return False
    language = language.split("_")[0]
    if language in IMPLICIT_SINGULAR_LANGUAGES:
        return form == 0
    if language in {"ga", "mi"}:
        return form in (0, 1)
    if language == "ar":
        return form in (0, 1, 2)
    if language == "lv":
        return form == 2
    return False


def placeholders(text):
    return Counter(PLACEHOLDER.findall(text))


def without_url_escapes(text):
    return URL.sub(lambda url: URL_ESCAPE.sub(" ", url[0]), text)


def remove_literal_percentages(source, translation, expected, actual):
    # A prefix percentage can be indistinguishable from an argument marker.
    # Only exempt the same complete number of a literal source percentage,
    # and never consume a marker expected by the source.
    literals = Counter(
        number.replace(",", ".")
        for number in LITERAL_PERCENT.findall(PLACEHOLDER.sub(" ", source))
    )
    prefixes = Counter(
        number.replace(",", ".")
        for number in PREFIX_PERCENT.findall(translation)
    )
    for number, count in prefixes.items():
        marker = "%" + number.split(".")[0][:2]
        actual[marker] -= min(
            count, literals[number], max(0, actual[marker] - expected[marker])
        )


def malformed_marker(text, marker):
    suffix = marker[1:]
    spaced = r"%\s+" + suffix
    if suffix.startswith("L"):
        spaced = rf"%\s+L\s*{suffix[1:]}|%L\s+{suffix[1:]}"
    # Only suggest these spellings when an expected marker is missing.
    # Digits followed by % can also be ordinary percentages.
    end = r"(?!\w)" if suffix.endswith("n") else r"(?![0-9])"
    for candidate in re.finditer(rf"(?:{spaced}){end}", text):
        if not re.search(r"[0-9]\s*$", text[: candidate.start()]):
            return candidate
    if suffix.endswith("n"):
        return re.search(rf"(?<![\w%]){suffix}%", text)
    return re.search(rf"(?<![%0-9]){suffix}%", text)


def mismatch(source, translation, implicit_count=False):
    # Treat encoded octets in static URLs as literal text. When the source
    # has unambiguous argument markers, retain the stricter interpretation:
    # QString::arg can also interpret a numeric URL escape as a marker.
    static_source = without_url_escapes(source)
    if not placeholders(static_source):
        source = static_source
        translation = without_url_escapes(translation)
    expected = placeholders(source)
    actual = placeholders(translation)
    remove_literal_percentages(source, translation, expected, actual)
    if (
        implicit_count
        and not (actual["%n"] or actual["%Ln"])
        and not any(
            malformed_marker(translation, marker) for marker in ("%n", "%Ln")
        )
    ):
        for marker in ("%n", "%Ln"):
            expected.pop(marker, None)
    missing = expected - actual
    extra = actual - expected
    if not (missing or extra):
        return ""
    parts = []
    for label, counts in (("missing", missing), ("extra", extra)):
        if counts:
            parts.append(
                f"{label}: "
                + ", ".join(f"{m} (x{n})" for m, n in sorted(counts.items()))
            )
    for marker in sorted(missing):
        candidate = malformed_marker(translation, marker)
        if candidate:
            parts.append(f"possible malformed placeholder: {candidate[0]!r}")
    return "; ".join(parts)


def xml_text(element):
    if element is None:
        return ""
    # Qt TSReader::readContents expands <byte value="..."/> using a
    # decimal or x-prefixed hexadecimal value, ignoring a zero input
    # before converting to a 16-bit QChar.
    parts = [element.text or ""]
    for child in element:
        if child.tag == "byte":
            value = child.get("value", "")
            try:
                code = (
                    int(value[1:], 16) if value.startswith("x") else int(value)
                )
            except ValueError:
                code = 0
            if 0 < code <= 0xFFFFFFFF:
                parts.append(chr(code & 0xFFFF))
        elif isinstance(child.tag, str):
            parts.append(xml_text(child))
        parts.append(child.tail or "")
    return "".join(parts)


def parse_forms(data):
    root = etree.fromstring(data, etree.XMLParser(resolve_entities=False))
    language = root.get("language", "")
    forms = []
    for context in root.findall("context"):
        name = xml_text(context.find("name"))
        for message in context.findall("message"):
            translation = message.find("translation")
            if translation is None or translation.get("type") in INACTIVE:
                continue
            source = xml_text(message.find("source"))
            comment = xml_text(message.find("comment"))
            plural = message.get("numerus") == "yes"
            key = (name, source, comment, message.get("id"), plural)
            elements = (
                translation.findall("numerusform") if plural else [translation]
            )
            if not elements:
                forms.append(
                    (
                        key + (None, 0),
                        xml_text(translation),
                        translation.sourceline,
                        False,
                    )
                )
            for i, element in enumerate(elements):
                variants = element.findall("lengthvariant") or [element]
                for j, variant in enumerate(variants):
                    forms.append(
                        (
                            key + (i, j),
                            xml_text(variant),
                            variant.sourceline,
                            len(variants) > 1,
                        )
                    )
    return language, forms


def check_translations(filename, current, previous=None):
    language, forms = parse_forms(current)
    old_language, old_forms = parse_forms(previous) if previous else ("", [])
    # Consume matching old entries as a multiset, so duplicate message
    # identities cannot hide a newly added or modified translation.
    unchanged = Counter(
        (key, text)
        for key, text, _, _ in old_forms
        if old_language == language
    )
    found = False
    for key, translation, line, has_variants in forms:
        name, source, _, _, plural, form, variant = key
        if unchanged[key, translation]:
            unchanged[key, translation] -= 1
            continue
        if form is None:
            error = "missing <numerusform> in finished plural translation"
        else:
            error = mismatch(
                source,
                translation,
                implicit_count=plural
                and count_can_be_implicit(language, form),
            )
        if error:
            detail = (
                f", plural form {form + 1}"
                if plural and form is not None
                else ""
            )
            if has_variants:
                detail += f", length variant {variant + 1}"
            print(
                f"{filename}:{line}: {name}{detail}: {error}\n"
                f"  Source: {source!r}\n"
                f"  Translation: {translation!r}",
                file=sys.stderr,
            )
            found = True
    return found


def git(root, *args):
    return subprocess.check_output(["git", *args], cwd=root)


def resolve_commit(root, ref):
    return (
        git(
            root,
            "rev-parse",
            "--verify",
            "--end-of-options",
            f"{ref}^{{commit}}",
        )
        .decode()
        .strip()
    )


def changed_files(root, base, to_ref):
    # Compare the actual XML form values in the two snapshots rather than
    # their opening-tag lines: this also catches deletion-only and multiline
    # edits without reporting untouched plural forms or location-only changes.
    changes = (
        git(
            root,
            "diff",
            "--name-status",
            "-z",
            "--diff-filter=AMR",
            "--find-renames",
            base,
            *([to_ref] if to_ref else []),
            "--",
            "res/translations",
        )
        .decode("utf-8")
        .split("\0")
    )
    items = iter(changes[:-1])
    for status in items:
        old = path = next(items)
        if status.startswith("R"):
            path = next(items)
        yield path, None if status == "A" else old


def self_test():
    good = b"""<TS version="2.1" language="sl">
<context><name>Test</name>
<message><source>%1 %2 %1</source><translation>%2 %1 %1</translation></message>
<message numerus="yes"><source>%n track(s)</source><translation>
<numerusform>%n skladba</numerusform>
<numerusform>%n skladbi</numerusform>
<numerusform>%n skladbe</numerusform>
<numerusform>%n skladb</numerusform>
</translation></message></context></TS>"""
    bad = good.replace(b"%2 %1 %1", b"%2 %1").replace(
        b"%n skladbi", b"%1 skladbi"
    )
    missing_count = good.replace(b"%n skladbi", b"skladbi")
    singular = b"""<TS version="2.1" language="en_GB">
<context><name>Test</name>
<message numerus="yes"><source>%n item(s)</source><translation>
<numerusform>One item</numerusform><numerusform>%n items</numerusform>
</translation></message></context></TS>"""

    cases = (
        ("valid reordered and plural placeholders", good, None, ()),
        (
            "invalid repeat and dual form",
            bad,
            good,
            ("missing: %1 (x1)", "plural form 2: missing: %n (x1); extra: %1"),
        ),
        (
            "missing dual count",
            missing_count,
            good,
            ("plural form 2: missing: %n (x1)",),
        ),
        ("unchanged historical violations", bad, bad, ()),
        ("corrected translations", good, bad, ()),
        ("implicit exact singular", singular, None, ()),
    )
    for name, current, previous, expected in cases:
        output = io.StringIO()
        with redirect_stderr(output):
            failed = check_translations("self-test.ts", current, previous)
        diagnostic = output.getvalue()
        if failed != bool(expected) or any(
            item not in diagnostic for item in expected
        ):
            print(f"Self-test failed: {name}\n{diagnostic}", file=sys.stderr)
            return 1
    print(f"Self-test passed ({len(cases)} cases)")
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="Check changed Qt placeholders"
    )
    parser.add_argument("--from-ref", help="use changes since commit")
    parser.add_argument("--to-ref", help="use changes until commit")
    parser.add_argument(
        "--all", action="store_true", help="audit all finished translations"
    )
    parser.add_argument(
        "--self-test", action="store_true", help="run representative checks"
    )
    parser.add_argument("files", nargs="*", help="only check these files")
    args = parser.parse_args(argv)
    if args.self_test:
        return self_test()
    from_ref, to_ref = githelper.get_changed_refs(args.from_ref, args.to_ref)
    try:
        root = Path(githelper.get_toplevel_path())
    except (OSError, subprocess.CalledProcessError) as e:
        print(f"Git repository lookup failed: {e}", file=sys.stderr)
        return 1
    files = {
        os.path.relpath(Path(f).resolve(), root).replace(os.sep, "/")
        for f in args.files
    }
    if args.all:
        if from_ref or to_ref:
            parser.error("--all cannot be combined with Git references")
        changes = (
            (path.relative_to(root).as_posix(), None)
            for path in sorted((root / "res/translations").glob("mixxx_*.ts"))
        )
    else:
        base = from_ref or "HEAD"
        try:
            base = resolve_commit(root, base)
            if to_ref:
                to_ref = resolve_commit(root, to_ref)
                base = git(root, "merge-base", base, to_ref).decode().strip()
            changes = list(changed_files(root, base, to_ref))
        except (OSError, subprocess.CalledProcessError) as e:
            print(f"Git translation comparison failed: {e}", file=sys.stderr)
            return 1

    result = 0
    for path, old_path in changes:
        if not TRANSLATION_FILE.fullmatch(path) or (
            files and path not in files
        ):
            continue
        try:
            current = (
                git(root, "show", f"{to_ref}:{path}")
                if to_ref
                else (root / path).read_bytes()
            )
            previous = (
                git(root, "show", f"{base}:{old_path}") if old_path else None
            )
            if check_translations(path, current, previous):
                result = 1
        except (
            OSError,
            etree.XMLSyntaxError,
            subprocess.CalledProcessError,
        ) as e:
            print(f"{path}: {e}", file=sys.stderr)
            result = 1
    return result


if __name__ == "__main__":
    sys.exit(main())
