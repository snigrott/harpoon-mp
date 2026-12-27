"""tools/turn_mail.py against a mail server of its own on this computer (GR-068). Nothing leaves it."""
import json, os, pathlib, socket, subprocess, sys, tempfile, threading
from email import message_from_bytes, policy

TOOL = pathlib.Path(__file__).resolve().parent.parent / "tools" / "turn_mail.py"


class Server(threading.Thread):
    """Takes in mail as plain SMTP and keeps it."""

    def __init__(self):
        super().__init__(daemon=True)
        self.listener = socket.create_server(("127.0.0.1", 0))
        self.port, self.mails, self.refuse = self.listener.getsockname()[1], [], False

    def run(self):
        while True:
            peer, _ = self.listener.accept()
            with peer, peer.makefile("rb") as lines:
                say = lambda text: peer.sendall(text.encode() + b"\r\n")
                say("220 test")
                to = []
                for line in lines:
                    word = line.strip().upper()
                    if word.startswith(b"RCPT"):
                        if self.refuse:
                            say("550 no such user"); continue
                        to.append(line.decode().split("<")[1].split(">")[0])
                    if word == b"DATA":
                        say("354 go on")
                        body = b""
                        for part in lines:
                            if part == b".\r\n": break
                            body += part[1:] if part.startswith(b"..") else part
                        self.mails.append((to, message_from_bytes(body, policy=policy.default)))
                        to = []
                    say("221 bye" if word == b"QUIT" else "250 ok")
                    if word == b"QUIT": break


def turn(number, side, present, *messages, **more):
    return json.dumps({"turn": number, "side": side, "scenario": "Test\r\nBcc: x@example.com", "from": 1800 * (number - 1), "to": 1800 * number, "present": present,
                       "deadline_min": 1440, "units": [{"id": 1, "name": "USS Åsa", "hull_pct": 60, "lost": False}, {"id": 2, "name": "Skiff", "hull_pct": 0, "lost": True}],
                       "messages": list(messages), "left_out": 0, "sequence": 9, **more}) + "\n"


def main():
    server = Server(); server.start()
    with tempfile.TemporaryDirectory() as folder:
        folder = pathlib.Path(folder)
        report, config = folder / "g.turns.jsonl", folder / "mail.ini"
        def run(*arguments, **variables):
            return subprocess.run([sys.executable, str(TOOL), str(report), "--config", str(config), "--once", *arguments], capture_output=True, text=True, encoding="utf-8",
                                  env={**os.environ, "PYTHONIOENCODING": "utf-8", **variables}, cwd=folder)
        def settings(extra="", when="absent", host="127.0.0.1", security="none"):
            config.write_text(f"[smtp]\nhost={host}\nport={server.port}\nsecurity={security}\nfrom=game@example.com\n{extra}\n[send]\nwhen={when}\n[BLUE]\nto=anna@example.com, bo@example.com\n[RED]\nto=red@example.com\n", encoding="utf-8")

        # The turn's own events, to the right people only.
        settings()
        report.write_text(turn(1, "BLUE", False, "[T+0900.0s] DAMAGE: USS Åsa hit", ".") + turn(1, "RED", False, "[T+0800.0s] secret of RED") + turn(1, "NEUTRAL", False, "x"), encoding="utf-8")
        result = run(); assert result.returncode == 0, result.stderr
        assert len(server.mails) == 2, server.mails
        (to, mail), (red, red_mail) = server.mails
        text = mail.get_content()
        assert to == ["anna@example.com", "bo@example.com"] and red == ["red@example.com"]
        assert "USS Åsa hit" in text and "60% of the hull left" in text and "Skiff: sunk or lost" in text and "0:00 to 0:30" in text and "1440 minutes to plan" in text
        assert "secret of RED" not in text and "secret of RED" in red_mail.get_content() and "Åsa hit" not in red_mail.get_content()
        assert mail["Bcc"] is None and "Bcc: x@example.com" in mail["Subject"] and "anna" not in str(mail["To"])  # The title cannot add an address.

        # Only what is new, never half a line, and not to a side that is there.
        assert run().returncode == 0 and len(server.mails) == 2
        with report.open("a", encoding="utf-8") as file: file.write(turn(2, "BLUE", True, "seen") + turn(2, "RED", False, "two")[:-9])
        assert run().returncode == 0 and len(server.mails) == 2
        report.write_text(turn(1, "BLUE", False, "[T+0900.0s] DAMAGE: USS Åsa hit", ".") + turn(1, "RED", False, "[T+0800.0s] secret of RED") + turn(1, "NEUTRAL", False, "x") + turn(2, "BLUE", True, "seen") + turn(2, "RED", False, "two"), encoding="utf-8")
        assert run().returncode == 0 and len(server.mails) == 3 and "two" in server.mails[2][1].get_content()

        # Refused: said so, and tried again next time.
        with report.open("a", encoding="utf-8") as file: file.write(turn(3, "RED", False, "three"))
        server.refuse = True; result = run(); assert result.returncode == 1 and "not sent" in result.stderr
        server.refuse = False; assert run().returncode == 0 and len(server.mails) == 4
        settings(when="always")
        with report.open("a", encoding="utf-8") as file: file.write(turn(4, "BLUE", True, "four"))
        assert run().returncode == 0 and len(server.mails) == 5

        # Passwords never go out in the clear, and must not be in the file.
        settings(host="mail.example.com"); result = run("--test", "BLUE"); assert result.returncode == 1 and "only allowed" in result.stderr
        settings(extra="user=me", host="mail.example.com", security="starttls"); result = run("--test", "BLUE", HARPOON_MAIL_PASSWORD=""); assert result.returncode == 1 and "environment variable" in result.stderr
        config.unlink(); result = run(); assert result.returncode == 1 and "mail.example.ini" in result.stderr

        # A dry run needs no settings, sends nothing and writes every side's mail.
        before = len(server.mails)
        assert run("--dry-run", str(folder / "out")).returncode == 0 and len(server.mails) == before
        assert sorted(p.name for p in (folder / "out").iterdir())[:2] == ["turn-001-BLUE.eml", "turn-001-NEUTRAL.eml"]
    print("turn mail: ok")


main()
