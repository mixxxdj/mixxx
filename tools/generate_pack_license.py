#!/usr/bin/env python3
"""Generate PACK_LICENSE and licenses/ artifacts for Mixxx packages.

This script is called by CMake. The output goes to the build directory
<output-dir> and is picked up by the install() statement. Calling in
manually is not intended.

It reads the static header stub from <source-dir>/packaging/PACK_LICENSE,
copies <source-dir>/packaging/licenses/GPL-3,
<source-dir>/packaging/debian/copyright, <source-dir>/LICENSE, and
available vcpkg port copyright files into <output-dir>/licenses/,
and writes third-party attributions to <output-dir>/PACK_LICENSE.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
from pathlib import Path
from typing import Any

PACK_LICENSE_FILENAME = "PACK_LICENSE"
LICENSES_SUBDIR = "licenses"
HEAD_TEMPLATE_REL = Path("packaging/PACK_LICENSE")
GPL3_SOURCE_REL = Path("packaging/licenses/GPL-3.txt")
DEBIAN_COPYRIGHT_REL = Path("packaging/debian/copyright")
ROOT_LICENSE_REL = Path("LICENSE")
DEBIAN_COPYRIGHT_DEST = "debian_copyright"
GPL3_DEST = "GPL-3"
ROOT_LICENSE_DEST = "LICENSE"

# Direct DEP-5 license short-name mapping.
DEP5_TO_SPDX: dict[str, str] = {
    "GPL-2+ with App-Store exception": (
        "GPL-2.0-or-later WITH LicenseRef-App-Store-exception"
    ),
    "CC-BY-SA-3.0": "CC-BY-SA-3.0",
    "Apple-CoreAudio-Utility-Classes": (
        "LicenseRef-Apple-CoreAudio-Utility-Classes"
    ),
    "LGPL-2.1+": "LGPL-2.1-or-later",
    "Expat": "MIT",
    "LGPL-2+": "LGPL-2.0-or-later",
    "Sam-Rushing": "LicenseRef-Sam-Rushing",
    "X11": "X11",
    "GPL-2+": "GPL-2.0-or-later",
    "BSD-3-Clause": "BSD-3-Clause",
    "EPL-2.0 or MPL-2.0 or LGPL-3": "EPL-2.0 OR MPL-2.0 OR LGPL-3.0-only",
    "GPL-3+": "GPL-3.0-or-later",
    "GPL-3": "GPL-3.0-only",
}

# Optional explicit overrides keyed by lowercase component or port name.
MANUAL_LICENSE_OVERRIDES: dict[str, str] = {}


def is_noassertion(value: str | None) -> bool:
    return not value or value.strip().upper() == "NOASSERTION"


def resolve_license(
    name: str, raw_license: str | None, copied_copyright_rel: str | None
) -> str:
    """Resolve a human-friendly license string."""
    override = MANUAL_LICENSE_OVERRIDES.get(name.lower())
    if override:
        return override
    if not is_noassertion(raw_license):
        return str(raw_license).strip()
    if copied_copyright_rel:
        return f"See {copied_copyright_rel}"
    return "Unspecified in package metadata (see upstream source)"


def map_dep5_license(dep5_value: str | None) -> str:
    if is_noassertion(dep5_value):
        return "NOASSERTION"
    cleaned = str(dep5_value).strip()
    return DEP5_TO_SPDX.get(cleaned, cleaned)


def read_text_safe(path: Path) -> str:
    return path.read_text(encoding="utf-8", errors="replace")


def load_head_template(source_dir: Path) -> str:
    head_path = source_dir / HEAD_TEMPLATE_REL
    if head_path.is_file():
        return read_text_safe(head_path).rstrip()
    return "PACK_LICENSE not found"


def parse_vendored_components(
    copyright_path: Path, source_dir: Path
) -> list[dict[str, Any]]:
    """Parse vendored lib/* entries from packaging/debian/copyright."""
    if not copyright_path.is_file():
        return []

    paragraphs = re.split(r"\n\s*\n", read_text_safe(copyright_path).strip())
    entries: list[dict[str, Any]] = []

    for para in paragraphs:
        files_match = re.search(r"^Files:\s*(.+)$", para, flags=re.MULTILINE)
        if not files_match:
            continue
        files_spec = files_match.group(1).strip()
        if files_spec == "*" or not files_spec.startswith("lib/"):
            continue

        parts = Path(files_spec).parts
        comp_name = parts[1] if len(parts) >= 2 else files_spec
        comp_path = f"lib/{comp_name}"
        if not (source_dir / comp_path).exists():
            continue

        lic_match = re.search(r"^License:\s*(.+)$", para, flags=re.MULTILINE)
        dep5_lic = lic_match.group(1).strip() if lic_match else "NOASSERTION"
        mapped_lic = map_dep5_license(dep5_lic)

        cp_match = re.search(
            r"^Copyright:\s*(.+?)(?=^[A-Za-z-]+:|\Z)",
            para,
            flags=re.MULTILINE | re.DOTALL,
        )
        copyright_lines: list[str] = []
        if cp_match:
            for line in cp_match.group(1).splitlines():
                stripped = line.strip()
                if stripped and not is_noassertion(stripped):
                    copyright_lines.append(stripped)

        entries.append(
            {
                "name": comp_name,
                "path": comp_path,
                "license": mapped_lic,
                "copyright_lines": copyright_lines,
            }
        )

    entries.sort(key=lambda item: item["name"].lower())
    return entries


def find_port_copyright(
    vcpkg_installed_dir: Path, port_name: str
) -> Path | None:
    cand = vcpkg_installed_dir / "share" / port_name / "copyright"
    return cand if cand.is_file() else None


def collect_vcpkg_packages(vcpkg_installed_dir: Path) -> list[dict[str, Any]]:
    """Read vcpkg package records from vcpkg.spdx.json files."""
    if not vcpkg_installed_dir.exists():
        return []

    packages: list[dict[str, Any]] = []
    seen: set[tuple[str, str]] = set()

    for spdx_file in sorted(vcpkg_installed_dir.rglob("vcpkg.spdx.json")):
        try:
            data = json.loads(read_text_safe(spdx_file))
        except json.JSONDecodeError:
            continue

        raw_pkgs = data.get("packages", [])
        if not raw_pkgs:
            continue

        port_pkg = next(
            (p for p in raw_pkgs if p.get("SPDXID") == "SPDXRef-port"),
            raw_pkgs[0],
        )
        raw_name = port_pkg.get("name") or ""
        name = raw_name.split(":", 1)[0].strip()
        if not name:
            continue

        version = (port_pkg.get("versionInfo") or "").strip()
        key = (name, version)
        if key in seen:
            continue
        seen.add(key)

        lic = (
            port_pkg.get("licenseConcluded")
            or port_pkg.get("licenseDeclared")
            or "NOASSERTION"
        )
        cp_raw = port_pkg.get("copyrightText") or ""
        copyright_lines = (
            []
            if is_noassertion(cp_raw)
            else [
                line.strip()
                for line in str(cp_raw).splitlines()
                if line.strip()
            ]
        )

        packages.append(
            {
                "name": name,
                "version": version,
                "license": lic,
                "copyright_lines": copyright_lines,
            }
        )

    packages.sort(key=lambda item: (item["name"].lower(), item["version"]))
    return packages


def copy_licenses_folder_files(
    source_dir: Path,
    vcpkg_installed_dir: Path | None,
    vcpkg_pkgs: list[dict[str, Any]],
    out_dir: Path,
) -> dict[str, str]:
    """Copy GPL-3, debian_copyright, LICENSE, and port copyrights."""
    licenses_dir = out_dir / LICENSES_SUBDIR
    licenses_dir.mkdir(parents=True, exist_ok=True)

    copied: dict[str, str] = {}

    gpl3_src = source_dir / GPL3_SOURCE_REL
    if gpl3_src.is_file():
        shutil.copy2(gpl3_src, licenses_dir / GPL3_DEST)
        copied["__gpl3__"] = f"{LICENSES_SUBDIR}/{GPL3_DEST}"

    deb_cp_src = source_dir / DEBIAN_COPYRIGHT_REL
    if deb_cp_src.is_file():
        shutil.copy2(deb_cp_src, licenses_dir / DEBIAN_COPYRIGHT_DEST)
        copied["__debian_copyright__"] = (
            f"{LICENSES_SUBDIR}/{DEBIAN_COPYRIGHT_DEST}"
        )

    root_lic_src = source_dir / ROOT_LICENSE_REL
    if root_lic_src.is_file():
        shutil.copy2(root_lic_src, licenses_dir / ROOT_LICENSE_DEST)
        copied["__root_license__"] = f"{LICENSES_SUBDIR}/{ROOT_LICENSE_DEST}"

    if vcpkg_installed_dir is not None and vcpkg_pkgs:
        for pkg in vcpkg_pkgs:
            port_name = pkg["name"]
            if port_name in copied:
                continue
            src_cp = find_port_copyright(vcpkg_installed_dir, port_name)
            if src_cp is not None:
                dest_name = f"{port_name}_copyright"
                shutil.copy2(src_cp, licenses_dir / dest_name)
                copied[port_name] = f"{LICENSES_SUBDIR}/{dest_name}"

    return copied


def append_copyright_lines(
    lines: list[str], copyright_lines: list[str]
) -> None:
    if not copyright_lines:
        return
    if len(copyright_lines) == 1:
        lines.append(f"Copyright : {copyright_lines[0]}")
    else:
        lines.append("Copyright :")
        for cp in copyright_lines:
            lines.append(f"  - {cp}")


def build_pack_license(
    head_text: str,
    vendored: list[dict[str, Any]],
    vcpkg_pkgs: list[dict[str, Any]],
    copied_files: dict[str, str],
    include_vcpkg: bool,
    include_flatpak: bool,
) -> str:
    lines: list[str] = [
        head_text,
        "",
        "THIRD-PARTY COMPONENTS",
        "=" * 45,
        "",
        "1. VENDORED SOURCE COMPONENTS (lib/)",
        "-" * 40,
    ]

    if not vendored:
        lines.append("No vendored components found.")
    else:
        for item in vendored:
            lic_str = resolve_license(
                item["name"], item["license"], copied_copyright_rel=None
            )
            lines.extend(
                [
                    f"Component : {item['name']} ({item['path']})",
                    f"License   : {lic_str}",
                ]
            )
            append_copyright_lines(lines, item["copyright_lines"])
            lines.append("")

    if include_vcpkg:
        lines.extend(
            [
                "2. VCPKG DEPENDENCIES",
                "-" * 40,
            ]
        )
        if not vcpkg_pkgs:
            lines.append("No vcpkg packages discovered.")
        else:
            for pkg in vcpkg_pkgs:
                ver_str = f" {pkg['version']}" if pkg["version"] else ""
                copied_rel = copied_files.get(pkg["name"])
                lic_str = resolve_license(
                    pkg["name"], pkg["license"], copied_rel
                )
                lines.extend(
                    [
                        f"Package   : {pkg['name']}{ver_str}",
                        f"License   : {lic_str}",
                    ]
                )
                append_copyright_lines(lines, pkg["copyright_lines"])
                lines.append("")

    if include_flatpak:
        lines.extend(
            [
                "2. FLATPAK DEPENDENCIES",
                "-" * 40,
                "Third-party dependencies built as part of the Flatpak "
                "package install their license files into the runtime bundle "
                "at `/app/share/licenses/`.",
                "",
                "You can open this directory in your desktop file manager by "
                "running:",
                "",
                '  xdg-open "$(flatpak info --show-location '
                'org.mixxx.Mixxx)/files/share/licenses"',
                "",
            ]
        )

    return "\n".join(lines).rstrip() + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Generate PACK_LICENSE and licenses/ artifacts."
    )
    parser.add_argument(
        "--output-dir",
        type=Path,
        default=Path("."),
        help="Directory where PACK_LICENSE and licenses/ are written",
    )
    parser.add_argument(
        "--vcpkg-installed-dir",
        type=Path,
        default=None,
        help="Path to vcpkg installed triplet directory",
    )
    args = parser.parse_args()

    source_dir = Path(__file__).resolve().parent.parent
    copyright_path = source_dir / DEBIAN_COPYRIGHT_REL
    vcpkg_dir = (
        args.vcpkg_installed_dir.resolve()
        if args.vcpkg_installed_dir
        else None
    )

    vendored = parse_vendored_components(copyright_path, source_dir)
    include_vcpkg = vcpkg_dir is not None
    vcpkg_pkgs = collect_vcpkg_packages(vcpkg_dir) if vcpkg_dir else []

    out_dir = args.output_dir.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    copied_files = copy_licenses_folder_files(
        source_dir=source_dir,
        vcpkg_installed_dir=vcpkg_dir,
        vcpkg_pkgs=vcpkg_pkgs,
        out_dir=out_dir,
    )

    head_text = load_head_template(source_dir)
    pack_license_text = build_pack_license(
        head_text=head_text,
        vendored=vendored,
        vcpkg_pkgs=vcpkg_pkgs,
        copied_files=copied_files,
        include_vcpkg=include_vcpkg,
        include_flatpak="FLATPAK_ID" in os.environ,
    )
    (out_dir / PACK_LICENSE_FILENAME).write_text(
        pack_license_text, encoding="utf-8"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
