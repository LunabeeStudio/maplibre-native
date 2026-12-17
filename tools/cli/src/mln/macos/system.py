import os
from collections.abc import Sequence
from pathlib import Path

from devkit import logs, proc
from devkit.childout import system as childout
from devkit.errors import DevError
from devkit.output import OnLine

from mln.macos import core
from mln.paths import REPO_ROOT

SDK_HOME = Path.home() / "VulkanSDK"


def sdk() -> Path | None:
    installed = [p.name for p in SDK_HOME.iterdir()] if SDK_HOME.is_dir() else []
    return core.pick_sdk(os.environ.get("VULKAN_SDK"), SDK_HOME, installed)


def binary(backend_key: str) -> Path:
    return core.binary(REPO_ROOT, core.backend(backend_key))


def _label_path(backend_key: str) -> Path:
    return logs.pid_path(backend_key).with_suffix(".label")


def running(backend_key: str) -> tuple[int, str] | None:
    """The pid and label (`vulkan · kosmickrisp`) of the app `start` left running, if alive."""
    pid = proc.pid_alive(logs.pid_path(backend_key))
    if pid is None:
        return None
    try:
        label = _label_path(backend_key).read_text().strip()
    except OSError:
        label = backend_key
    return pid, label


def build(backend_key: str, on_line: OnLine) -> Path:
    backend = core.backend(backend_key)
    env = dict(os.environ)
    if core.needs_configure(REPO_ROOT, backend):
        on_line(f"configuring {core.build_dir(REPO_ROOT, backend).name}")
        code = proc.stream(core.configure_command(backend), cwd=REPO_ROOT, env=env, on_line=on_line)
        if code != 0:
            raise DevError(f"cmake --preset {backend.preset} exited {code}")
    on_line(f"building {core.GLFW_TARGET} ({backend.key})")
    code = proc.stream(
        core.build_command(REPO_ROOT, backend), cwd=REPO_ROOT, env=env, on_line=on_line
    )
    if code != 0:
        raise DevError(f"cmake --build exited {code}")
    return binary(backend_key)


def _prepare(
    backend_key: str,
    driver: str,
    style: str | None,
    extra: Sequence[str],
    build_first: bool,
    on_line: OnLine,
) -> tuple[list[str], dict[str, str]]:
    backend = core.backend(backend_key)
    core.check_driver(driver)
    env = core.run_env(os.environ, backend, sdk() if backend.key == "vulkan" else None, driver)
    if backend.key == "vulkan" and not Path(env["VK_DRIVER_FILES"]).is_file():
        raise DevError(f"{env['VK_DRIVER_FILES']} is missing: this SDK does not ship {driver}")
    path = build(backend_key, on_line) if build_first else binary(backend_key)
    if not path.is_file():
        raise DevError(f"{path} is missing: build it first (./dev macos build)")
    for note in core.run_notes(backend, driver, env):
        on_line(note)
    return core.run_command(path, style, extra), env


def run_foreground(
    backend_key: str,
    driver: str,
    style: str | None,
    extra: Sequence[str],
    build_first: bool,
    on_line: OnLine,
) -> int:
    """Runs the app until its window closes, its output streamed to `on_line`."""
    command, env = _prepare(backend_key, driver, style, extra, build_first, on_line)
    # What the app prints is the point, not whether it looks like a failure.
    childout.show_raw()
    return proc.stream(command, cwd=REPO_ROOT, env=env, on_line=on_line)


def start(
    backend_key: str, driver: str, style: str | None, build_first: bool, on_line: OnLine
) -> None:
    """Starts the app detached, its output in that backend's log; stops a previous one."""
    command, env = _prepare(backend_key, driver, style, (), build_first, on_line)
    logs.capture(backend_key, command, env)
    label = core.label(core.backend(backend_key), driver)
    _label_path(backend_key).write_text(label)
    on_line(f"started {core.GLFW_TARGET} ({label})")


def stop(backend_key: str, on_line: OnLine) -> None:
    core.backend(backend_key)
    app = running(backend_key)
    logs.stop(backend_key)
    _label_path(backend_key).unlink(missing_ok=True)
    if app is None:
        on_line(f"{core.GLFW_TARGET} ({backend_key}) is not running")
    else:
        on_line(f"stopped {core.GLFW_TARGET} ({app[1]}), pid {app[0]}")
