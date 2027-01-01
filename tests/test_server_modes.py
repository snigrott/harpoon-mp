"""Live, display-free lifecycle smoke test with two independent local servers."""
import json
import os
from pathlib import Path
import signal
import socket
import subprocess
import sys
import tempfile
import time

server, root = map(lambda p: str(Path(p).resolve()), sys.argv[1:3])

def wait_running(proc, directory, console):
    deadline = time.monotonic() + 120
    while time.monotonic() < deadline:
        if proc.poll() is not None:
            raise AssertionError(console.read_text(errors="replace"))
        try:
            status = json.loads((directory / "status.json").read_text())
            if status.get("state") == "running":
                return status
        except (OSError, ValueError):
            pass
        time.sleep(.1)
    raise AssertionError("Server did not become ready: " + console.read_text(errors="replace"))

def check_stopped(proc, directory):
    assert proc.wait(timeout=45) == 0
    status = json.loads((directory / "status.json").read_text())
    assert status["state"] == "stopped" and status["exit_code"] == 0, status

with tempfile.TemporaryDirectory(prefix="harpoon-modes-") as tmp:
    base = Path(tmp)
    running = []
    def launch(name, args, port, pipe):
        folder = base / name
        folder.mkdir()
        control = folder / "control"
        control.mkdir()
        player = folder / "player"
        player.mkdir()
        config = folder / "config.json"
        config.write_text(json.dumps({"paths":{"logs":str(folder/"logs"),"games":str(folder/"games")},
                                     "logging":{"enabled":False}}))
        env = dict(os.environ, HARPOON_PLAYER_FOLDER=str(player))
        console = folder / "console.log"
        with console.open("wb") as out:
            proc = subprocess.Popen([server, "--data-root="+root, "--config="+str(config),
                "--bind=127.0.0.1", "--port="+str(port), "--control-dir="+str(control),
                *args], env=env, stdin=subprocess.PIPE if pipe else subprocess.DEVNULL,
                stdout=out, stderr=subprocess.STDOUT)
        running.append(proc)
        return proc, control, console

    def journal(status):
        file = Path(status["journal"])
        records = [json.loads(line) for line in file.read_text().splitlines()]
        assert records[0]["harpoon_game"] and file.stat().st_size > 0
        return file

    try:
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as a, socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as b:
            a.bind(("127.0.0.1",0)); b.bind(("127.0.0.1",0))
            ports = a.getsockname()[1], b.getsockname()[1]
        scenario = "--scenario="+str(Path(root)/"scenarios/tutorial_1_ships.json")
        first, c1, l1 = launch("signal",[scenario,"--seed=17","--keep-running"],ports[0],False)
        second, c2, l2 = launch("manager",[scenario,"--seed=17","--keep-running"],ports[1],False)
        s1, s2 = wait_running(first,c1,l1), wait_running(second,c2,l2)
        assert s1["port"] == ports[0] and s2["port"] == ports[1]
        assert first.poll() is None and second.poll() is None
        first.send_signal(signal.SIGTERM)
        check_stopped(first,c1)
        saved = journal(s1)
        (c2/"stop").touch()
        check_stopped(second,c2)
        journal(s2)
        resumed,c3,l3 = launch("resume",["--resume="+str(saved),"--stop-with-input"],ports[0],True)
        s3 = wait_running(resumed,c3,l3)
        assert Path(s3["journal"]) == saved
        resumed.stdin.close()
        check_stopped(resumed,c3)
        journal(s3)
    finally:
        for proc in running:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
