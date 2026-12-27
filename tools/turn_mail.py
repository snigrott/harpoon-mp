#!/usr/bin/env python3
"""Sends each side its turn summary by e-mail (GR-068).

The server writes player/games/<game>.turns.jsonl while a game is played in turns. This program
reads that file and nothing else: it can be started, stopped or left out without any effect
on the game. Python's own library is all it needs.

    python3 tools/turn_mail.py --dry-run mails          writes the e-mails to a folder
    python3 tools/turn_mail.py --test BLUE              sends one short e-mail to BLUE
    python3 tools/turn_mail.py                          follows the newest game until Ctrl+C
"""
import argparse, configparser, json, os, pathlib, smtplib, ssl, sys, time
from email.message import EmailMessage
from email.utils import formatdate, make_msgid

ROOT = pathlib.Path(__file__).resolve().parent.parent
SIDES = ("BLUE", "RED", "NEUTRAL")
LOCAL = ("localhost", "127.0.0.1", "::1")


class Problem(Exception):
    pass


def clock(seconds):
    minutes = round(seconds / 60)  # A turn may end a fraction of a second early.
    return f"{minutes // 60}:{minutes % 60:02d}"


def one_line(text, limit=120):
    return " ".join("".join(c if c.isprintable() else " " for c in str(text)).split())[:limit]


def compose(turn):
    """Subject and text for one line of the file. It holds what one side knows and no more."""
    side = turn["side"]
    subject = f"Harpoon MP: turn {turn['turn']} for {side}, {one_line(turn['scenario'], 60)}"
    lines = [f"{one_line(turn['scenario'])}", f"Turn {turn['turn']} for {side}: game time {clock(turn['from'])} to {clock(turn['to'])}", ""]
    limit = turn.get("deadline_min", 0)
    lines += ["Time is stopped. " + (f"You have {limit:g} minutes to plan." if limit else "There is no time limit to plan."), ""]
    if turn.get("units"):
        lines.append("YOUR UNITS")
        lines += [f"  {one_line(u['name'])}: {'sunk or lost' if u['lost'] else 'no damage' if u['hull_pct'] >= 100 else str(u['hull_pct']) + '% of the hull left'}" for u in turn["units"]]
        lines.append("")
    lines.append("MESSAGES")
    lines += [f"  {one_line(m, 400)}" for m in turn["messages"]] or ["  None."]
    if turn.get("left_out"):
        lines.append(f"  … and {turn['left_out']} earlier ones. The game's log has them.")
    lines += ["", "Orders are given in the game, not by answering this e-mail."]
    return subject, "\n".join(lines) + "\n"


class Settings:
    def __init__(self, path, need_server=True):
        self.ini = configparser.ConfigParser(interpolation=None)
        if need_server and not path.exists():
            raise Problem(f"there is no {path}. Copy config/mail.example.ini to that name and fill it in.")
        self.ini.read(path, encoding="utf-8")
        self.when = self.ini.get("send", "when", fallback="absent")
        if self.when not in ("absent", "always"):
            raise Problem("[send] when must be absent or always")

    def recipients(self, side):
        return [a.strip() for a in self.ini.get(side, "to", fallback="").split(",") if a.strip()]

    def message(self, side, subject, text):
        mail = EmailMessage()
        mail["Subject"], mail["Date"], mail["Message-ID"] = subject, formatdate(localtime=True), make_msgid(domain="harpoon-mp.invalid")
        mail["From"] = self.ini.get("smtp", "from", fallback="harpoon-mp@localhost")
        mail["To"] = "undisclosed-recipients:;"  # The players of a side need not see each other's address.
        mail["Auto-Submitted"] = "auto-generated"
        mail.set_content(text)
        return mail

    def send(self, side, mail):
        smtp = self.ini["smtp"] if self.ini.has_section("smtp") else {}
        host, security = smtp.get("host", ""), smtp.get("security", "starttls")
        if not host:
            raise Problem("[smtp] host is missing")
        if security not in ("starttls", "ssl", "none"):
            raise Problem("[smtp] security must be starttls, ssl or none")
        user, variable = smtp.get("user", ""), smtp.get("password_env", "HARPOON_MAIL_PASSWORD")
        password = os.environ.get(variable, "")
        if user and not password:
            raise Problem(f"the password must be in the environment variable {variable}")
        if security == "none" and host not in LOCAL:
            raise Problem("security = none is only allowed for a mail server on this computer")
        port = int(smtp.get("port", {"starttls": 587, "ssl": 465, "none": 25}[security]))
        safe = ssl.create_default_context()
        # Without a name of our own, Python looks up this computer's, which can take half a minute and tells the mail server.
        me = "[127.0.0.1]"
        server = smtplib.SMTP_SSL(host, port, me, timeout=30, context=safe) if security == "ssl" else smtplib.SMTP(host, port, me, timeout=30)
        with server:
            if security == "starttls":
                server.starttls(context=safe)
            if user:
                server.login(user, password)
            server.send_message(mail, to_addrs=self.recipients(side))


class Follower:
    """Works through the file once, and remembers how far it came."""

    def __init__(self, report, settings, folder=None):
        self.report, self.settings, self.folder = report, settings, folder
        self.mark = report.with_name(report.name + ".sent") if folder is None else None
        self.done = int(self.mark.read_text()) if self.mark and self.mark.exists() else 0

    def step(self):
        sent = 0
        with self.report.open("rb") as file:
            file.seek(self.done)
            for line in file:
                if not line.endswith(b"\n"):
                    break  # Still being written.
                sent += self.handle(json.loads(line))
                self.done += len(line)
                if self.mark:
                    self.mark.write_text(str(self.done))
        return sent

    def handle(self, turn):
        side = turn["side"]
        if side not in SIDES:
            raise Problem(f"unknown side {side!r}")
        subject, text = compose(turn)
        if self.folder is not None:
            self.folder.mkdir(parents=True, exist_ok=True)
            path = self.folder / f"turn-{int(turn['turn']):03d}-{side}.eml"
            path.write_bytes(bytes(self.settings.message(side, subject, text)))
            print(f"wrote {path}")
            return 1
        if turn["present"] and self.settings.when == "absent" or not self.settings.recipients(side):
            return 0
        self.settings.send(side, self.settings.message(side, subject, text))
        print(f"sent turn {turn['turn']} to {side}", flush=True)
        return 1


def newest(folder):
    files = sorted(folder.glob("*.turns.jsonl"), key=lambda p: p.stat().st_mtime)
    if not files:
        raise Problem(f"no game in turns has been played yet: nothing in {folder}")
    return files[-1]


def main(arguments=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("report", nargs="?", type=pathlib.Path, help="a .turns.jsonl file; the newest in player/games/ if left out")
    parser.add_argument("--config", type=pathlib.Path, default=ROOT / "player" / "mail.ini")
    parser.add_argument("--dry-run", type=pathlib.Path, metavar="FOLDER", help="write .eml files for every side and send nothing")
    parser.add_argument("--once", action="store_true", help="stop at the end of the file instead of waiting for more")
    parser.add_argument("--test", choices=SIDES, metavar="SIDE", help="send one test e-mail to this side's addresses")
    options = parser.parse_args(arguments)
    try:
        settings = Settings(options.config, need_server=options.dry_run is None)
        if options.test:
            if not settings.recipients(options.test):
                raise Problem(f"[{options.test}] has no address")
            settings.send(options.test, settings.message(options.test, "Harpoon MP: test", "Turn summaries for your side will arrive like this one.\n"))
            print("sent")
            return 0
        follower = Follower(options.report or newest(ROOT / "player" / "games"), settings, options.dry_run)
        print(f"reading {follower.report}", flush=True)
        while True:
            try:
                follower.step()
            except (OSError, smtplib.SMTPException) as error:  # The mail server may be back later.
                if options.once or options.dry_run:
                    raise Problem(f"not sent: {error}")
                print(f"not sent, trying again in a minute: {error}", file=sys.stderr, flush=True)
                time.sleep(55)
            if options.once or options.dry_run:
                return 0
            time.sleep(5)
    except (Problem, json.JSONDecodeError, KeyError, ValueError, configparser.Error) as problem:
        print(f"turn_mail: {problem}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        return 0


if __name__ == "__main__":
    sys.exit(main())
