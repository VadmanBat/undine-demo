# Keep QLoRA running until the adapter is saved. Every 10 new optimizer steps
# the trainer process is started again so the CUDA allocator is fresh. Both this
# supervisor and the trainer window are created outside the session that dies
# after 10 hours. Restart only after a complete checkpoint covers those 10 steps.

import ctypes
import json
import os
import re
import subprocess
import sys
import time
from ctypes import wintypes
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PY = ROOT / "tools" / "train-venv" / "Scripts" / "python.exe"
TRAIN = ROOT / "scripts" / "train_qlora.py"
CHECKPOINTS = ROOT / "models" / "undine-lora-points-checkpoints"
TRAIN_LOG = ROOT / "models" / "undine-lora-points-train.log"
SUPER_LOG = ROOT / "models" / "undine-lora-points-supervisor.log"
ADAPTER = ROOT / "models" / "undine-lora-points" / "adapter_model.safetensors"
OBJECTIVE = "points-processes-v1"
INTERVAL = 10
POLL_SECONDS = 20
LOAD_GRACE_SECONDS = 20 * 60

CREATE_NEW_CONSOLE = 0x00000010
CREATE_BREAKAWAY_FROM_JOB = 0x01000000


def log(message):
    line = time.strftime("%Y-%m-%d %H:%M:%S ") + message
    SUPER_LOG.parent.mkdir(parents=True, exist_ok=True)
    with SUPER_LOG.open("a", encoding="utf-8") as handle:
        handle.write(line + "\n")
    print(line, flush=True)


def checkpoint_step():
    best = None
    if not CHECKPOINTS.exists():
        return None
    for path in CHECKPOINTS.glob("checkpoint-*"):
        name = path.name.removeprefix("checkpoint-")
        state_path = path / "trainer_state.json"
        weights = path / "adapter_model.safetensors"
        optimizer = path / "optimizer.pt"
        objective = path / "objective.txt"
        if not name.isdigit() or not state_path.exists() or not weights.exists() or not optimizer.exists():
            continue
        if not objective.exists() or objective.read_text(encoding="utf-8").strip() != OBJECTIVE:
            continue
        try:
            state = json.loads(state_path.read_text(encoding="utf-8"))
        except json.JSONDecodeError:
            continue
        step = int(state.get("global_step", -1))
        if step != int(name):
            continue
        if best is None or step > best:
            best = step
    return best


def read_log():
    if not TRAIN_LOG.exists():
        return ""
    return TRAIN_LOG.read_text(encoding="utf-8", errors="replace")


def tail_after_marker(text):
    mark = text.rfind("=== cycle ")
    if mark < 0:
        return text
    return text[mark:]


def logged_step(text):
    found = [int(item) for item in re.findall(r"(\d+)/1149", text)]
    if not found:
        return None
    return max(found)


def training_finished(text):
    tail = tail_after_marker(text)
    return "train_loss " in tail and "\nadapter " in ("\n" + tail)


def pid_exists(pid):
    handle = ctypes.windll.kernel32.OpenProcess(0x1000, False, pid)
    if not handle:
        return False
    ctypes.windll.kernel32.CloseHandle(handle)
    return True


def command_lines():
    powershell = Path(os.environ.get("SystemRoot", r"C:\Windows")) / "System32" / "WindowsPowerShell" / "v1.0" / "powershell.exe"
    script = (
        "Get-CimInstance Win32_Process | "
        "Where-Object { $_.Name -match '^(python|cmd)(\\.exe)?$' } | "
        "ForEach-Object { '{0}`t{1}`t{2}' -f $_.ProcessId, $_.ParentProcessId, ($_.CommandLine -replace '`t',' ') }"
    )
    completed = subprocess.run(
        [str(powershell), "-NoProfile", "-Command", script],
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        check=False,
    )
    rows = []
    for line in completed.stdout.splitlines():
        parts = line.split("\t", 2)
        if len(parts) != 3:
            continue
        pid_text, parent_text, command = parts
        if pid_text.strip().isdigit() and parent_text.strip().isdigit():
            rows.append((int(pid_text.strip()), int(parent_text.strip()), command))
    return rows


def pids_matching(marker):
    own = os.getpid()
    return [pid for pid, _parent, command in command_lines() if marker in command and pid != own]


def other_supervisors():
    rows = command_lines()
    parents = {pid: parent for pid, parent, _command in rows}
    me = os.getpid()
    ancestors = set()
    pid = me
    for _ in range(6):
        parent = parents.get(pid)
        if parent is None or parent in ancestors or parent == pid:
            break
        ancestors.add(parent)
        pid = parent
    return [
        pid
        for pid, _parent, command in rows
        if "train_until_done.py" in command and "--worker" not in command and pid != me and pid not in ancestors
    ]


def stop_matching(marker):
    for pid in pids_matching(marker):
        subprocess.run(
            ["taskkill", "/T", "/F", "/PID", str(pid)],
            capture_output=True,
            text=True,
            check=False,
        )
    for _ in range(30):
        if not pids_matching(marker):
            return
        time.sleep(1)
    raise RuntimeError(f"process still running: {marker}")


class STARTUPINFOW(ctypes.Structure):
    _fields_ = [
        ("cb", wintypes.DWORD),
        ("lpReserved", wintypes.LPWSTR),
        ("lpDesktop", wintypes.LPWSTR),
        ("lpTitle", wintypes.LPWSTR),
        ("dwX", wintypes.DWORD),
        ("dwY", wintypes.DWORD),
        ("dwXSize", wintypes.DWORD),
        ("dwYSize", wintypes.DWORD),
        ("dwXCountChars", wintypes.DWORD),
        ("dwYCountChars", wintypes.DWORD),
        ("dwFillAttribute", wintypes.DWORD),
        ("dwFlags", wintypes.DWORD),
        ("wShowWindow", wintypes.WORD),
        ("cbReserved2", wintypes.WORD),
        ("lpReserved2", ctypes.c_void_p),
        ("hStdInput", wintypes.HANDLE),
        ("hStdOutput", wintypes.HANDLE),
        ("hStdError", wintypes.HANDLE),
    ]


class PROCESS_INFORMATION(ctypes.Structure):
    _fields_ = [
        ("hProcess", wintypes.HANDLE),
        ("hThread", wintypes.HANDLE),
        ("dwProcessId", wintypes.DWORD),
        ("dwThreadId", wintypes.DWORD),
    ]


def create_process(command, flags):
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    startup = STARTUPINFOW()
    startup.cb = ctypes.sizeof(startup)
    startup.lpTitle = "Undine train"
    startup.lpDesktop = "winsta0\\default"
    info = PROCESS_INFORMATION()
    command_buffer = ctypes.create_unicode_buffer(command)
    ok = kernel32.CreateProcessW(
        None,
        command_buffer,
        None,
        None,
        False,
        flags,
        None,
        str(ROOT),
        ctypes.byref(startup),
        ctypes.byref(info),
    )
    if not ok:
        raise ctypes.WinError(ctypes.get_last_error())
    kernel32.CloseHandle(info.hProcess)
    kernel32.CloseHandle(info.hThread)
    return int(info.dwProcessId)


def open_train_window():
    command = f'"{PY}" -u "{ROOT / "scripts" / "train_until_done.py"}" --worker'
    flags = CREATE_NEW_CONSOLE | CREATE_BREAKAWAY_FROM_JOB
    try:
        return create_process(command, flags)
    except OSError as error:
        log(f"breakaway unavailable ({error}); opening a console anyway")
        return create_process(command, CREATE_NEW_CONSOLE)


def worker():
    ctypes.windll.kernel32.SetConsoleTitleW("Undine train")
    os.environ.setdefault("PYTHONUNBUFFERED", "1")
    os.environ.setdefault("TOKENIZERS_PARALLELISM", "false")
    TRAIN_LOG.parent.mkdir(parents=True, exist_ok=True)
    log_handle = TRAIN_LOG.open("a", encoding="utf-8", buffering=1)
    proc = subprocess.Popen(
        [str(PY), "-u", str(TRAIN)],
        cwd=ROOT,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        encoding="utf-8",
        errors="replace",
        bufsize=1,
    )
    assert proc.stdout is not None
    for line in proc.stdout:
        sys.stdout.write(line)
        sys.stdout.flush()
        log_handle.write(line)
        log_handle.flush()
    code = proc.wait()
    log_handle.close()
    raise SystemExit(code)


def launch(start_step):
    with TRAIN_LOG.open("a", encoding="utf-8") as handle:
        stamp = time.strftime("%Y-%m-%d %H:%M:%S")
        handle.write(f"\n=== cycle {stamp} resume_step {start_step} ===\n")
    pid = open_train_window()
    log(f"opened train window pid {pid} from step {start_step}")
    return pid, time.time()


def supervise():
    others = other_supervisors()
    if others:
        log(f"supervisor already running: {others}")
        return
    log("supervisor start")
    stop_matching("train_qlora.py")
    stop_matching("--worker")
    time.sleep(5)
    start_step = checkpoint_step() or 0
    failures = 0
    pid, started = launch(start_step)
    while True:
        time.sleep(POLL_SECONDS)
        text = read_log()
        if training_finished(text) and ADAPTER.exists():
            log(f"finished {ADAPTER}")
            return
        alive = pid_exists(pid) or bool(pids_matching("train_qlora.py"))
        step = logged_step(tail_after_marker(text))
        saved = checkpoint_step()
        if alive and saved is not None and saved >= start_step + INTERVAL:
            log(f"restart after checkpoint {saved}, log step {step}")
            stop_matching("--worker")
            stop_matching("train_qlora.py")
            time.sleep(20)
            start_step = checkpoint_step() or saved
            failures = 0
            pid, started = launch(start_step)
            continue
        if alive:
            continue
        if training_finished(read_log()) and ADAPTER.exists():
            log(f"finished {ADAPTER}")
            return
        if time.time() - started < LOAD_GRACE_SECONDS and step is None:
            failures += 1
        else:
            failures += 1
        log(f"trainer exited, failure {failures}, checkpoint {checkpoint_step()}")
        if failures >= 3:
            log("stopped after 3 exits without a finished adapter")
            raise SystemExit(1)
        time.sleep(15)
        start_step = checkpoint_step() or start_step
        pid, started = launch(start_step)


if __name__ == "__main__":
    if "--worker" in sys.argv:
        worker()
    else:
        supervise()
