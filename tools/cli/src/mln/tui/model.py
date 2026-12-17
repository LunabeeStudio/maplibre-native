from collections.abc import Sequence
from dataclasses import dataclass

from devkit.tui.model import Target

from mln.android import core as android
from mln.macos import core as macos

ANDROID = "android"
MACOS = "macos"
NOT_BUILT = "not built"
BUILT = "built"


@dataclass(frozen=True)
class AndroidState:
    flavor: str
    aar_built: bool
    in_maven_local: bool


@dataclass(frozen=True)
class MacosState:
    backend: str
    built: bool
    running_pid: int | None
    running_label: str | None


def android_targets(states: Sequence[AndroidState], version: str | None) -> list[Target]:
    """One row per flavor, keyed by it."""
    return [
        _row(
            ANDROID,
            state.flavor,
            f"{BUILT} (debug)" if state.aar_built else NOT_BUILT,
            f"next {version}" if version else "—",
            "in ~/.m2" if state.in_maven_local else "—",
        )
        for state in states
    ]


def macos_targets(states: Sequence[MacosState]) -> list[Target]:
    """One row per Vulkan driver, then Metal, keyed by `macos.core.label`."""
    rows = []
    for state in states:
        backend = macos.backend(state.backend)
        is_vulkan = backend.key == "vulkan"
        for driver in tuple(macos.DRIVER_ICDS) if is_vulkan else (None,):
            label = macos.label(backend, driver)
            if state.running_pid is not None and state.running_label == label:
                status = f"running (pid {state.running_pid})"
            else:
                status = BUILT if state.built else NOT_BUILT
            note = "V adds Sky + Track" if is_vulkan else "—"
            rows.append(_row(MACOS, label, status, f"build-{backend.preset}", note))
    return rows


def _row(kind: str, key: str, status: str, detail: str, note: str) -> Target:
    cells = (f"{kind} · {key}", status, detail, note)
    return Target(kind, key, cells, dim=status == NOT_BUILT)


def publish_question(flavor: str, version: str) -> str:
    return f"Publish {android.artifact(flavor)}:{version} to Artifactory?"
