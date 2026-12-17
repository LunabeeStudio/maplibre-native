import os
from typing import Annotated

import typer
from devkit import output, proc
from devkit.childout import system as childout
from devkit.errors import DevError
from devkit.output import OnLine

from mln.paths import REPO_ROOT

app = typer.Typer()

SCRIPT = REPO_ROOT / "scripts" / "vulkan-doctor.sh"


def run(fix: bool, on_line: OnLine) -> None:
    command = [str(SCRIPT), *(["--fix"] if fix else [])]
    code = proc.stream(command, cwd=REPO_ROOT, env=dict(os.environ), on_line=on_line)
    if code != 0:
        raise DevError("something is missing, see above")


@app.command()
def doctor(
    fix: Annotated[bool, typer.Option("--fix", help="Install what can be scripted.")] = False,
) -> None:
    """List the missing host tools (scripts/vulkan-doctor.sh)."""
    childout.show_raw()
    output.guarded(lambda: run(fix, output.status))
