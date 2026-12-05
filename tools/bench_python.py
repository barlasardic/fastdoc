#!/usr/bin/python3
"""Python sürümü (fastdoc.py) için ölçüm aracı; tools/bench.cpp ile aynı senaryolar.

    python3 tools/bench_python.py dosya.pdf

fastdoc.py değiştirilmez: modül içe aktarılır, PageView.do_draw sarmalanarak
çizimin bittiği an kaydedilir (Python sürümü render'ı çizim sırasında yapar).
"""
import importlib.util
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("fastdoc", os.path.join(HERE, "..", "fastdoc.py"))
fd = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fd)
GLib, Gtk = fd.GLib, fd.Gtk

state = {"draws": 0, "last_tick": None, "stall": 0.0}


class BenchPageView(fd.PageView):
    # PyGObject sanal fonksiyonları sınıf tanımında bağlar; bu yüzden alt sınıf.
    def do_draw(self, cr):
        r = super().do_draw(cr)
        if self.doc:
            state["draws"] += 1
        return r


fd.PageView = BenchPageView  # FastDoc.__init__ modüldeki adı kullanır


def status(key):
    with open("/proc/self/status") as f:
        for line in f:
            if line.startswith(key):
                return " ".join(line[len(key):].split())
    return ""


def mem():
    """RSS, anonim (özel) bellek ve PSS, kB."""
    pss = ""
    with open("/proc/self/smaps_rollup") as f:
        for line in f:
            if line.startswith("Pss:"):
                pss = line.split()[1]
    k = lambda key: status(key).replace(" kB", "")
    return f"rss={k('VmRSS:')} anon={k('RssAnon:')} pss={pss} hwm={k('VmHWM:')}"


def now():
    return time.perf_counter() * 1000


def probe():
    t = now()
    if state["last_tick"] is not None:
        state["stall"] = max(state["stall"], t - state["last_tick"])
    state["last_tick"] = t
    return True


def reset_stall():
    state["stall"], state["last_tick"] = 0.0, now()


def wait_drawn(view, then):
    """Eylemden sonraki ilk tam çizim bitince 'then' çağrılır."""
    start = state["draws"]
    view.queue_draw()

    def check():
        if state["draws"] > start:
            then()
            return False
        return True

    GLib.timeout_add(1, check)


def after(ms, f):
    GLib.timeout_add(ms, lambda: (f(), False)[1])


def main():
    path = sys.argv[1]
    win = fd.FastDoc()
    win.show_all()
    view = win.view
    GLib.timeout_add(1, probe)
    t_open = now()
    lat, stalls = [], []

    def finish():
        print(f"traverse_max_stall_ms {state['stall']:.1f}")
        print(f"mem_end_kb {mem()}", flush=True)
        Gtk.main_quit()

    def traverse(k):
        if k == 0:
            reset_stall()
        if k >= len(view.sizes):
            finish()
            return
        view.goto(k)
        wait_drawn(view, lambda: traverse(k + 1))

    def zoom(i):
        if i == 0:
            reset_stall()
        if i < 4:
            view.set_zoom(view.zoom * 1.25)
            after(50, lambda: zoom(i + 1))
            return
        t = now()

        def done():
            print(f"zoom_settle_ms {now() - t:.1f} zoom_max_stall_ms {state['stall']:.1f}")
            view.fit_width()
            wait_drawn(view, lambda: after(300, lambda: traverse(0)))

        wait_drawn(view, done)

    def rapid(i):
        if i == 0:
            reset_stall()
            view.goto(30)
        if i < 10:
            view.goto(view.cur + 1)
            after(40, lambda: rapid(i + 1))
            return
        t = now()

        def done():
            print(f"rapid_last_settle_ms {now() - t:.1f} rapid_max_stall_ms {state['stall']:.1f}")
            after(300, lambda: zoom(0))

        wait_drawn(view, done)

    def flip(k):
        last = min(20, len(view.sizes) - 1)
        if k > last:
            s = sorted(lat)
            st = max(stalls) if stalls else 0
            print(f"flip_n {len(s)} flip_median_ms {s[len(s) // 2]:.1f} flip_max_ms {s[-1]:.1f} flip_max_stall_ms {st:.1f}")
            after(300, lambda: rapid(0))
            return
        reset_stall()
        t = now()
        view.goto(k)

        def done():
            lat.append(now() - t)
            stalls.append(state["stall"])
            after(300, lambda: flip(k + 1))

        wait_drawn(view, done)

    def opened():
        print(f"open_to_first_page_ms {now() - t_open:.1f}")
        t0 = os.environ.get("FASTDOC_T0")
        if t0:
            print(f"exec_to_first_page_ms {int(time.time() * 1000) - int(t0)}")
        print(f"pages {len(view.sizes)}")
        after(500, lambda: (print(f"mem_after_open_kb {mem()}"), flip(1)))

    def load():
        win.load(path)
        wait_drawn(view, opened)
        return False

    GLib.idle_add(load)  # fastdoc.py main() ile aynı
    Gtk.main()


if __name__ == "__main__":
    main()
