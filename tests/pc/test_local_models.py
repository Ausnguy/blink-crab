"""pc/local_models.py against pretend servers. Nothing here runs a model."""
import http.server
import json
import threading
import time

import pytest

from pc import local_models as lm
from pc import protocol
from pc.bridge import Bridge

LOG = """[GIN] 2026/12/23 - 16:05:20 | 200 | 0s | 127.0.0.1 | GET "/api/ps"
slot launch_slot_: id  0 | task 0 | processing task, is_child = 0
slot print_timing: id  0 | task 0 | n_gen =    226, tg =  75.00 t/s, tg_3s =  75.33 t/s
"""
END = """slot print_timing: id  0 | task 0 | prompt eval time =    4020.64 ms /    28 tokens (  143.59 ms per token,     6.96 tokens per second)
slot print_timing: id  0 | task 0 |        eval time =    6491.27 ms /   500 tokens (   13.01 ms per token,    76.87 tokens per second)
slot      release: id  0 | task 0 | stop processing: n_tokens = 527, truncated = 0
"""


@pytest.fixture
def server():
    pages = {}

    class H(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            body = pages.get(self.path)
            self.send_response(404 if body is None else 200)
            self.end_headers()
            if body is not None:
                self.wfile.write((body if isinstance(body, str) else json.dumps(body)).encode())

        def log_message(self, *a):
            pass
    s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H)
    threading.Thread(target=s.serve_forever, daemon=True).start()
    yield f"http://127.0.0.1:{s.server_port}", pages
    s.shutdown()
    s.server_close()


class NoGpu:
    def read(self, now):
        return None


def watch(tmp_path, *srcs, gpu=None):
    return lm.Watch(str(tmp_path), sources=[(str(i), lambda s=s: s) for i, s in enumerate(srcs)],
                    gpu=gpu or NoGpu())


def ps(**kw):
    m = {"name": "qwen:7b", "size": 100 << 20, "size_vram": 71 << 20, "context_length": 16384,
         "runner": "llamacpp", "expires_at": "2026-12-23T16:06:28.0257267-06:00",
         "details": {"parameter_size": "8.3B", "quantization_level": "Q4_K_M"}}
    m.update(kw)
    return {"models": [m]}


def test_ollama_from_its_log(server, tmp_path):
    base, pages = server
    log = tmp_path / "server.log"
    log.write_text("")
    pages["/api/ps"], pages["/api/tags"] = {"models": []}, {"models": [{}, {}]}
    w = watch(tmp_path, lm.Ollama(base, str(log)))
    m = w.look(100)
    assert (m["st"], m["n"], m["td"]) == ("empty", 2, 0)
    log.write_text('time=x msg="starting llama-server" cmd=y\n')
    assert w.look(time.monotonic())["st"] == "wake"
    log.write_text("")
    w.look(100)
    pages["/api/ps"] = ps()
    log.write_text(LOG)
    m = w.look(102)
    assert (m["st"], m["m"], m["tps"], m["og"], m["td"]) == ("gen", "qwen 7b", 75.3, 71, 226)
    log.write_text(LOG + END)
    m = w.look(104)
    assert (m["st"], m["tps"], m["pk"], m["td"]) == ("load", 76.9, 76.9, 500)
    # a restart keeps the day's count and the best
    m = watch(tmp_path, lm.Ollama(base, str(log))).look(200)
    assert (m["td"], m["pk"]) == (500, 76.9)


def test_ollama_without_a_log_goes_by_the_expiry(server, tmp_path):
    base, pages = server
    o = lm.Ollama(base, None)
    pages["/api/ps"] = ps(expires_at="2026-12-23T16:06:28.02-06:00")
    assert o.poll(0).busy is False
    pages["/api/ps"] = ps(expires_at="2026-12-23T16:06:32.02-06:00")
    assert o.poll(10).busy is True
    assert o.poll(20).busy is False


def test_a_log_that_starts_over_and_a_half_line(tmp_path):
    p = tmp_path / "l"
    p.write_text(LOG)
    t = lm.LogTail(str(p))
    assert t.read() and t.busy
    p.write_bytes(b"slot print_timing: id 0 | task 0 |  eval time = 1.0 ms / 50 tok")
    t.read()
    assert not t.busy and t.finished == []
    with open(p, "ab") as f:
        f.write(b"ens ( 1 ms per token, 40.5 tokens per second)\n")
    t.read()
    assert t.finished == [(50, 40.5)]


def test_our_own_question_is_not_news(tmp_path):
    p = tmp_path / "l"
    p.write_text("x\n")
    t = lm.LogTail(str(p))
    t.read()
    with open(p, "a") as f:
        f.write('[GIN] 200 | GET      "/api/ps"\n')
    assert t.read() is False


def test_lm_studio_new_and_old(server, tmp_path):
    base, pages = server
    pages["/api/v1/models"] = {"models": [
        {"key": "a/b", "display_name": "Gemma 4", "quantization": {"name": "Q4_K_M"}, "params_string": "26B",
         "size_bytes": 5 << 30, "loaded_instances": [{"id": "x", "config": {"context_length": 4096}}]},
        {"key": "c", "loaded_instances": []}]}
    m = watch(tmp_path, lm.LMStudio(base)).look(100)
    assert (m["st"], m["m"], m["q"], m["cx"], m["sz"]) == ("load", "Gemma 4", "Q4_K_M", 4096, 5120)
    del pages["/api/v1/models"]
    pages["/api/v0/models"] = {"data": [{"id": "p/q-7b", "state": "loaded", "quantization": "Q8_0"}]}
    assert watch(tmp_path, lm.LMStudio(base)).look(100)["m"] == "q-7b"


@pytest.mark.parametrize("wrap", [lambda t: t, lambda t: [t]])
def test_llama_cpp(server, tmp_path, wrap):
    base, pages = server
    pages["/props"] = {"model_path": "/m/Tiny-1B.gguf", "default_generation_settings": {"n_ctx": 8192}}
    s = {"id": 0, "is_processing": True, "next_token": wrap({"n_decoded": 10})}
    pages["/slots"] = [s]
    w = watch(tmp_path, lm.LlamaCpp(base))
    assert w.look(100)["st"] == "gen"
    s["next_token"] = wrap({"n_decoded": 90})
    m = w.look(102)
    assert (m["m"], m["tps"], m["cx"], m["td"]) == ("Tiny-1B", 40.0, 8192, 90)
    s["is_processing"] = False
    m = w.look(104)
    assert (m["st"], m["tps"], m["td"], m["pk"]) == ("load", 40.0, 90, 40.0)


def test_koboldcpp(server, tmp_path):
    base, pages = server
    p = pages["/api/extra/perf"] = {"last_token_count": 0, "last_eval_speed": 0, "total_gens": 0, "idle": 1}
    pages["/api/v1/model"] = {"result": "koboldcpp/Rocinante-12B"}
    pages["/api/extra/true_max_context_length"] = {"value": 8192}
    w = watch(tmp_path, lm.Kobold(base))
    assert w.look(100)["st"] == "load"
    p["idle"] = 0
    assert w.look(102)["st"] == "gen"
    p.update(idle=1, last_token_count=120, last_eval_speed=33.33, total_gens=1)
    m = w.look(104)
    assert (m["m"], m["tps"], m["td"], m["cx"]) == ("Rocinante-12B", 33.3, 120, 8192)


def test_vllm(server, tmp_path):
    base, pages = server

    def text(run, tok):
        return (f'vllm:num_requests_running{{engine="0",model_name="o/Mist"}} {run}\n'
                f'vllm:generation_tokens_total{{engine="0",model_name="o/Mist"}} {tok}\n')
    pages["/metrics"] = text("1.0", "1000.0")
    w = watch(tmp_path, lm.VLLM(base))
    w.look(100)
    pages["/metrics"] = text("1.0", "1.4e+03")
    m = w.look(102)
    assert (m["st"], m["m"], m["tps"], m["td"]) == ("gen", "Mist", 200.0, 400)


def test_somebody_elses_server_is_not_a_model_server(server, tmp_path):
    base, pages = server
    for p in ("/props", "/slots", "/metrics", "/api/ps", "/api/v1/models", "/api/v0/models", "/api/extra/perf"):
        for body in ("<html>hi</html>", [], {}, "null", {"models": 3, "data": "x"}, {"models": [1]}):
            pages[p] = body
            for kind in (lm.Ollama, lm.LMStudio, lm.LlamaCpp, lm.Kobold, lm.VLLM):
                r = kind(base).poll(0)
                assert r is None or r.loaded == 0


def test_nothing_running_and_a_server_that_goes(server, tmp_path):
    base, pages = server
    w = watch(tmp_path, lm.Ollama(base, None))
    assert w.look(100) == {"t": "local", "v": protocol.VERSION, "st": "none"}
    pages["/api/ps"] = {"models": []}
    assert w.look(130)["st"] == "none"      # not asked again yet
    assert w.look(161)["st"] == "empty"
    del pages["/api/ps"]
    assert w.look(300)["st"] == "none"


def test_the_widest_line_fits_the_board(tmp_path):
    r = lm.Reading("LM Studio 12345")
    r.model, r.params, r.quant = "m" * 40, "p" * 8, "q" * 12
    r.loaded, r.busy, r.tps, r.ctx, r.on_gpu, r.size = 99, False, 99999.9, 10**12, 100, 2**60
    r.expires, r.tokens = time.time() + 172000, 10**12
    w = watch(tmp_path)
    w.stats = {"day": "", "tokens": 10**12, "best": {r.model: 99999.9}}
    raw, why = protocol.encode_checked(w._message([r], (2**60, 2**60, 100, 100, 99999)))
    assert why is None and len(raw) < 400
    assert protocol.redact(json.loads(raw)) == {"t": "local"}


def test_names():
    assert lm.pretty_name("hf.co/x/Qwen3-8B-GGUF:Q4_K_M") == "Qwen3-8B-GGUF Q4_K_M"
    assert lm.pretty_name("C:\\m\\tiny.gguf") == "tiny"
    assert lm.pretty_name('a"b\\né:latest') == "n?"
    assert lm.pretty_name(None) == ""


class Fixed:
    def __init__(self):
        self.m = {"t": "local", "st": "load", "m": "a", "un": 300}

    def message(self):
        return dict(self.m)


def test_the_sender_is_not_a_chatterbox():
    w, t = Fixed(), [0.0]
    s = lm.Sender(w, now=lambda: t[0])
    assert s.due() == w.m and s.due() is None
    t[0], w.m["un"] = 12, 288               # only counting down
    assert s.due() is None
    w.m["un"] = 300                         # used again
    assert s.due()["un"] == 300
    w.m["gu"], t[0] = 5, 14
    assert s.due() is None
    t[0] = 23
    assert s.due()["gu"] == 5
    w.m["st"], t[0] = "gen", 23.1
    assert s.due()["st"] == "gen"
    t[0] = 60
    assert s.due()


def test_only_a_board_with_the_page_hears_it():
    for caps, n in ((["svc"], 0), (["local"], 1)):
        sent = []
        b = Bridge(sent.append, lambda: None, board_caps_hint=caps,
                   local_models=lm.Sender(Fixed()))
        b.pump()
        assert sum(m["t"] == "local" for m in sent) == n


def test_config(tmp_path):
    (tmp_path / lm.CONFIG).write_text('{"servers": ["http://10.0.0.2:11434/", "ftp://x", 3], "off": false}')
    assert lm.read_config(str(tmp_path)) == (["http://10.0.0.2:11434"], False)
    (tmp_path / lm.CONFIG).write_text("[]")
    assert lm.read_config(str(tmp_path)) == ([], False)
    (tmp_path / lm.CONFIG).write_text('{"off": true}')
    assert lm.Watch(str(tmp_path), gpu=NoGpu()).look(0)["st"] == "none"


def test_it_looks_at_nothing_until_asked(tmp_path):
    w = watch(tmp_path)
    assert w._wanted == 0.0
    w.message()
    assert w._wanted > 0


def test_ollama_host(monkeypatch):
    for v, want in (("", "http://127.0.0.1:11434"), ("0.0.0.0", "http://127.0.0.1:11434"),
                    ("gpu.lan:9000", "http://gpu.lan:9000"), ("http://[::1]:5", "http://[::1]:5"),
                    ("x:notaport", "http://127.0.0.1:11434")):
        monkeypatch.setenv("OLLAMA_HOST", v)
        assert lm._ollama_base() == want
