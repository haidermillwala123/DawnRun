#!/usr/bin/env python3
"""Run a release smoke test on an already packaged DawnRun Development app."""
import argparse
from contextlib import contextmanager
from datetime import datetime
import json
from pathlib import Path
import re
import signal
import subprocess
import sys
import time

COMMON = ["-unattended", "-NoSplash", "-nullrhi", "-NoSound", "-NOLLM",
          "-NoAI", "-stdout", "-FullStdOutLogOutput"]
MATCH = "/Game/Maps/L_Greybox"
VERSIONS = {
    "10110": ("CSSIntroDoors", "CSSKeySearch", "CSSLabPower"),
    "01001": ("CSSIntroHold", "CSSKeyDorsey", "CSSLabSeal"),
}
ROUTES = {"elevator": "CSSRoofLift", "stairs": "CSSRoofStairs"}
RUN = r"Run start: .*? versions ([01]{5}) route (elevator|stairs)"
WON = r"Run WON:"
FATAL = r"Fatal error:|Unhandled Exception|Run LOST:|Map is missing mission markers"
BEAT = re.compile(
    r"Cinematic (CSS\w+) (started|completed|skipped).*?; dawn clock (\d+\.\d+)"
)


class TestFailure(Exception):
    pass


def require(condition, message):
    if not condition:
        raise TestFailure(message)


def executable(app):
    return app / "Contents" / "MacOS" / "DawnRun"


@contextmanager
def launch(app, path, *args):
    with path.open("xb") as output:
        proc = subprocess.Popen([str(executable(app)), *args, *COMMON,
                                 f"-abslog={path.with_suffix('.engine.log')}"],
                                cwd=app.parent, stdout=output, stderr=subprocess.STDOUT)
        try:
            yield proc
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()


def await_log(path, proc, pattern, timeout):
    deadline = time.monotonic() + timeout
    while True:
        body = path.read_text(encoding="utf-8", errors="replace")
        require(not re.search(FATAL, body), f"Fatal error or failed run: {path}")
        result = re.search(pattern, body)
        if result:
            return result
        code = proc.poll()
        require(code is None, f"Game exited with code {code} before {pattern}: {path}")
        require(time.monotonic() < deadline, f"Timed out waiting for {pattern}: {path}")
        time.sleep(0.2)


def verify_briefings(body, version, route):
    before_win = re.split(WON, body, maxsplit=1)[0]
    events = BEAT.findall(before_win)
    expected = (*VERSIONS[version], ROUTES[route], "CSSBoss", "CSSEscape")
    require([(name, action) for name, action, _ in events] ==
            [(name, action) for name in expected for action in ("started", "completed")],
            f"Wrong briefing order or count for {version}/{route}: {events}")
    for start, end in zip(events[::2], events[1::2]):
        require(start[2] == end[2], f"Dawn clock changed during {start[0]}")
    return list(expected)


def solo(app, out, timeout):
    versions, routes, result = set(), set(), []
    # The build independently rolls the open roof path. Keep attempts bounded;
    # never silently pass without seeing both paths and both mission variants.
    for attempt in range(1, 11):
        version = "10110" if attempt % 2 else "01001"
        path = out / f"solo-{attempt:02d}-{version}.log"
        with launch(app, path, f"{MATCH}?difficulty=Easy?hero=SOL",
                    f"-DawnRunVersions={version}",
                    "-ExecCmds=dawnrun.DevAutoRun 1,dawnrun.DevHoldBriefings 1") as proc:
            actual, route = await_log(path, proc, RUN, timeout).groups()
            require(actual == version, f"Game ignored forced mission version {version}")
            if version in versions and route in routes:
                print(f"Attempt {attempt}: {version}/{route} already covered", flush=True)
                continue
            await_log(path, proc, WON, timeout)
            briefings = verify_briefings(path.read_text(errors="replace"), version, route)
            result.append({"variant": version, "route": route,
                           "briefings": briefings, "log": path.name})
            print(f"PASS: {version}/{route}, six briefings, dawn clock held, extracted",
                  flush=True)
            versions.add(version)
            routes.add(route)
            if versions == set(VERSIONS) and routes == set(ROUTES):
                return result
    raise TestFailure(f"Coverage incomplete after 10 attempts. Seen variants {versions}, routes {routes}")


def coop(app, out, port, timeout):
    # A second bundle avoids macOS single-instance/log contention.
    # Use APFS copy-on-write when available; the clone is held only during the test.
    import tempfile
    with tempfile.TemporaryDirectory(prefix="client-", dir=out) as tmp:
        client_app = Path(tmp) / "DawnRun-Client.app"
        subprocess.run(["/bin/cp", "-cR", str(app), str(client_app)], check=True)
        host_path, client_path = out / "host.log", out / "client.log"
        with launch(app, host_path, f"{MATCH}?listen?difficulty=Easy?hero=SOL",
                    f"-port={port}", "-MULTIHOME=127.0.0.1") as host:
            await_log(host_path, host, rf"listening on port {port}\b", timeout)
            with launch(client_app, client_path, f"127.0.0.1:{port}?hero=KITE") as client:
                await_log(host_path, host, r"Join succeeded", timeout)
                await_log(client_path, client, r"Load map complete /Game/Maps/L_Greybox", timeout)
                require(host.poll() is None and client.poll() is None,
                        "Host or client exited during local join")
        print("PASS: local co-op join and client mission-map load", flush=True)
    return {"host_log": host_path.name, "client_log": client_path.name, "port": port}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path, help="Path to the packaged DawnRun.app")
    parser.add_argument("--reports", type=Path, default=Path.home() / "Games/Dawn Run/QA")
    parser.add_argument("--timeout", type=int, default=180, help="Seconds per checkpoint")
    parser.add_argument("--port", type=int, default=17936, help="Loopback-only co-op port")
    args = parser.parse_args()
    app = args.app.expanduser().resolve()
    if not executable(app).is_file():
        parser.error(f"No DawnRun executable inside {app}")
    if args.timeout < 1 or not 1024 <= args.port <= 65535:
        parser.error("Use a positive timeout and a port from 1024 to 65535")
    out = args.reports.expanduser().resolve() / datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    out.mkdir(parents=True)
    print(f"Logs: {out}", flush=True)
    started = time.monotonic()
    result = {"status": "failed", "app": str(app)}
    try:
        path = out / "menu.log"
        with launch(app, path) as proc:
            await_log(path, proc, r"Load map complete /Game/Maps/L_Menu", args.timeout)
        result["menu"] = "passed"
        print("PASS: packaged main menu", flush=True)
        result["coop"] = coop(app, out, args.port, args.timeout)
        result["solo"] = solo(app, out, args.timeout)
        result["status"] = "passed"
    except (TestFailure, OSError, subprocess.SubprocessError, KeyboardInterrupt) as exc:
        result["failure"] = str(exc) or "Interrupted"
    finally:
        result["seconds"] = round(time.monotonic() - started, 1)
        (out / "result.json").write_text(json.dumps(result, indent=2) + "\n")
    if result["status"] != "passed":
        print(f"FAIL: {result['failure']}", file=sys.stderr)
        return 1
    print(f"PASS: packaged Mac playtest ({result['seconds']}s)")
    return 0


if __name__ == "__main__":
    def interrupt(signum, frame):
        raise KeyboardInterrupt
    signal.signal(signal.SIGTERM, interrupt)
    sys.exit(main())
