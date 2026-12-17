from devkit.cli import DevCli
from devkit.project import Project

from mln import commands
from mln.android import commands as android_commands
from mln.doctor import commands as doctor_commands
from mln.macos import commands as macos_commands
from mln.paths import REPO_ROOT
from mln.tui import actions

dev = DevCli(
    Project(name="MapLibre Native", root=REPO_ROOT, legacy_env="MLN"),
    help="MapLibre Native dev CLI: Android AAR build and publish, GLFW app on macOS.",
)
for _app in (commands.app, android_commands.app, macos_commands.app, doctor_commands.app):
    dev.add_commands(_app)
actions.register(dev)
