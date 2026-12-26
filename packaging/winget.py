"""Prepare portable WinGet manifests from the checksum of a stable CINES ZIP."""

import argparse
from pathlib import Path
import re

package = "SanketSudake.CINES"
schema = "1.12.0"
homepage = "https://github.com/sanketsudake/CINES"


def generate(root, version, digest):
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        raise ValueError("Expected a stable release number such as 1.5.2")
    if not re.fullmatch(r"[0-9a-fA-F]{64}", digest):
        raise ValueError("Expected the SHA-256 of the Windows ZIP")
    folder = root / "manifests" / "s" / "SanketSudake" / "CINES" / version
    folder.mkdir(parents=True, exist_ok=True)
    name = f"CINES-{version}-windows-x64"

    def write(suffix, kind, body):
        text = f"""# yaml-language-server: $schema=https://aka.ms/winget-manifest.{kind}.{schema}.schema.json

PackageIdentifier: {package}
PackageVersion: {version}
{body}
ManifestType: {kind}
ManifestVersion: {schema}
"""
        (folder / f"{package}{suffix}.yaml").write_text(text, encoding="utf-8")

    write("", "version", "DefaultLocale: en-US")
    write(".installer", "installer", f"""InstallerType: zip
NestedInstallerType: portable
ArchiveBinariesDependOnPath: true
NestedInstallerFiles:
- RelativeFilePath: {name}\\cines.exe
UpgradeBehavior: uninstallPrevious
Installers:
- Architecture: x64
  InstallerUrl: {homepage}/releases/download/v{version}/{name}.zip
  InstallerSha256: {digest.upper()}""")
    write(".locale.en-US", "defaultLocale", f"""PackageLocale: en-US
Publisher: Sanket Sudake
PublisherUrl: https://github.com/sanketsudake
PublisherSupportUrl: {homepage}/issues
PackageName: CINES
PackageUrl: {homepage}
License: Apache-2.0
LicenseUrl: {homepage}/blob/v{version}/LICENSE
ShortDescription: Play chess offline against a friend or the computer, solve puzzles and review games.
Moniker: cines
Tags:
- board-game
- chess
- offline
- pgn
- puzzles
ReleaseNotesUrl: {homepage}/releases/tag/v{version}""")
    return folder


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("version")
    parser.add_argument("sha256")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    print(generate(args.output, args.version, args.sha256))
