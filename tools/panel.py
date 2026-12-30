"""Works a running monad-pico through its web socket, without a browser: both screens, every light, every control.

For scripts that need exact pictures and lights, such as tools/make_manual.py. To look around by hand, use tools/ui.py.
Runs on Linux and WSL, next to the program.
"""
import base64, contextlib, json, os, re, shutil, socket, struct, subprocess, tempfile, threading, time

import numpy as np

WIDTH, HEIGHT = 480, 272
TRACK_COLORS = ["#38B8FF", "#FF8838", "#A888FF", "#38E090", "#FFD038", "#FF68B0", "#5878FF", "#30E0D0"]
WHITE, RED = 8, 9  # colours of a light above the tracks, see Light in src/hal/Lights.h
OFF, DIM, BRIGHT = 0, 1, 2


def button_numbers(root):
    """The names of Button in src/core/Events.h, so that this cannot fall behind it."""
    text = open(os.path.join(root, "src/core/Events.h"), encoding="utf-8").read()
    body = re.sub(r"//.*|/\*.*?\*/", "", text[text.index("enum class Button"):].split("};")[0])
    numbers, following = {}, 0
    for name, value in re.findall(r"(\w+)\s*(?:=\s*(\w+))?\s*[,\n]", body.split("{", 1)[1] + ","):
        if value and not value.isdigit():
            continue  # Last
        following = int(value) if value else following
        numbers[name] = following
        following += 1
    for i in range(8):
        numbers[f"Track{i + 1}"] = numbers["Track1"] + i
    for i in range(4):
        numbers[f"Action{i + 1}"] = numbers["Action1"] + i
    return numbers


class Panel:
    def __init__(self, root, port):
        self.numbers = button_numbers(root)
        self.screens = [np.zeros((HEIGHT, WIDTH), np.uint16), np.zeros((HEIGHT, WIDTH), np.uint16)]
        self.state = {}
        self.changed = 0.0
        self.lock = threading.Lock()
        self.socket = socket.create_connection(("127.0.0.1", port), timeout=5)
        key = base64.b64encode(os.urandom(16)).decode()
        self.socket.sendall((f"GET /ws HTTP/1.1\r\nHost: localhost:{port}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                             f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n").encode())
        head = b""
        while b"\r\n\r\n" not in head:
            head += self.socket.recv(1)
        if b" 101 " not in head.split(b"\r\n")[0]:
            raise RuntimeError(head.decode(errors="replace"))
        self.socket.settimeout(None)
        self.reader = threading.Thread(target=self._read, daemon=True)
        self.reader.start()
        self.send("sync")

    # --- the wire

    def _exactly(self, count):
        parts = b""
        while len(parts) < count:
            got = self.socket.recv(count - len(parts))
            if not got:
                raise ConnectionError
            parts += got
        return parts

    def _read(self):
        try:
            while True:
                kind, size = self._exactly(2)
                if size == 126:
                    size = struct.unpack(">H", self._exactly(2))[0]
                elif size == 127:
                    size = struct.unpack(">Q", self._exactly(8))[0]
                data = self._exactly(size)
                with self.lock:
                    self._take(kind & 15, data)
        except (ConnectionError, OSError):
            pass

    def _take(self, kind, data):
        if kind == 2 and data[0] == 1:
            screen, x, y, w, h = struct.unpack_from("<BHHHH", data, 1)
            pixels = np.frombuffer(data, "<u2", w * h, 10).reshape(h, w)
            if not np.array_equal(self.screens[screen][y:y + h, x:x + w], pixels):
                self.screens[screen][y:y + h, x:x + w] = pixels
                self.changed = time.time()
        elif kind == 1:
            state = json.loads(data)
            if state.get("type") != "panel":
                return
            if state.get("lights") != self.state.get("lights"):
                self.changed = time.time()
            self.state = state

    def send(self, text):
        data, mask = text.encode(), os.urandom(4)
        self.socket.sendall(bytes([0x81, 0x80 | len(data)]) + mask + bytes(b ^ mask[i & 3] for i, b in enumerate(data)))

    # --- controls

    def down(self, button):
        self.send(f"b:{self.numbers[button]}:1")

    def up(self, button):
        self.send(f"b:{self.numbers[button]}:0")

    def press(self, button):
        self.down(button)
        time.sleep(0.05)
        self.up(button)

    def pad_down(self, pad, velocity=0.8):  # pads 1 to 16, as printed
        self.send(f"ph:{pad - 1}:{velocity}")

    def pad_up(self, pad):
        self.send(f"ph:{pad - 1}:0")

    def pad(self, pad, velocity=0.8, held=0.08):
        self.pad_down(pad, velocity)
        time.sleep(held)
        self.pad_up(pad)

    def turn(self, knob, amount, touch=True):  # knobs 1 to 8, a share of the whole range
        """In small movements, like a hand. A knob that chooses one of several takes one for each movement."""
        if touch:
            self.send(f"ec:{knob - 1}:1")
        parts = max(1, int(abs(amount) / 0.02 + 0.5))
        for _ in range(parts):
            self.send(f"et:{knob - 1}:{amount / parts:.5f}")
            time.sleep(0.01)
        if touch:
            time.sleep(0.05)
            self.send(f"ec:{knob - 1}:0")

    def click(self, knob, direction):
        """One entry further on a knob that chooses."""
        self.send(f"et:{knob - 1}:{0.03 * direction:.3f}")

    def nav(self, clicks):
        for _ in range(abs(clicks)):
            self.send(f"nt:{1 if clicks > 0 else -1}")
            time.sleep(0.02)

    def strip(self, position):
        self.send(f"sr:{position}")

    # --- what the controller shows

    def settle(self, quiet=0.15, longest=2.0):
        """Waits until screens and lights rest. While something plays they never do, so not for ever."""
        end = time.time() + longest
        time.sleep(0.12)
        while time.time() < end and time.time() - self.changed < quiet:
            time.sleep(0.02)

    def frozen(self):
        """What it shows now, for a picture that is drawn later or by another process."""
        copy = object.__new__(Panel)
        with self.lock:
            copy.numbers, copy.state, copy.screens = self.numbers, self.state, [s.copy() for s in self.screens]
        copy.lock = contextlib.nullcontext()
        return copy

    def light(self, button):
        """(colour, level) of a button."""
        i = 2 * self.numbers[button]
        text = self.state["lights"]["buttons"]
        return int(text[i]), int(text[i + 1])

    def pad_light(self, pad):
        text = self.state["lights"]["pads"]
        return int(text[2 * pad - 2]), int(text[2 * pad - 1])

    def strip_lights(self):
        text = self.state["lights"]["strip"]
        return [(int(text[i]), int(text[i + 1])) for i in range(0, len(text), 2)]

    def picture(self, screen):
        """One screen as an array of height x width x RGB."""
        with self.lock:
            p = self.screens[screen].astype(np.uint32)
        r, g, b = p >> 11 & 31, p >> 5 & 63, p & 31
        return np.dstack([r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2]).astype(np.uint8)


def free_port():
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


class Program:
    """monad-pico-web in empty folders, so that nothing of the owner's is read or changed. Several can run at once."""

    def __init__(self, root, program, port=None, fresh=True, bundles=None, samples=None, folder=None):
        port = port or free_port()
        self.folder = folder or tempfile.mkdtemp(prefix="picosynth-panel-")
        self.keep = folder is not None
        for name in ("samples", "projects", "bundles", "sounds", "patterns", "export"):
            os.makedirs(os.path.join(self.folder, name), exist_ok=True)
        at = lambda name: os.path.join(self.folder, name)
        self.log = open(at("log.txt"), "w")
        self.process = subprocess.Popen(
            [program, "--web", "--no-audio", "--port", str(port), *(["--new"] if fresh else []),
             "--samples", samples or at("samples"), "--projects", at("projects"), "--bundles", bundles or at("bundles"),
             "--sounds", at("sounds"), "--patterns", at("patterns"), "--export", at("export"),
             "--settings", at("picosynth.conf"), "--demos", at("none"),
             "--log", at("use.log"), "--marks", at("marks")],
            stdout=self.log, stderr=self.log, stdin=subprocess.DEVNULL)
        for _ in range(100):
            try:
                self.panel = Panel(root, port)
                break
            except OSError:
                time.sleep(0.05)
        else:
            raise RuntimeError("the program does not answer, see " + at("log.txt"))
        while not self.panel.state:
            time.sleep(0.02)
        self.panel.settle()

    def close(self):
        self.process.terminate()
        self.process.wait(10)
        self.log.close()
        if not self.keep:
            shutil.rmtree(self.folder, ignore_errors=True)

    def __enter__(self):
        return self.panel

    def __exit__(self, *_):
        self.close()
