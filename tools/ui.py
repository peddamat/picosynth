#!/usr/bin/env python3
"""Drives the web controller of a running monad-pico in a headless browser, for UI testing by agents.

See docs/UI_TESTING.md. Under WSL the browser is agent-browser's Windows program driving the PC's
Chrome, because a port forwarded to the Windows localhost cannot be reached from WSL.
"""
import argparse, base64, glob, hashlib, json, os, shutil, subprocess, sys, tempfile, time, urllib.request

VERSION = "0.45.1"
WINDOWS_SHA256 = "a90d64f8b010b0fcba570b4835ccbf8e5b6ca3b0ac9bc325ecb03fa96b19fa29"
SESSION = "monad"
CHROME = os.environ.get("CHROME", r"C:\Program Files\Google\Chrome\Application\chrome.exe")

# MK3 names for the numbers of Button in src/core/Events.h.
BUTTONS = {"channel": 0, "plug-in": 5, "arranger": 1, "sampling": 2, "mixer": 3, "mute": 4, "engine": 5,
           **{f"track{i + 1}": 6 + i for i in range(8)},
           **{name: 14 + i for i, name in enumerate(
               "play solo pad-mode keyboard chords step fixed-vel prev next octave-down octave-up nav-push shift "
               "restart stop rec erase tap follow tempo swing volume note-repeat pitch mod perform notes scene "
               "pattern events variation duplicate select lock browser file auto macro page-prev page-next".split())},
           "settings": 58,
           **{f"soft{i + 1}": i if i < 4 else 50 + i for i in range(8)}}


def windows_exe():
    found = glob.glob("/mnt/c/Users/*/AppData/Local/agent-browser/agent-browser-win32-x64.exe")
    return found[0] if found else None


def run(*args, timeout=60):
    """Runs agent-browser and returns what it printed."""
    exe = os.environ.get("AGENT_BROWSER") or shutil.which("agent-browser") or windows_exe()
    if not exe:
        sys.exit("agent-browser is not installed: run tools/ui.py install")
    cwd = "/mnt/c" if exe.startswith("/mnt/c/") else None
    # A file, not a pipe: the browser process that stays running would hold a pipe open.
    with tempfile.TemporaryFile("w+", errors="replace") as out:
        code = subprocess.run([exe, "--session", SESSION, *args], stdin=subprocess.DEVNULL, stdout=out,
                              stderr=out, cwd=cwd, timeout=timeout).returncode
        out.seek(0)
        text = out.read().strip()
    if code:
        sys.exit(f"agent-browser {args[0]} failed:\n{text}")
    return text


def evaluate(js):
    return json.loads(run("eval", js))


def send(*messages, pause=0.05):
    """Sends controller messages, in the form the page's own buttons and knobs use (see WebMk3.cpp).

    The page keeps its socket to itself, so this opens a second one from the same page.
    """
    for message in messages:
        ok = evaluate("""new Promise(done => {
            const go = () => { window.__ui.send(%s); done(true); };
            if (window.__ui && window.__ui.readyState === 1) return go();
            window.__ui = new WebSocket('ws://' + location.host + '/ws');
            window.__ui.onopen = go;
            window.__ui.onerror = () => done(false);
        })""" % json.dumps(message))
        if not ok:
            sys.exit("Cannot reach the controller. Run tools/ui.py open")
        time.sleep(pause)


def install():
    if not os.path.isdir("/mnt/c/Users"):
        sys.exit("Outside WSL, install agent-browser with npm and run: agent-browser install")
    users = subprocess.run(["/mnt/c/Windows/System32/cmd.exe", "/c", "echo %LOCALAPPDATA%"], cwd="/mnt/c",
                           capture_output=True, text=True, check=True).stdout.strip()
    folder = subprocess.run(["wslpath", users], capture_output=True, text=True, check=True).stdout.strip()
    target = os.path.join(folder, "agent-browser", "agent-browser-win32-x64.exe")
    if os.path.exists(target):
        with open(target, "rb") as f:
            if hashlib.sha256(f.read()).hexdigest() == WINDOWS_SHA256:
                print(target)
                return
    url = f"https://github.com/vercel-labs/agent-browser/releases/download/v{VERSION}/{os.path.basename(target)}"
    data = urllib.request.urlopen(url, timeout=300).read()
    if hashlib.sha256(data).hexdigest() != WINDOWS_SHA256:
        sys.exit("The download does not match its checksum")
    os.makedirs(os.path.dirname(target), exist_ok=True)
    with open(target, "wb") as f:
        f.write(data)
    os.chmod(target, 0o755)
    print(target)


def shot(path):
    """Both screens side by side, at their own 480x272 pixels, with a magenta gap."""
    url = evaluate("""(() => {
        const c = document.createElement('canvas'); c.width = 968; c.height = 272;
        const g = c.getContext('2d'); g.fillStyle = '#f0f'; g.fillRect(0, 0, 968, 272);
        g.drawImage(document.getElementById('canvas-left'), 0, 0);
        g.drawImage(document.getElementById('canvas-right'), 488, 0);
        return c.toDataURL(); })()""")
    with open(path, "wb") as f:
        f.write(base64.b64decode(url.split(",", 1)[1]))
    print(os.path.abspath(path))


def page(path):
    """The whole page. A browser on Windows writes the file, so it needs a path there first."""
    run("set", "viewport", "1600", "1000")
    exe = windows_exe()
    if exe and not shutil.which("agent-browser"):
        local = os.path.join(os.path.dirname(exe), "page.png")
        target = subprocess.run(["wslpath", "-w", local], capture_output=True, text=True, check=True).stdout.strip()
        run("screenshot", target)
        shutil.move(local, path)
    else:
        run("screenshot", os.path.abspath(path))
    print(os.path.abspath(path))


def main():
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = p.add_subparsers(dest="command", required=True)
    sub.add_parser("install", help="download agent-browser for Windows")
    sub.add_parser("open", help="open the page").add_argument("url", nargs="?", default="http://localhost:8080/")
    sub.add_parser("shot", help="save both screens").add_argument("file")
    sub.add_parser("page", help="save the whole page, which shows the lights").add_argument("file")
    c = sub.add_parser("press", help="press buttons one after another, by MK3 name")
    c.add_argument("buttons", nargs="+", choices=sorted(BUTTONS), metavar="BUTTON")
    holdable = ["nav-push", "shift", "erase", "duplicate", "perform", "mute", "solo"]
    pads = [f"pad{i + 1}" for i in range(16)]
    held = dict(dest="held", choices=holdable, help="hold this meanwhile")
    c.add_argument("--with", **held)
    for name, text in (("hold", "press a button and keep it down, to see what the lights do"), ("release", "let it go")):
        sub.add_parser(name, help=text).add_argument("button", choices=holdable + pads, metavar="BUTTON or padN")
    c = sub.add_parser("turn", help="turn a knob under the screens")
    c.add_argument("knob", type=int, choices=range(1, 9))
    c.add_argument("amount", type=float, help="change as a share of the range, -1 to 1")
    sub.add_parser("nav", help="turn the 4D encoder").add_argument("clicks", type=int)
    c = sub.add_parser("pad", help="hit a pad")
    c.add_argument("number", type=int, choices=range(1, 17))
    c.add_argument("--with", **held)
    sub.add_parser("step", help="tap a step of the grid in SEQ").add_argument("number", type=int, choices=range(1, 17))
    sub.add_parser("strip", help="touch the Smart Strip and let go").add_argument("position", type=float, help="0 to 1")
    sub.add_parser("buttons", help="list the button names")
    sub.add_parser("close", help="close the browser")
    a = p.parse_args()

    held = getattr(a, "held", None)
    if held:
        send(f"b:{BUTTONS[held]}:1")
    if a.command == "install":
        install()
    elif a.command == "open":
        chrome = ["--executable-path", CHROME] if windows_exe() and not shutil.which("agent-browser") else []
        run(*chrome, "open", a.url)
        run("wait", "1500")
    elif a.command == "shot":
        shot(a.file)
    elif a.command == "page":
        page(a.file)
    elif a.command == "press":
        for name in a.buttons:
            send(f"b:{BUTTONS[name]}:1", f"b:{BUTTONS[name]}:0")
    elif a.command in ("hold", "release"):
        down = int(a.command == "hold")
        send(f"ph:{pads.index(a.button)}:{0.85 * down}" if a.button in pads else f"b:{BUTTONS[a.button]}:{down}")
    elif a.command == "turn":
        k = a.knob - 1
        send(f"ec:{k}:1", f"et:{k}:{a.amount:.4f}", f"ec:{k}:0")
    elif a.command == "nav":
        for _ in range(abs(a.clicks)):
            send(f"nt:{1 if a.clicks > 0 else -1}")
    elif a.command == "pad":
        send(f"ph:{a.number - 1}:0.85", f"ph:{a.number - 1}:0", pause=0.15)
    elif a.command == "step":
        send(f"st:{a.number - 1}")
    elif a.command == "strip":
        send(f"sr:{min(1.0, max(0.0, a.position)):.3f}", "sr:-1", pause=0.15)
    elif a.command == "buttons":
        print(" ".join(BUTTONS))
    elif a.command == "close":
        run("close")
    if held:
        send(f"b:{BUTTONS[held]}:0")


if __name__ == "__main__":
    main()
