"""pc/token_days.py: every token once, and none forgotten."""
import json
import os
import time

import pytest

from pc import token_days as td
from pc.bridge import Bridge

NOW = time.mktime((2026, 12, 24, 12, 0, 0, 0, 0, -1))
DAY = 86400


def iso(t):
    return time.strftime("%Y-%m-%dT%H:%M:%S.123Z", time.gmtime(t))


def said(i, n, t=NOW, **more):
    return json.dumps({"type": "assistant", "timestamp": iso(t), "requestId": f"r{i}", "message": {
        "id": f"m{i}", "usage": {"input_tokens": 1, "output_tokens": n - 6, "cache_read_input_tokens": 3,
                                 "cache_creation_input_tokens": 2, **more}}}) + "\n"


def turn(n, total, t=NOW):
    u = lambda v: {"input_tokens": v - 1, "cached_input_tokens": 1, "output_tokens": 1, "total_tokens": v}
    return json.dumps({"type": "event_msg", "timestamp": iso(t), "payload": {
        "type": "token_count", "info": {"last_token_usage": u(n), "total_token_usage": u(total)}}}) + "\n"


class Desk:
    def __init__(self, tmp):
        self.home, self.c, self.x = tmp / "home", tmp / "c", tmp / "x"
        for p in (self.home, self.c, self.x):
            p.mkdir()
        self.t = NOW
        self.start()

    def start(self):
        self.w = td.Watch(str(self.home), wall=lambda: self.t, claude=lambda: [str(self.c)],
                          codex=lambda: [str(self.x)], rest=lambda s: None)

    def write(self, path, text, age=0.0):
        path.parent.mkdir(parents=True, exist_ok=True)
        with open(path, "a", encoding="utf-8", newline="") as f:
            f.write(text)
        os.utime(path, (self.t - age, self.t - age))

    def look(self, who="claude"):
        self.w.look()
        return next(((m["d"], m["m"], m["y"]) for m in self.w.messages() if m["p"] == who), None)


@pytest.fixture
def desk(tmp_path):
    return Desk(tmp_path)


def test_day_month_and_year(desk):
    desk.write(desk.c / "p" / "s" / "subagents" / "deep" / "a.jsonl",
               said(1, 100) + said(2, 20, NOW - 2 * DAY) + said(3, 3000, NOW - 40 * DAY)
               + said(4, 9999, NOW - 400 * DAY))
    assert desk.look() == (100, 120, 3120)
    m = desk.w.messages()[0]
    assert (m["mo"], m["yr"], m["part"]) == (12, 2026, 0)
    assert len(json.dumps(m)) < 160


def test_a_turn_counts_once(desk):
    f = desk.c / "p" / "a.jsonl"
    desk.write(f, said(1, 100) * 3)                     # one line for each part of it
    desk.write(desk.c / "p" / "b.jsonl", said(1, 100))  # and carried into a fork
    assert desk.look() == (100, 100, 100)
    desk.write(f, said(1, 130))                         # further along
    assert desk.look() == (130, 130, 130)
    assert desk.look() == (130, 130, 130)


def test_a_line_still_being_written(desk):
    f, line = desk.c / "a.jsonl", said(1, 100)
    desk.write(f, line[:50])
    assert desk.look() is None
    desk.write(f, line[50:])
    assert desk.look() == (100, 100, 100)
    f.write_text(line + said(2, 10))                    # written afresh, shorter or longer
    assert desk.look() == (110, 110, 110)


def test_what_was_counted_stays_when_the_logs_go(desk):
    old, new = desk.c / "old.jsonl", desk.c / "new.jsonl"
    desk.write(old, said(1, 500, NOW - 35 * DAY), age=35 * DAY)
    desk.write(new, said(2, 100))
    assert desk.look() == (100, 100, 600)
    old.unlink()
    desk.start()
    assert desk.look() == (100, 100, 600)
    desk.write(new, said(3, 10))
    assert desk.look() == (110, 110, 610)


def test_a_restart_counts_nothing_twice_and_reads_little(desk):
    desk.write(desk.c / "old.jsonl", said(1, 500, NOW - 9 * DAY), age=9 * DAY)
    desk.write(desk.c / "new.jsonl", said(2, 100))
    want = desk.look()
    desk.start()
    assert desk.look() == want == (100, 600, 600)
    assert [os.path.basename(p) for p in desk.w.counts[0].files] == ["new.jsonl"]
    # An old conversation picked up again: read whole, its old turns known.
    desk.write(desk.c / "old.jsonl", said(3, 7))
    assert desk.look() == (107, 607, 607)


def test_midnight_and_new_year(desk):
    desk.write(desk.c / "a.jsonl", said(1, 100))
    assert desk.look() == (100, 100, 100)
    desk.t += DAY
    assert desk.look() == (0, 100, 100)
    desk.t += 10 * DAY
    assert desk.look() is None                          # nothing yet in 2027
    desk.write(desk.c / "a.jsonl", said(2, 50, desk.t))
    assert desk.look() == (50, 50, 50)
    assert desk.w.messages()[0]["part"] == 0            # and that is all of 2027


def test_a_plus_for_a_year_joined_late(desk):
    desk.write(desk.c / "a.jsonl", said(1, 100))
    desk.write(desk.x / "a.jsonl", turn(100, 100))
    desk.look()
    assert {m["p"]: m["part"] for m in desk.w.messages()} == {"claude": 1, "codex": 0}


def test_codex(desk):
    f = desk.x / "2026" / "12" / "24" / "r.jsonl"
    desk.write(f, turn(100, 100) + turn(100, 100) + turn(100, 200) + turn(50, 250))
    desk.write(desk.x / "copy.jsonl", turn(100, 200))
    desk.write(f, '{"type":"event_msg","payload":{"type":"token_count","info":null}}\n')
    assert desk.look("codex") == (250, 250, 250)


def test_codex_logs_packed_away(desk):
    zstandard = pytest.importorskip("zstandard")
    text = turn(100, 100) + turn(30, 130)
    desk.write(desk.x / "r.jsonl", text)
    assert desk.look("codex") == (130, 130, 130)
    (desk.x / "r.jsonl").unlink()
    (desk.x / "r.jsonl.zst").write_bytes(zstandard.ZstdCompressor().compress(text.encode()))
    (desk.x / "s.jsonl.zst").write_bytes(zstandard.ZstdCompressor().compress(turn(7, 7).encode()))
    assert desk.look("codex") == (137, 137, 137)
    assert not desk.w.counts[1].gaps
    (desk.x / "bad.jsonl.zst").write_bytes(b"not one")
    assert desk.look("codex") == (137, 137, 137)
    assert desk.w.counts[1].gaps


def test_nonsense_is_nothing(desk):
    desk.write(desk.c / "a.jsonl", '"usage"\n["usage"]\n{"usage":\n{"type":"assistant","message":{"usage":3}}\n'
               + said(1, 100, output_tokens=-5) + said(2, 100, output_tokens=True)
               + said(3, 100, output_tokens=10**12) + said(4, 100).replace(iso(NOW), "yesterday") + "\xff\n")
    assert desk.look() == (18, 18, 18)
    for text in ("", "[]", '{"claude":{"days":{"x":"y"}}}', '{"claude":3,"codex":{}}'):
        (desk.home / td.FILE).write_text(text)
        desk.start()
        assert desk.look() == (18, 18, 18)


def test_nothing_private_is_kept(desk):
    desk.write(desk.c / "secret-project" / "a.jsonl", said(1, 100))
    desk.look()
    d = json.loads((desk.home / td.FILE).read_text())
    assert set(d) == {"claude", "codex"} and set(d["claude"]) == {"since", "to", "gaps", "days"}
    assert d["claude"]["days"] == {"2026-12-24": 100}


def test_long_windows_paths(desk):
    deep = desk.c
    for _ in range(6):
        deep = deep / ("d" * 60)
    os.makedirs(td._long(str(deep)))
    with open(td._long(str(deep / "a.jsonl")), "w", encoding="utf-8") as f:
        f.write(said(1, 100))
    assert desk.look() == (100, 100, 100)


class Fixed:
    def __init__(self):
        self.m = [{"t": "tok", "v": 2, "p": p, "d": 1, "m": 1, "y": 1, "mo": 12, "yr": 2026, "part": 0}
                  for p in ("claude", "codex")]

    def messages(self):
        return [dict(m) for m in self.m]


def test_the_sender_is_not_a_chatterbox():
    w, t = Fixed(), [0.0]
    s = td.Sender(w, now=lambda: t[0])
    assert [s.due()["p"], s.due()["p"], s.due()] == ["claude", "codex", None]
    w.m[1]["d"], t[0] = 5, 9
    assert s.due() is None
    t[0] = 11
    assert s.due()["d"] == 5 and s.due() is None
    t[0] = 61
    assert s.due()["p"] == "claude"


def test_only_a_board_that_draws_it_hears_it():
    for caps, n in ((["svc"], 0), (["local"], 1)):
        sent = []
        Bridge(sent.append, lambda: None, board_caps_hint=caps, token_days=td.Sender(Fixed())).pump()
        assert sum(m["t"] == "tok" for m in sent) == n
