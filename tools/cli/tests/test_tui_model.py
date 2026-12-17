from devkit.tui import model as dashboard

from mln.cli import dev
from mln.macos import core as macos_core
from mln.tui import model


def _macos(running_label=None):
    states = [
        model.MacosState("vulkan", True, 42 if running_label else None, running_label),
        model.MacosState("metal", False, None, None),
    ]
    return model.macos_targets(states)


def _android(version="1.0-cumbly-1-abc"):
    states = [model.AndroidState("vulkan", True, True), model.AndroidState("opengl", False, False)]
    return model.android_targets(states, version)


def _offered(row):
    actions = dev.registry.actions.values()
    return {a.key for a in actions if dashboard.action_state(a, row, ()) is True}


def test_macos_rows_one_per_vulkan_driver_plus_metal():
    rows = _macos()
    assert [row.cells[0] for row in rows] == [
        "macos · vulkan · kosmickrisp",
        "macos · vulkan · moltenvk",
        "macos · metal",
    ]
    assert rows[2].dim and not rows[0].dim


def test_a_macos_row_names_its_backend_and_driver():
    assert [macos_core.split_label(row.key) for row in _macos()] == [
        ("vulkan", "kosmickrisp"),
        ("vulkan", "moltenvk"),
        ("metal", macos_core.DEFAULT_DRIVER),
    ]


def test_only_the_running_driver_row_shows_running():
    rows = _macos("vulkan · moltenvk")
    assert rows[1].cells[1] == "running (pid 42)"
    assert rows[0].cells[1] == "built"


def test_android_rows():
    rows = _android()
    assert rows[0].cells == (
        "android · vulkan",
        "built (debug)",
        "next 1.0-cumbly-1-abc",
        "in ~/.m2",
    )
    assert rows[1].cells[1] == "not built"
    assert _android(None)[0].cells[2] == "—"


def test_each_row_offers_its_own_keys():
    assert _offered(_android()[0]) == {"B", "u", "P", "D"}
    assert _offered(_macos()[0]) == {"r", "B", "s", "l", "D"}
