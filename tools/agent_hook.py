#!/usr/bin/env python3
"""Claude Code hook (.claude/settings.json): refuses a few commands that waste tokens, and says what to use instead.

`# raw` in a command lets it through, and so does a line range on a Read. An error here lets everything through.
`tools/agent_hook.py --test` checks the rules.
"""
import json
import pathlib
import re
import sys

LARGE = 800  # lines; a source file this long is not read whole
SOURCES = (".cpp", ".h")
# The start of a command: of the line, after ; & | ( or a shell keyword, behind wrappers such as nice or flock.
START = (r"(?:^|[;&|(\n]|\b(?:do|then|else)\s)\s*"
         r"(?:(?:\w+=\S*|time|nice|nohup|setarch\s+-R|timeout\s+\S+|flock\s+\S+)\s+)*")


def too_large(path):
    path = pathlib.Path(path)
    if path.suffix not in SOURCES or not path.is_file():
        return False
    with path.open("rb") as f:
        return sum(1 for _ in f) > LARGE


def check_bash(command, folder):
    if "# raw" in command:
        return None
    # Text in quotes and here-documents is not run here.
    bare = re.sub(r"<<-?\s*(['\"]?)(\w+)\1.*?^\s*\2$", "", command, flags=re.S | re.M)
    bare = re.sub(r"'[^']*'|\"(?:\\.|[^\"\\])*\"", "''", bare)
    if re.search(START + r"(?:cmake\s+--build|ctest)\b", bare):
        return "Use tools/check.sh (quick, one, full), which prints a few lines and takes turns on this PC."
    if re.search(START + r"git\s+(?:-C\s+\S+\s+)?worktree\s+add\b", bare):
        return "Use tools/worktree.sh new BRANCH [BASE], and tools/worktree.sh done when the pull request is open."
    loop = re.search(r"\b(?:while|until|for)\b.*\bdo\b.*\bsleep\b", bare, re.S)
    if loop or any(int(n) >= 30 for n in re.findall(START + r"sleep\s+(\d+)", bare)):
        return ("Do not wait with sleep. Run the command with run_in_background and you are told when it ends. "
                "For CI: tools/check.sh ci PR, in the background.")
    for args in re.findall(START + r"cat\s+([^;&|<>\n]+)(?=$|[;&\n])", bare):
        for name in args.split():
            if too_large(pathlib.Path(folder) / name):
                return f"{name} is long. Use tools/code.py outline or show, or rg -n and then a line range."
    return None


def check_read(tool_input):
    if tool_input.get("offset") or tool_input.get("limit"):
        return None
    path = tool_input.get("file_path", "")
    if too_large(path):
        return (f"{pathlib.Path(path).name} is long. Use tools/code.py outline or show, or rg -n, "
                "and then Read with offset and limit.")
    return None


def refusal(event):
    tool_input = event.get("tool_input", {})
    if event.get("tool_name") == "Bash":
        reason = check_bash(tool_input.get("command", ""), event.get("cwd", "."))
        return reason and reason + " If you need this exact command, end it with # raw."
    if event.get("tool_name") == "Read":
        return check_read(tool_input)
    return None


def test():
    root = pathlib.Path(__file__).resolve().parent.parent
    refused = ["cmake --build --preset desktop", "cd x && ctest --preset tsan", "setarch -R ctest --preset tsan",
               "flock /tmp/l nice cmake --build build", "until [ -f a ]; do sleep 5; done", "sleep 60; tail log",
               "cat src/app/App.cpp", "git worktree add -b x ../picosynth-x"]
    allowed = ["cmake --build build # raw", "cmake --preset desktop", "rg -n 'ctest' docs", "sleep 2; tools/ui.py open",
               "git commit -m 'run ctest; sleep 60'", "cat src/core/Events.h", "cat src/app/App.cpp | wc -l",
               "tools/check.sh full", "git worktree list", "cat > a.md <<'EOF'\nctest\nEOF"]
    wrong = [c for c in refused if not check_bash(c, root)] + [c for c in allowed if check_bash(c, root)]
    app = str(root / "src/app/App.cpp")
    if not check_read({"file_path": app}) or check_read({"file_path": app, "limit": 50}):
        wrong.append("Read")
    print("FAILED: " + "; ".join(wrong) if wrong else "agent_hook ok")
    return 1 if wrong else 0


if __name__ == "__main__":
    if sys.argv[1:] == ["--test"]:
        sys.exit(test())
    try:
        message = refusal(json.load(sys.stdin))
    except Exception:  # a broken hook must not stop an agent from working
        message = None
    if message:
        print(message, file=sys.stderr)
        sys.exit(2)  # refuses the call and shows the message to the agent
