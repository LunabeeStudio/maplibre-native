from collections.abc import Sequence
from typing import Annotated

import typer
from devkit import output
from devkit.errors import DevError

from mln.macos import core, system

app = typer.Typer(
    name="macos", help="Build and run the GLFW app on macOS (no sub-command = run it)."
)

BackendOption = Annotated[
    str,
    typer.Option("--backend", "-b", help="Renderer: vulkan (CMake preset macos-vulkan) or metal."),
]


@app.callback(invoke_without_command=True)
def macos(context: typer.Context) -> None:
    if context.invoked_subcommand is None:
        _run(core.DEFAULT_BACKEND, core.DEFAULT_DRIVER, None, (), build_first=True)


@app.command()
def build(backend: BackendOption = core.DEFAULT_BACKEND) -> None:
    """Configure (first time) and build mbgl-glfw. Prints the binary path."""
    typer.echo(output.guarded(lambda: system.build(backend, output.status)))


@app.command(context_settings={"allow_extra_args": True, "ignore_unknown_options": True})
def run(
    context: typer.Context,
    backend: BackendOption = core.DEFAULT_BACKEND,
    driver: Annotated[
        str, typer.Option("--driver", help="Vulkan driver: kosmickrisp or moltenvk.")
    ] = core.DEFAULT_DRIVER,
    style: Annotated[str | None, typer.Option("--style", "-s", help="Style URL.")] = None,
    no_build: Annotated[bool, typer.Option("--no-build", help="Run the last build as is.")] = False,
    track: Annotated[
        bool,
        typer.Option(
            "--track",
            help="Start on 3D terrain with the TrackLayer and its curtain (key V; Vulkan).",
        ),
    ] = False,
    replay: Annotated[
        bool,
        typer.Option(
            "--replay", help="As --track, playing the curtain window along the track (Shift-V)."
        ),
    ] = False,
) -> None:
    """Build, then run mbgl-glfw until its window closes. Extra arguments go to the app."""

    flags = output.guarded(lambda: core.track_args(core.backend(backend), track, replay))
    _run(backend, driver, style, (*flags, *context.args), build_first=not no_build)


def _run(
    backend: str, driver: str, style: str | None, extra: Sequence[str], *, build_first: bool
) -> None:
    def work() -> None:
        code = system.run_foreground(backend, driver, style, extra, build_first, output.status)
        if code != 0:
            raise DevError(f"{core.GLFW_TARGET} exited {code}")

    output.guarded(work)


@app.command()
def stop(backend: BackendOption = core.DEFAULT_BACKEND) -> None:
    """Stop the GLFW app the dashboard started."""
    output.guarded(lambda: system.stop(backend, output.status))
