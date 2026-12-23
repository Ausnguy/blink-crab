"""What this computer's local models are doing, for the board's Local page.

Watches the programs people run models with (Ollama, LM Studio, llama.cpp,
KoboldCpp, vLLM) and the graphics card, and boils them down to one short
message: which model, how fast, how much memory, when it unloads.

Read-only, and it never runs a model. Everything is asked of this computer
itself, unless ~/.blink/local-models.json names another one:

    {"servers": ["http://192.168.1.20:11434"]}

    {"off": true}       turns the whole thing off

What a server or its log says about a prompt is never read into anything:
the log is matched against fixed patterns for speeds and counts, and nothing
of it is kept, sent or printed.
"""
from __future__ import annotations

import ctypes
import glob
import json
import os
import re
import subprocess
import sys
import threading
import time
import urllib.parse
import urllib.request
from datetime import datetime

from pc.version import PROTO_VERSION

CONFIG = "local-models.json"
STATS = "local-models-stats.json"
NO_WINDOW = {"creationflags": 0x08000000} if sys.platform == "win32" else {}

TICK_S = 2.0            # the thread's own turn
SEARCH_S = 60.0         # how often an unanswered port is tried again
GEN_EVERY_S = 1.9       # the board hears a running speed this often
CALM_EVERY_S = 10.0     # and anything else this often
RESTATE_S = 30.0        # and everything again, changed or not
BEST_MIN_TOKENS = 32    # a shorter answer's speed is noise
NAME_MAX, SRC_MAX, QUANT_MAX = 40, 12, 12

# Straight to the machine named, never through a proxy: these are LAN calls.
_OPENER = urllib.request.build_opener(urllib.request.ProxyHandler({}))


def _get(url, timeout=0.8):
    """The body as text, or None. Bounded, and never raises."""
    try:
        with _OPENER.open(url, timeout=timeout) as r:
            return r.read(2_000_000).decode("utf-8", "replace")
    except Exception:
        return None


def _get_json(url):
    raw = _get(url)
    if raw is None:
        return None
    try:
        return json.loads(raw)
    except ValueError:
        return None


def _num(v, default=0.0):
    if isinstance(v, bool) or not isinstance(v, (int, float)) or v != v:
        return default
    return v


def pretty_name(raw):
    """"huihui_ai/qwen3.8:27b-q4" -> "qwen3.8 27b-q4"; a path to its file."""
    if not isinstance(raw, str):
        return ""
    s = re.split(r"[\\/]", raw.strip())[-1]
    s = re.sub(r"\.gguf$", "", s, flags=re.I)
    s = re.sub(r":latest$", "", s).replace(":", " ")
    s = "".join(c if 32 <= ord(c) < 127 and c not in '"\\' else "?" for c in s)
    return s[:NAME_MAX]


class Reading:
    """One server, as it is now. busy is None when the server will not say."""

    def __init__(self, src):
        self.src = src
        self.model = self.quant = self.params = ""
        self.loaded = 0             # models in memory
        self.installed = -1         # models it could load, -1 unknown
        self.busy = None
        self.waking = False         # a model is on its way into memory
        self.tps = -1.0             # now, or the last answer's
        self.ctx = 0
        self.on_gpu = -1            # percent of the model on the card
        self.size = 0               # bytes the model takes
        self.expires = None         # epoch, None unknown or never
        self.tokens = 0             # finished since the last look
        self.done = []              # (model, tokens, tps) of finished answers


# --- Ollama -----------------------------------------------------------------

_RUN = re.compile(r"n_gen\s*=\s*(\d+),\s*tg\s*=\s*([\d.]+) t/s"
                  r"(?:,\s*tg_3s\s*=\s*([\d.]+))?")
_END = re.compile(r"\|\s+eval time\s*=\s*[\d.]+ ms /\s*(\d+) tokens"
                  r".*?([\d.]+) tokens per second")
_OWN = re.compile(r'"/api/(ps|tags)"')


def ollama_log():
    if sys.platform == "win32":
        base = os.environ.get("LOCALAPPDATA")
        return os.path.join(base, "Ollama", "server.log") if base else None
    return os.path.join(os.path.expanduser("~"), ".ollama", "logs", "server.log")


class LogTail:
    """New lines of a growing file, and what they say about speed."""

    def __init__(self, path, back=64 * 1024):
        self.path, self.back = path, back
        self.pos = None
        self.part = b""
        self.busy = False
        self.tps = -1.0
        self.finished = []          # (tokens, tps) since taken
        self.running = 0
        self.waking = 0.0           # when a model began to load, 0 none

    def read(self):
        """True when something other than our own question was logged."""
        try:
            size = os.path.getsize(self.path)
        except OSError:
            self.pos, self.part, self.busy = None, b"", False
            return False
        first = self.pos is None
        if first:
            self.pos = max(0, size - self.back)
        elif size < self.pos:       # a new log: start over
            self.pos, self.part, self.busy = 0, b"", False
        if size == self.pos:
            return first
        try:
            with open(self.path, "rb") as f:
                f.seek(self.pos)
                blob = f.read(4_000_000)
        except OSError:
            return False
        self.pos += len(blob)
        lines = (self.part + blob).split(b"\n")
        self.part = lines.pop()[-4096:]
        news = first
        for raw in lines:
            line = raw.decode("utf-8", "replace")
            if not _OWN.search(line) and line.strip():
                news = True
            self._line(line)
        if first:                   # history: a speed, but not today's work
            self.finished = []
            self.waking = 0.0
        return news

    def _line(self, line):
        if line.startswith("slot"):
            m = _RUN.search(line)
            if m:
                self.busy = True
                self.running = int(m.group(1))
                self.tps = float(m.group(3) or m.group(2))
                return
            m = _END.search(line)
            if m:
                n, tps = int(m.group(1)), float(m.group(2))
                self.finished.append((n, tps))
                self.running = 0
                if n >= 2:
                    self.tps = tps
                return
            if "processing task" in line:
                self.busy = True
            elif "stop processing" in line:
                self.busy, self.running = False, 0
        elif "all slots are idle" in line:
            self.busy, self.running, self.waking = False, 0, 0.0
        elif 'msg="starting llama-server"' in line:
            self.busy, self.running, self.waking = False, 0, time.monotonic()


def _epoch(s):
    """An RFC 3339 stamp as an epoch. Ollama writes nanoseconds, which
    fromisoformat refuses before Python 3.11."""
    if not isinstance(s, str):
        return None
    s = re.sub(r"(\.\d{1,6})\d*", r"\1", s.replace("Z", "+00:00"))
    s = re.sub(r"\.(\d{1,5})(?=[+-]|$)", lambda m: "." + m.group(1).ljust(6, "0"), s)
    try:
        return datetime.fromisoformat(s).timestamp()
    except (ValueError, OverflowError, OSError):
        return None


class Ollama:
    name = "Ollama"

    def __init__(self, base, log=None):
        self.base = base
        self.log = LogTail(log) if log else None
        self.next_ps = self.next_tags = 0.0
        self.ps = None
        self.installed = -1
        self.moved = None           # busy, by the expiry stamp alone
        self.last_exp = None

    def poll(self, now):
        news = self.log.read() if self.log else True
        has_log = self.log is not None and self.log.pos is not None
        if news or now >= self.next_ps:
            d = _get_json(self.base + "/api/ps")
            if not isinstance(d, dict) or not isinstance(d.get("models"), list):
                self.ps = None
                return None
            self.ps = [m for m in d["models"] if isinstance(m, dict)]
            quiet = has_log and all(m.get("runner") == "llamacpp" for m in self.ps)
            # Every question is a line in Ollama's own log, so with that log
            # to read it is asked seldom, and at once when something happens.
            self.next_ps = now + (30 if quiet else 4 if self.ps else 10)
            # While a request runs, the unload time is put off on every look.
            exp = [_epoch(m.get("expires_at")) for m in self.ps]
            exp = max((e for e in exp if e), default=None)
            self.moved = (exp is not None and self.last_exp is not None
                          and exp - self.last_exp > 0.5)
            self.last_exp = exp
            if exp is not None:     # look again as it unloads
                self.next_ps = min(self.next_ps, now + max(2, exp - time.time() + 1))
        if self.ps is None:
            return None
        if now >= self.next_tags:
            self.next_tags = now + 300
            t = _get_json(self.base + "/api/tags")
            if isinstance(t, dict) and isinstance(t.get("models"), list):
                self.installed = len(t["models"])
        r = Reading(self.name)
        r.installed = self.installed
        r.loaded = len(self.ps)
        r.busy = False
        if self.ps:
            m = max(self.ps, key=lambda x: _epoch(x.get("expires_at")) or 0)
            det = m.get("details") if isinstance(m.get("details"), dict) else {}
            r.model = pretty_name(m.get("name"))
            r.quant = str(det.get("quantization_level") or "")
            r.params = str(det.get("parameter_size") or "")
            r.size = int(_num(m.get("size")))
            r.ctx = int(_num(m.get("context_length")))
            if r.size > 0:
                r.on_gpu = round(100 * min(1, _num(m.get("size_vram")) / r.size))
            exp = _epoch(m.get("expires_at"))
            r.expires = exp if exp and exp - time.time() < 86400 * 2 else None
            llama = m.get("runner") in (None, "llamacpp")
            r.busy = self.log.busy if has_log and llama else bool(self.moved)
        if self.log:
            r.tps = self.log.tps if r.loaded else -1
            r.tokens = self.log.running
            r.done = [(r.model, n, t) for n, t in self.log.finished]
            self.log.finished = []
            r.waking = bool(not r.loaded and self.log.waking and now - self.log.waking < 180)
        return r


# --- LM Studio --------------------------------------------------------------

class LMStudio:
    name = "LM Studio"

    def __init__(self, base):
        self.base = base
        self.next = 0.0
        self.last = None

    def poll(self, now):
        if now < self.next:
            return self.last
        self.next = now + 6
        self.last = self._read()
        return self.last

    def _read(self):
        d = _get_json(self.base + "/api/v1/models")
        rows = d.get("models") if isinstance(d, dict) else None
        r = Reading(self.name)
        if isinstance(rows, list) and all(
                isinstance(m, dict) and "loaded_instances" in m for m in rows):
            live = [m for m in rows if m["loaded_instances"]]
            r.installed, r.loaded = len(rows), len(live)
            if live:
                m = live[0]
                q = m.get("quantization")
                r.model = pretty_name(m.get("display_name") or m.get("key"))
                r.quant = str((q or {}).get("name") or "") if isinstance(q, dict) else ""
                r.params = str(m.get("params_string") or "")
                r.size = int(_num(m.get("size_bytes")))
                inst = m["loaded_instances"][0]
                conf = inst.get("config") if isinstance(inst, dict) else None
                if isinstance(conf, dict):
                    r.ctx = int(_num(conf.get("context_length")))
            return r
        d = _get_json(self.base + "/api/v0/models")
        rows = d.get("data") if isinstance(d, dict) else None
        if not isinstance(rows, list) or not all(
                isinstance(m, dict) and "state" in m for m in rows):
            return None
        live = [m for m in rows if m["state"] == "loaded"]
        r.installed, r.loaded = len(rows), len(live)
        if live:
            r.model = pretty_name(live[0].get("id"))
            r.quant = str(live[0].get("quantization") or "")
            r.ctx = int(_num(live[0].get("loaded_context_length")))
        return r


# --- a counter that only climbs, as a speed ---------------------------------

class Rate:
    def __init__(self):
        self.t = self.n = None
        self.tps = -1.0

    def feed(self, now, n):
        if self.n is not None and n > self.n and now > self.t:
            self.tps = (n - self.n) / (now - self.t)
        self.t, self.n = now, n
        return self.tps


# --- llama.cpp --------------------------------------------------------------

class LlamaCpp:
    name = "llama.cpp"

    def __init__(self, base):
        self.base = base
        self.next_props = 0.0
        self.props = None
        self.rate = Rate()
        self.count = 0

    def poll(self, now):
        if self.props is None or now >= self.next_props:
            self.next_props = now + 30
            p = _get_json(self.base + "/props")
            self.props = p if isinstance(p, dict) and (
                "default_generation_settings" in p or "model_path" in p) else None
        if self.props is None:
            return None
        r = Reading(self.name)
        r.model = pretty_name(self.props.get("model_alias")
                              or self.props.get("model_path"))
        r.loaded = 1
        gen = self.props.get("default_generation_settings")
        if isinstance(gen, dict):
            r.ctx = int(_num(gen.get("n_ctx")))
        slots = _get_json(self.base + "/slots")
        if isinstance(slots, list):
            live = [s for s in slots if isinstance(s, dict) and s.get("is_processing")]
            r.busy = bool(live)
            n = 0
            for s in live:
                tok = s.get("next_token")
                tok = tok[0] if isinstance(tok, list) and tok else tok
                n += int(_num(tok.get("n_decoded"))) if isinstance(tok, dict) else 0
            if live:
                r.tps = self.rate.feed(now, n)
                r.tokens = self.count = n
            else:
                r.tps = self.rate.tps
                self.rate.t = self.rate.n = None
                if self.count:      # as far as the last look saw it
                    r.done = [(r.model, self.count, r.tps)]
                    self.count = 0
        elif _get(self.base + "/health") is None:
            self.props = None
            return None
        return r


# --- KoboldCpp --------------------------------------------------------------

class Kobold:
    name = "KoboldCpp"

    def __init__(self, base):
        self.base = base
        self.gens = None
        self.model = ""
        self.ctx = 0
        self.next_model = 0.0

    def poll(self, now):
        p = _get_json(self.base + "/api/extra/perf")
        if not isinstance(p, dict) or "last_token_count" not in p:
            self.gens = None
            return None
        if now >= self.next_model:
            self.next_model = now + 30
            m = _get_json(self.base + "/api/v1/model")
            self.model = pretty_name(m.get("result")) if isinstance(m, dict) else ""
            c = _get_json(self.base + "/api/extra/true_max_context_length")
            self.ctx = int(_num(c.get("value"))) if isinstance(c, dict) else 0
        r = Reading(self.name)
        r.model, r.ctx = self.model, self.ctx
        r.loaded = 0 if self.model in ("", "inactive") else 1
        r.busy = p.get("idle") == 0
        gens, n = int(_num(p.get("total_gens"))), int(_num(p.get("last_token_count")))
        if gens > 0:
            r.tps = float(_num(p.get("last_eval_speed"), -1.0))
        if self.gens is not None and gens > self.gens and n > 0:
            r.done = [(r.model, n, r.tps)]
        self.gens = gens
        return r


# --- vLLM -------------------------------------------------------------------

class VLLM:
    name = "vLLM"

    def __init__(self, base):
        self.base = base
        self.rate = Rate()
        self.seen = None

    def poll(self, now):
        text = _get(self.base + "/metrics")
        if text is None or "vllm:" not in text:
            self.seen = None
            return None
        run = tok = 0.0
        r = Reading(self.name)
        for line in text.splitlines():
            m = re.match(r"(vllm:[a-z_]+)(\{[^}]*\})?\s+([\d.eE+]+)\s*$", line)
            if not m:
                continue
            if m.group(1) == "vllm:num_requests_running":
                run += float(m.group(3))
                name = re.search(r'model_name="([^"]*)"', m.group(2) or "")
                r.model = pretty_name(name.group(1)) if name else r.model
            elif m.group(1) in ("vllm:generation_tokens_total", "vllm:generation_tokens"):
                tok += float(m.group(3))
        r.loaded, r.busy = 1, run > 0
        r.tps = self.rate.feed(now, tok)
        if self.seen is not None and tok > self.seen:
            r.done = [(r.model, int(tok - self.seen), 0)]
        self.seen = tok
        return r


# --- the graphics card ------------------------------------------------------

class _Mem(ctypes.Structure):
    _fields_ = [(k, ctypes.c_ulonglong) for k in ("total", "free", "used")]


class _Util(ctypes.Structure):
    _fields_ = [(k, ctypes.c_uint) for k in ("gpu", "memory")]


class Gpu:
    """used and total bytes, busy percent, degrees, watts; None unknown.

    Asked only while a model server is running: a laptop's second graphics
    card would otherwise be kept awake for a page nobody is looking at."""

    def __init__(self):
        self.nv = None
        self.tried = False
        self.next = 0.0
        self.last = None

    def read(self, now):
        if now < self.next:
            return self.last
        try:
            self.last = self._nvidia() or self._other()
        except Exception:
            self.last = None
        self.next = now + (4 if sys.platform == "darwin" else 1.5)
        return self.last

    def _nvidia(self):
        if not self.tried:
            self.tried = True
            for name in (("nvml.dll",) if sys.platform == "win32"
                         else ("libnvidia-ml.so.1",) if sys.platform.startswith("linux") else ()):
                try:
                    if sys.platform == "win32":
                        root = os.environ.get("SystemRoot") or "C:\\Windows"
                        name = os.path.join(root, "System32", name)
                    lib = ctypes.CDLL(name)
                    if lib.nvmlInit_v2() == 0:
                        self.nv = lib
                except (OSError, AttributeError):
                    pass
        if self.nv is None:
            return None
        n = ctypes.c_uint()
        if self.nv.nvmlDeviceGetCount_v2(ctypes.byref(n)) != 0:
            return None
        used = total = watts = 0
        util = temp = None
        for i in range(n.value):
            h = ctypes.c_void_p()
            if self.nv.nvmlDeviceGetHandleByIndex_v2(i, ctypes.byref(h)) != 0:
                continue
            m, u, t, w = _Mem(), _Util(), ctypes.c_uint(), ctypes.c_uint()
            if self.nv.nvmlDeviceGetMemoryInfo(h, ctypes.byref(m)) == 0:
                used, total = used + m.used, total + m.total
            if self.nv.nvmlDeviceGetUtilizationRates(h, ctypes.byref(u)) == 0:
                util = max(util or 0, u.gpu)
            if self.nv.nvmlDeviceGetTemperature(h, 0, ctypes.byref(t)) == 0:
                temp = max(temp or 0, t.value)
            if self.nv.nvmlDeviceGetPowerUsage(h, ctypes.byref(w)) == 0:
                watts += w.value // 1000
        return (used, total, util, temp, watts or None) if total else None

    def _other(self):
        if sys.platform == "darwin":
            out = subprocess.run(["/usr/sbin/ioreg", "-r", "-c", "IOAccelerator", "-d", "1", "-w", "0"],
                                 capture_output=True, timeout=5).stdout.decode("utf-8", "replace")
            total = os.sysconf("SC_PAGE_SIZE") * os.sysconf("SC_PHYS_PAGES")
            u = [int(x) for x in re.findall(r'"Device Utilization %"=(\d+)', out)]
            m = [int(x) for x in re.findall(r'"In use system memory"=(\d+)', out)]
            return (max(m), total, max(u) if u else None, None, None) if m else None
        if sys.platform.startswith("linux"):        # AMD
            def num(p):
                with open(p, encoding="ascii") as f:
                    return int(f.read())
            for d in glob.glob("/sys/class/drm/card*/device"):
                try:
                    return (num(d + "/mem_info_vram_used"), num(d + "/mem_info_vram_total"),
                            num(d + "/gpu_busy_percent"), None, None)
                except (OSError, ValueError):
                    continue
        return None


# --- all of it together -----------------------------------------------------

PORTS = ((11434, Ollama), (1234, LMStudio), (8080, LlamaCpp), (5001, Kobold), (8000, VLLM))


def _ollama_base():
    h = (os.environ.get("OLLAMA_HOST") or "").strip()
    u = urllib.parse.urlsplit(h if "://" in h else "http://" + h) if h else None
    try:
        host, port = (u.hostname or "127.0.0.1", u.port or 11434) if u else ("127.0.0.1", 11434)
    except ValueError:
        host, port = "127.0.0.1", 11434
    if host in ("0.0.0.0", "::", "localhost"):      # what it listens on
        host = "127.0.0.1"
    return f"{u.scheme if u else 'http'}://{'[' + host + ']' if ':' in host else host}:{port}"


def read_config(home):
    try:
        with open(os.path.join(home, CONFIG), encoding="utf-8") as f:
            d = json.load(f)
    except (OSError, ValueError):
        return [], False
    if not isinstance(d, dict):
        return [], False
    out = []
    for s in d.get("servers") if isinstance(d.get("servers"), list) else []:
        if isinstance(s, str) and re.match(r"https?://[^/\s]+", s):
            out.append(s.rstrip("/"))
    return out[:8], d.get("off") is True


class Watch:
    """The thread that looks, and the message it has ready."""

    def __init__(self, home, sources=None, gpu=None, wall=time.time):
        self.home, self.wall = home, wall
        self._given = sources
        self.gpu = gpu or Gpu()
        self.found = {}             # key -> source that answered
        self.retry = {}
        self.lock = threading.Lock()
        self._msg = None
        self._wanted = 0.0
        self.stats = self._load()
        self._nap = threading.Event()   # never set: a sleep of its own

    # What a day's work came to survives a restart of this program.
    def _load(self):
        try:
            with open(os.path.join(self.home, STATS), encoding="utf-8") as f:
                d = json.load(f)
            return {"day": str(d["day"]), "tokens": max(0, int(d["tokens"])),
                    "best": {str(k)[:NAME_MAX]: float(v) for k, v in list(d["best"].items())[:200]}}
        except Exception:
            return {"day": "", "tokens": 0, "best": {}}

    def _save(self):
        path = os.path.join(self.home, STATS)
        try:
            with open(path + ".tmp", "w", encoding="utf-8") as f:
                json.dump(self.stats, f)
            os.replace(path + ".tmp", path)
        except OSError:
            pass

    def _sources(self):
        if self._given is not None:
            return self._given
        extra, off = read_config(self.home)
        if off:
            return []
        out = []
        for port, kind in PORTS:
            if kind is Ollama:
                b = _ollama_base()
                local = urllib.parse.urlsplit(b).hostname in ("127.0.0.1", "::1")
                out.append((b, lambda b=b, l=local: Ollama(b, ollama_log() if l else None)))
            else:
                b = f"http://127.0.0.1:{port}"
                out.append((b, lambda b=b, k=kind: k(b)))
        for b in extra:
            for _, kind in PORTS:
                out.append((f"{b} {kind.name}", lambda b=b, k=kind: k(b)))
        return out

    def look(self, now):
        """One turn: ask everything that is due, and make the message."""
        reads = []
        listed = self._sources()
        for key in set(self.found) - {k for k, _ in listed}:
            del self.found[key]
        for key, make in listed:
            src = self.found.get(key)
            if src is None:
                if now < self.retry.get(key, 0):
                    continue
                self.retry[key] = now + SEARCH_S
                src = make()
            r = src.poll(now)
            if r is None:
                self.found.pop(key, None)
                self.retry[key] = min(self.retry.get(key, now + SEARCH_S), now + SEARCH_S)
                continue
            self.found[key] = src
            reads.append(r)
        self._count(reads, now)
        msg = self._message(reads, self.gpu.read(now) if reads else None)
        with self.lock:
            self._msg = msg
        return msg

    def _count(self, reads, now):
        day = datetime.fromtimestamp(self.wall()).strftime("%Y-%m-%d")
        dirty = False
        if self.stats["day"] != day:
            self.stats["day"], self.stats["tokens"] = day, 0
        for r in reads:
            for model, n, tps in r.done:
                self.stats["tokens"] += n
                dirty = True
                if n >= BEST_MIN_TOKENS and model and tps > self.stats["best"].get(model, 0):
                    self.stats["best"][model] = round(tps, 1)
        if dirty:
            self._save()

    def _message(self, reads, gpu):
        out = {"t": "local", "v": PROTO_VERSION, "st": "none"}
        if not reads:
            return out
        r = max(reads, key=lambda r: (bool(r.busy), r.loaded > 0, r.waking))
        out["st"] = "gen" if r.busy and r.loaded else "load" if r.loaded else "wake" if r.waking else "empty"
        out["src"] = r.src[:SRC_MAX]
        out["td"] = min(self.stats["tokens"] + sum(x.tokens for x in reads if x.busy), 10**9)
        if r.loaded:
            out["m"] = r.model or "A model"
            if r.params:
                out["p"] = pretty_name(r.params)[:8]
            if r.quant:
                out["q"] = pretty_name(r.quant)[:QUANT_MAX]
            out["more"] = min(sum(x.loaded for x in reads) - 1, 99)
            if r.tps > 0:
                out["tps"] = round(min(r.tps, 99999), 1)
            best = self.stats["best"].get(r.model, 0)
            if best > 0:
                out["pk"] = round(min(best, 99999), 1)
            if r.ctx > 0:
                out["cx"] = min(r.ctx, 99_999_999)
            if r.on_gpu >= 0:
                out["og"] = r.on_gpu
            if r.size > 0:
                out["sz"] = r.size >> 20
            if r.expires is not None and not r.busy:
                out["un"] = max(0, int(r.expires - self.wall()))
        elif r.installed >= 0:
            out["n"] = min(r.installed, 999)
        if gpu:
            used, total, util, temp, watts = gpu
            out["vu"], out["vt"] = used >> 20, total >> 20
            if sys.platform == "darwin":
                out["um"] = 1       # one memory for everything
            for k, v in (("gu", util), ("gt", temp), ("gw", watts)):
                if v is not None:
                    out[k] = int(v)
        return out

    def message(self):
        """The latest, for the serial loop. Asking is what keeps it looking."""
        self._wanted = time.monotonic()
        with self.lock:
            return dict(self._msg) if self._msg else None

    def start(self):
        threading.Thread(target=self._run, name="local-models", daemon=True).start()

    def _run(self):
        while True:
            # Nobody asking means no board that shows it: then look at nothing.
            if time.monotonic() - self._wanted < 15:
                try:
                    self.look(time.monotonic())
                except Exception as e:      # the type only: no server's words
                    print(f"[local] could not look: {type(e).__name__}", file=sys.stderr)
                    self._nap.wait(30)
            self._nap.wait(TICK_S)


class Sender:
    """Decides when the board needs to hear it. One per connection."""

    def __init__(self, watch, now=time.monotonic):
        self.watch, self.now = watch, now
        self.last, self.at = None, 0.0

    def due(self):
        m = self.watch.message()
        if m is None:
            return None
        t = self.now()
        since = t - self.at
        if self.last is not None:
            def key(d):             # the board counts "un" down by itself
                return {k: v for k, v in d.items() if k != "un"}
            same = key(m) == key(self.last)
            put_off = m.get("un", 0) > self.last.get("un", 0) - since + 5
            urgent = m["st"] != self.last["st"] or m.get("m") != self.last.get("m")
            wait = (0 if urgent else GEN_EVERY_S if m["st"] == "gen" else CALM_EVERY_S)
            if since < (RESTATE_S if same and not put_off else wait):
                return None
        self.last, self.at = m, t
        return m
