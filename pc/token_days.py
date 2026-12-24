"""Tokens per day, month and year, for the board's Claude and Codex pages.

Claude Code and Codex write down what each turn used. This adds it up by the
day it happened, here, and keeps the days: Claude Code deletes its logs after
about a month, so a year can only be known by somebody who kept count.

What counts is every token a turn went through: read, written, and read again
from the cache, which is most of them. Codex's own total is the same sum.

Read-only on the logs, and of a line only the type, the time, the ids that
tell a repeat, and the counts. Nothing read here is printed, not even a
path. What is kept, in ~/.blink/token-days.json, is a number for each day.
"""
from __future__ import annotations

import json
import os
import sys
import threading
import time
from datetime import datetime

from pc.cowork_audit import iso_to_epoch
from pc.version import PROTO_VERSION

FILE = "token-days.json"
WALK_S = 20.0           # how often the folders are looked over
SAVE_S = 60.0
BACK_S = 3 * 86400      # after a restart, files older than this are done with
CHUNK = 4 << 20
SEND_S, RESTATE_S = 10.0, 60.0
MAX_TURN = 10**9        # one turn claiming more is a broken line


def _int(v):
    return v if type(v) is int and 0 <= v < MAX_TURN else 0


def _long(path):
    """Past Windows' 260 characters: a project folder's name repeats its whole
    path, so its logs often are."""
    if sys.platform != "win32" or path.startswith("\\\\?\\"):
        return path
    path = os.path.abspath(path)
    return "\\\\?\\UNC\\" + path[2:] if path.startswith("\\\\") else "\\\\?\\" + path


def claude_entry(obj):
    """(what tells a repeat, tokens) of one line, or None."""
    msg = obj.get("message")
    if obj.get("type") != "assistant" or not isinstance(msg, dict):
        return None
    u = msg.get("usage")
    if not isinstance(u, dict) or not isinstance(msg.get("id"), str):
        return None
    n = sum(_int(u.get(k)) for k in ("input_tokens", "output_tokens",
                                     "cache_creation_input_tokens", "cache_read_input_tokens"))
    return (msg["id"], str(obj.get("requestId"))), n


def codex_entry(obj):
    """The same. Why the last turn's figures, told apart by all of them, and
    not the running total: pc/burn_reader, "WHY last_token_usage"."""
    p = obj.get("payload")
    info = p.get("info") if isinstance(p, dict) and p.get("type") == "token_count" else None
    if not isinstance(info, dict):
        return None
    last, total = info.get("last_token_usage"), info.get("total_token_usage")
    if not isinstance(last, dict) or not isinstance(total, dict):
        return None
    n = _int(last.get("total_tokens")) or _int(last.get("input_tokens")) + _int(last.get("output_tokens"))
    return (tuple(sorted((k, v) for d in (last, total) for k, v in d.items() if type(v) is int))), n


def claude_roots():
    from pc import claude_home
    home = claude_home.current()
    if home.kind == claude_home.WSL:
        from pc import wsl
        if not wsl.running(home.distro_name):   # looking would start it
            return []
    return [home.transcripts]


def codex_roots():
    from pc.providers import codex_cli
    root = codex_cli.sessions_root()
    return [root, os.path.join(os.path.dirname(root), "archived_sessions")]


class Count:
    """One program's days."""

    def __init__(self, name, needle, entry, roots, kept, rest=time.sleep, forgets=True):
        self.name, self.needle, self.entry, self.roots = name, needle, entry, roots
        self.rest, self.forgets = rest, forgets
        self.kept = dict(kept.get("days", {}))  # as the last run left it
        self.since = kept.get("since", "")      # the first day we can speak for
        self.done_to = kept.get("to", 0.0)      # and when it last looked
        self.days = {}                          # what this run has read
        self.files = {}                         # path -> bytes read
        self.seen = {}                          # turn -> its tokens
        self.gaps = kept.get("gaps") is True    # logs were there we cannot read
        self._day = {}

    def day_of(self, ts):
        key = ts[:15] + ts[19:][-6:] if isinstance(ts, str) else None   # ten minutes, and the zone
        if key not in self._day:
            t = iso_to_epoch(ts)
            if t is None:
                return None
            if len(self._day) > 5000:
                self._day.clear()
            self._day[key] = datetime.fromtimestamp(t).strftime("%Y-%m-%d")
        return self._day[key]

    def take(self, line):
        if self.needle not in line:
            return
        try:
            obj = json.loads(line)
            got = self.entry(obj) if isinstance(obj, dict) else None
            day = self.day_of(obj.get("timestamp")) if got else None
        except (ValueError, RecursionError, OverflowError, OSError):
            return
        if day is None:
            return
        key, n = hash(got[0]), got[1]
        old = self.seen.get(key, 0)
        if n > old:             # a repeat, or the same turn further along
            self.seen[key] = n
            self.days[day] = self.days.get(day, 0) + n - old

    def read(self, path, size):
        at = self.files.get(path, 0)
        if size < at:           # written afresh: `seen` knows what it repeats
            at = 0
        with open(path, "rb") as raw:
            f, packed = raw, path.endswith(".zst")
            if packed:
                import zstandard
                f, at = zstandard.ZstdDecompressor().stream_reader(raw, read_across_frames=True), 0
            else:
                f.seek(at)
            rest = b""
            while True:
                buf = f.read(CHUNK)
                if not buf:
                    break
                lines = (rest + buf).split(b"\n")
                rest = lines.pop()              # not finished yet
                for i, line in enumerate(lines):
                    self.take(line)
                    if i % 400 == 399:
                        self.rest(0.002)        # the board comes first
                at += sum(map(len, lines)) + len(lines)
                self.rest(0.002)
        self.files[path] = size if packed else at

    def look(self, now):
        """One round. True once everything there was could be read."""
        whole = True
        for root in self.roots():
            for folder, _, names in os.walk(_long(root)):
                for name in names:
                    # Codex packs a log away as .zst once it is a week old.
                    if not name.endswith((".jsonl", ".jsonl.zst")):
                        continue
                    path = os.path.join(folder, name)
                    try:
                        st = os.stat(path)
                        if path not in self.files and st.st_mtime < self.done_to - BACK_S:
                            continue            # its days are kept already
                        if st.st_size != self.files.get(path, 0):
                            self.read(path, st.st_size)
                    except OSError:
                        whole = False           # tried again next round
                    except Exception:           # a packed log that will not open
                        self.files[path] = st.st_size
                        self.gaps = True
        if whole:
            self.done_to = now
        return whole

    def all_days(self):
        out = dict(self.kept)
        for d, n in self.days.items():
            out[d] = max(n, out.get(d, 0))      # a log deleted since still counts
        return out

    def figures(self, now):
        """The message, or None for a program that is not used here."""
        t = datetime.fromtimestamp(now)
        day, days = t.strftime("%Y-%m-%d"), self.all_days()
        y = sum(n for d, n in days.items() if d[:4] == day[:4])
        if y <= 0:
            return None
        first = min([d for d in days] + ([self.since] if self.since else [day]))
        return {"t": "tok", "v": PROTO_VERSION, "p": self.name, "d": days.get(day, 0),
                "m": sum(n for d, n in days.items() if d[:7] == day[:7]), "y": y,
                "mo": t.month, "yr": t.year,
                "part": int(self.gaps or (self.forgets and first > day[:4] + "-01-01"))}

    def record(self, now):
        days = self.all_days()
        today = datetime.fromtimestamp(now).strftime("%Y-%m-%d")
        return {"since": min([self.since or today, *days]), "to": self.done_to,
                "gaps": self.gaps, "days": dict(sorted(days.items())[-800:])}


def _kept(home):
    """What the last run saved, or nothing. Never half of a damaged file."""
    try:
        with open(os.path.join(home, FILE), encoding="utf-8") as f:
            d = json.load(f)
        out = {}
        for name in ("claude", "codex"):
            c = d[name]
            out[name] = {"since": str(c["since"]), "to": float(c["to"]), "gaps": c.get("gaps") is True,
                         "days": {str(k): int(v) for k, v in c["days"].items() if len(k) == 10 and v > 0}}
        return out
    except Exception:
        return {"claude": {}, "codex": {}}


class Watch:
    """The thread that counts, and the messages it has ready."""

    def __init__(self, home, wall=time.time, claude=claude_roots, codex=codex_roots, rest=time.sleep):
        self.home, self.wall = home, wall
        kept = _kept(home)
        self.counts = [Count("claude", b'"usage"', claude_entry, claude, kept["claude"], rest),
                       Count("codex", b'"token_count"', codex_entry, codex, kept["codex"], rest,
                             forgets=False)]     # Codex keeps its logs
        self.lock = threading.Lock()
        self._msgs, self._wanted, self._saved, self._last = {}, None, None, None
        self._nap = threading.Event()   # never set: a sleep of its own

    def look(self):
        for c in self.counts:
            now = self.wall()
            c.look(now)
            m = c.figures(now)
            with self.lock:
                self._msgs[c.name] = m
        self._save()

    def _save(self):
        now = self.wall()
        if self._saved is not None and 0 <= now - self._saved < SAVE_S:
            return
        self._saved = now
        rec = {c.name: c.record(now) for c in self.counts}
        what = {k: v["days"] for k, v in rec.items()}
        if what == self._last:
            return
        path = os.path.join(self.home, FILE)
        try:
            with open(path + ".tmp", "w", encoding="utf-8") as f:
                json.dump(rec, f)
            os.replace(path + ".tmp", path)
            self._last = what
        except OSError:
            pass

    def messages(self):
        """The latest, for the serial loop. Asking is what keeps it counting."""
        self._wanted = time.monotonic()
        with self.lock:
            return [dict(m) for m in self._msgs.values() if m]

    def start(self):
        threading.Thread(target=self._run, name="token-days", daemon=True).start()

    def _run(self):
        while True:
            wait = 1.0
            if self._wanted is not None and time.monotonic() - self._wanted < 15:
                wait = WALK_S
                try:
                    self.look()
                except Exception as e:      # the type only: never a path
                    print(f"[tokens] could not count: {type(e).__name__}", file=sys.stderr)
            self._nap.wait(wait)


class Sender:
    """Decides when the board needs to hear it. One per connection."""

    def __init__(self, watch, now=time.monotonic):
        self.watch, self.now, self.last = watch, now, {}

    def due(self):
        """One message at most a turn."""
        t = self.now()
        for m in self.watch.messages():
            old, at = self.last.get(m["p"], (None, 0.0))
            if old is None or t - at >= (RESTATE_S if m == old else SEND_S):
                self.last[m["p"]] = (m, t)
                return m
        return None
