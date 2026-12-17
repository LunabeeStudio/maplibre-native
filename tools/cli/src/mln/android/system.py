import os
import subprocess
from pathlib import Path

from devkit import proc
from devkit.errors import DevError
from devkit.output import OnLine

from mln.android import core
from mln.paths import ANDROID_DIR


def m2_repository() -> Path:
    return Path.home() / ".m2" / "repository"


def next_version() -> str:
    """The version a local publish of this checkout gets now (`-dirty` with uncommitted changes)."""
    result = subprocess.run(
        core.version_command(), cwd=ANDROID_DIR, capture_output=True, text=True, check=False
    )
    if result.returncode != 0:
        detail = (result.stderr.strip().splitlines() or [f"exit {result.returncode}"])[-1]
        raise DevError(f"{core.PUBLISH_SCRIPT}: {detail}")
    return result.stdout.strip()


def in_maven_local(flavor: str, version: str) -> bool:
    return core.maven_local_dir(m2_repository(), flavor, version).is_dir()


def aar(flavor: str, release: bool) -> Path:
    return core.aar_path(ANDROID_DIR, flavor, release)


def build(flavor: str, release: bool, abis: str | None, on_line: OnLine) -> Path:
    core.check_flavor(flavor)
    kind = core.build_type(release)
    on_line(f"building {core.artifact(flavor)} {kind} (ABIs: {core.gradle_abis(abis)})")
    code = proc.stream(
        core.build_command(flavor, release, abis),
        cwd=ANDROID_DIR,
        env=dict(os.environ),
        on_line=on_line,
    )
    if code != 0:
        raise DevError(f"gradle exited {code}")
    path = aar(flavor, release)
    if not path.is_file():
        raise DevError(f"gradle succeeded but {path} is missing")
    return path


def publish(target: str, flavor: str, abis: str | None, on_line: OnLine) -> str:
    """Runs the publish script, the one source of truth for versions and credentials."""
    core.check_target(target)
    core.check_flavor(flavor)
    seen: list[str] = []

    def relay(line: str) -> None:
        seen.append(line)
        on_line(line)

    code = proc.stream(
        core.publish_command(target, flavor, abis),
        cwd=ANDROID_DIR,
        env=dict(os.environ),
        on_line=relay,
    )
    if code != 0:
        raise DevError(f"publish to {target} failed (exit {code})")
    version = core.published_version(seen)
    if version is None:
        raise DevError("publish finished without printing a version")
    return version
