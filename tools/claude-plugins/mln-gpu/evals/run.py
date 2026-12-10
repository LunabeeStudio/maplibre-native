#!/usr/bin/env python3
"""Run this plugin's eval cases through `claude -p` and score the answers.

    run.py --variant agent --plugin-dir <plugin dir> [--only id,id] [--jobs 4]
    run.py --report agent skill            # side by side, from results already on disk
    run.py --rescore agent                 # score saved traces again after editing a case's `must` list

Each case in cases.json is asked once, read-only, from the repo root, with the plugin loaded from --plugin-dir and the
marketplace copy of mln-gpu / mln-web disabled, so the variant under test is the only one the model sees. A case's
score is the share of its `must` regexes found in the final answer (case-insensitive). The route column lists the
subagents (Agent) and skills (Skill) the session used: read it next to the score, a pass through an extra agent costs
model calls.

Results go to $EVAL_OUT (default: `results/` next to this file, git-ignored). Needs `claude` on PATH and a logged-in
session. No GPU or device is used: the prompts forbid builds, edits and device access, and Edit/Write are disallowed.
"""
import argparse
import concurrent.futures as cf
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
READONLY = ("\n\nRead-only: answer from the repository and the plugin's tools. Do not build, do not edit files, do not "
            "run adb, gradle, cmake or xcodebuild, and do not touch any device.")
DISABLE = {"enabledPlugins": {"mln-gpu@lunabee-maplibre": False, "mln-web@lunabee-maplibre-ffi": False}}


def repo_root() -> Path:
    return Path(subprocess.check_output(["git", "rev-parse", "--show-toplevel"], cwd=HERE, text=True).strip())


def run_case(case, variant, plugin_dir, out_dir, repo, prefix=""):
    trace = out_dir / f"{case['id']}.jsonl"
    prompt = (prefix.format(domain=case["domain"]) + " " if prefix else "") + case["prompt"] + READONLY
    cmd = ["claude", "-p", prompt, "--plugin-dir", str(plugin_dir),
           "--output-format", "stream-json", "--verbose", "--no-session-persistence", "--max-turns", "40",
           "--settings", json.dumps(DISABLE),
           "--allowedTools", "Read", "Grep", "Glob", "Skill", "Agent", "Bash",
           "--disallowedTools", "Edit", "Write", "NotebookEdit"]
    env = dict(os.environ, MLN_REPO=str(repo), MLN_FFI_REPO=str(repo))
    start = time.time()
    with trace.open("w") as f:
        proc = subprocess.run(cmd, cwd=repo, env=env, stdout=f, stderr=subprocess.PIPE, text=True, timeout=900)
    row = summarize(case, trace)
    row.update(variant=variant, wall_s=round(time.time() - start), exit=proc.returncode)
    if proc.returncode and proc.stderr:
        row["stderr"] = proc.stderr[-500:]
    return row


def summarize(case, trace: Path):
    route, result, final = [], "", {}
    for line in trace.read_text().splitlines():
        try:
            ev = json.loads(line)
        except json.JSONDecodeError:
            continue
        if ev.get("type") == "assistant":
            for block in ev.get("message", {}).get("content", []):
                if block.get("type") != "tool_use":
                    continue
                inp = block.get("input", {})
                if block["name"] in ("Agent", "Task"):
                    route.append("agent:" + str(inp.get("subagent_type", "general-purpose")))
                elif block["name"] == "Skill":
                    route.append("skill:" + str(inp.get("skill")))
        elif ev.get("type") == "result":
            final, result = ev, ev.get("result", "") or ""
    hits = [bool(re.search(p, result, re.I)) for p in case["must"]]
    usage = final.get("usage", {})
    return {
        "id": case["id"], "score": round(sum(hits) / len(hits), 2),
        "missed": [p for p, h in zip(case["must"], hits) if not h],
        "route": route, "turns": final.get("num_turns"), "cost_usd": final.get("total_cost_usd"),
        "duration_s": round((final.get("duration_ms") or 0) / 1000),
        "out_tokens": usage.get("output_tokens"), "answer": result,
    }


def report(out_root: Path, variants):
    rows = {v: {r["id"]: r for r in json.loads((out_root / v / "summary.json").read_text())} for v in variants}
    ids = sorted({i for r in rows.values() for i in r})
    print("| case | " + " | ".join(f"{v} score | {v} cost $ | {v} s | {v} route" for v in variants) + " |")
    print("|---" * (1 + 4 * len(variants)) + "|")
    for i in ids:
        cells = []
        for v in variants:
            r = rows[v].get(i, {})
            cells += [str(r.get("score")), str(r.get("cost_usd") and round(r["cost_usd"], 2)), str(r.get("duration_s")),
                      ", ".join(r.get("route", [])) or "-"]
        print(f"| {i} | " + " | ".join(cells) + " |")
    for v in variants:
        rs = list(rows[v].values())
        print(f"\n{v}: mean score {sum(r['score'] for r in rs) / len(rs):.2f}, "
              f"cost ${sum(r['cost_usd'] or 0 for r in rs):.2f}, time {sum(r['duration_s'] for r in rs)} s")
        for r in rs:
            if r["missed"]:
                print(f"  {r['id']} missed: {r['missed']}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--variant")
    ap.add_argument("--plugin-dir")
    ap.add_argument("--only", default="")
    ap.add_argument("--jobs", type=int, default=4)
    ap.add_argument("--report", nargs="+")
    ap.add_argument("--rescore", nargs="+")
    ap.add_argument("--prefix", default="", help="text put before each prompt; {domain} is the case's domain, e.g. to "
                    "force a route: 'Delegate this to the mln-gpu:{domain}-engineer agent.'")
    a = ap.parse_args()
    out_root = Path(os.environ.get("EVAL_OUT", HERE / "results"))
    if a.report:
        return report(out_root, a.report)
    if a.rescore:
        cases = {c["id"]: c for c in json.loads((HERE / "cases.json").read_text())}
        for v in a.rescore:
            path = out_root / v / "summary.json"
            rows = json.loads(path.read_text())
            for r in rows:
                r.update(summarize(cases[r["id"]], out_root / v / f"{r['id']}.jsonl"))
            path.write_text(json.dumps(rows, indent=1))
        return report(out_root, a.rescore)
    if not (a.variant and a.plugin_dir):
        ap.error("--variant and --plugin-dir are required")
    cases = json.loads((HERE / "cases.json").read_text())
    if a.only:
        cases = [c for c in cases if c["id"] in a.only.split(",")]
    out_dir = out_root / a.variant
    out_dir.mkdir(parents=True, exist_ok=True)
    repo, plugin_dir = repo_root(), Path(a.plugin_dir).resolve()
    with cf.ThreadPoolExecutor(a.jobs) as pool:
        rows = list(pool.map(lambda c: run_case(c, a.variant, plugin_dir, out_dir, repo, a.prefix), cases))
    (out_dir / "summary.json").write_text(json.dumps(rows, indent=1))
    for r in rows:
        print(f"{r['id']}: score {r['score']} route {r['route']} cost {r['cost_usd']} {r['duration_s']}s exit {r['exit']}")


if __name__ == "__main__":
    sys.exit(main())
