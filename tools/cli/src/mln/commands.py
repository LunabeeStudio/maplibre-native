"""The flat verbs every `./dev` has, on the default flavor and backend."""

from enum import StrEnum
from typing import Annotated

import typer
from devkit import output

from mln.android import core as android_core
from mln.android import system as android
from mln.macos import core as macos_core
from mln.macos import system as macos

app = typer.Typer()


class Platform(StrEnum):
    ANDROID = "android"
    MACOS = "macos"


@app.command()
def build(platform: Annotated[Platform, typer.Argument(help="android or macos.")]) -> None:
    """Build the debug Vulkan AAR or the GLFW app. Prints its path."""

    def work() -> None:
        if platform is Platform.ANDROID:
            path = android.build(android_core.DEFAULT_FLAVOR, False, None, output.status)
        else:
            path = macos.build(macos_core.DEFAULT_BACKEND, output.status)
        typer.echo(path)

    output.guarded(work)


@app.command()
def stop() -> None:
    """Stop every GLFW app the dashboard started."""
    for backend in macos_core.BACKENDS:
        if macos.running(backend) is not None:
            output.guarded(lambda key=backend: macos.stop(key, output.status))
