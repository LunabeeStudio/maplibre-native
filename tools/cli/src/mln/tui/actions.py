"""The dashboard: a row per Android flavor, per Vulkan driver, and Metal."""

import contextlib
from functools import partial

from devkit import logs
from devkit.cli import DevCli
from devkit.errors import DevError
from devkit.output import OnLine
from devkit.tui.app import Dashboard
from devkit.tui.confirm import Confirm
from devkit.tui.model import Target

from mln.android import core as android_core
from mln.android import system as android
from mln.doctor import commands as doctor
from mln.macos import core as macos_core
from mln.macos import system as macos
from mln.tui import model
from mln.tui.model import ANDROID, MACOS


def register(dev: DevCli) -> None:
    dev.add_targets(_targets)
    for backend in macos_core.BACKENDS:
        dev.add_tab(backend, backend, partial(logs.log_path, backend))
    dev.add_action(key="r", label="Run", kinds=[MACOS], run=_run, then_tab=_backend)
    dev.add_action(key="B", label="Build", kinds=[ANDROID, MACOS], run=_build)
    dev.add_action(key="s", label="Stop", kinds=[MACOS], run=_stop)
    dev.add_action(
        key="l",
        label="Logs",
        kinds=[MACOS],
        open=lambda dashboard, target: dashboard.show_tab(_backend(target)),
        while_busy=True,
    )
    dev.add_action(key="u", label="Publish local", kinds=[ANDROID], run=_publish_local)
    dev.add_action(key="P", label="Publish Artifactory", kinds=[ANDROID], open=_publish_artifactory)
    dev.add_action(key="D", label="Doctor", run=lambda on_line: doctor.run(False, on_line))


def _targets() -> list[Target]:
    version = None
    with contextlib.suppress(DevError):
        version = android.next_version()
    flavors = [
        model.AndroidState(
            flavor,
            android.aar(flavor, False).is_file(),
            version is not None and android.in_maven_local(flavor, version),
        )
        for flavor in android_core.FLAVORS
    ]
    backends = []
    for backend in macos_core.BACKENDS:
        pid, label = macos.running(backend) or (None, None)
        backends.append(model.MacosState(backend, macos.binary(backend).is_file(), pid, label))
    return [*model.android_targets(flavors, version), *model.macos_targets(backends)]


def _backend(target: Target) -> str:
    return macos_core.split_label(target.key)[0]


def _run(target: Target, on_line: OnLine) -> None:
    backend, driver = macos_core.split_label(target.key)
    macos.start(backend, driver, None, True, on_line)


def _build(target: Target, on_line: OnLine) -> None:
    if target.kind == ANDROID:
        on_line(f"aar → {android.build(target.key, False, None, on_line)}")
    else:
        on_line(f"binary → {macos.build(_backend(target), on_line)}")


def _stop(target: Target, on_line: OnLine) -> None:
    macos.stop(_backend(target), on_line)


def _publish_local(target: Target, on_line: OnLine) -> None:
    on_line(f"pin → {android.publish('local', target.key, None, on_line)}")


def _publish_artifactory(dashboard: Dashboard, target: Target) -> None:
    """The version comes first: the question names exactly what goes out."""
    lanes = frozenset({target.row_key})

    def check(_: OnLine) -> str:
        version = android.next_version()
        android_core.check_publishable("artifactory", version)
        return version

    def publish(on_line: OnLine) -> None:
        on_line(f"pin → {android.publish('artifactory', target.key, None, on_line)}")

    def ask(version: str) -> None:
        def answered(confirmed: bool | None) -> None:
            if confirmed:
                dashboard.start(f"publish {target.key} {version}", publish, lanes=lanes)

        dashboard.push_screen(Confirm(model.publish_question(target.key, version)), answered)

    dashboard.start("read the version", check, lanes=lanes, then=ask)
