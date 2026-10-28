# Keep QLoRA running until the adapter is saved. The trainer exits on its own
# after INTERVAL new optimizer steps, once that checkpoint is complete, so the
# CUDA allocator starts fresh. This supervisor starts the next process. A kill
# is only the backup for a trainer that kept going after the save. Both this
# supervisor and the trainer window are created outside the session that dies
# after 10 hours. Restart only after a complete checkpoint covers those steps.

import ctypes
import json
import os
import re
import subprocess
import sys
import threading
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
# Keep equal to SEGMENT in train_qlora.py.
INTERVAL = 10
POLL_SECONDS = 20
LOAD_GRACE_SECONDS = 20 * 60
STALL_SECONDS = 12 * 60
STALL_LIMIT = 5
GPU_IDLE_MIB = 3000

CREATE_NEW_CONSOLE = 0x00000010
CREATE_BREAKAWAY_FROM_JOB = 0x01000000


def log(message):
    # File only. A console in QuickEdit mode, or a full console buffer, blocks
    # the writer forever. That used to freeze the supervisor after a checkpoint
    # line, so the next cycle never started.
    line = time.strftime("%Y-%m-%d %H:%M:%S ") + message
    SUPER_LOG.parent.mkdir(parents=True, exist_ok=True)
    with SUPER_LOG.open("a", encoding="utf-8") as handle:
        handle.write(line + "\n")


def disable_quick_edit():
    kernel32 = ctypes.windll.kernel32
    handle = kernel32.GetStdHandle(-10)
    mode = wintypes.DWORD()
    if not kernel32.GetConsoleMode(handle, ctypes.byref(mode)):
        return
    extended = 0x0080
    quick_edit = 0x0040
    kernel32.SetConsoleMode(handle, (mode.value | extended) & ~quick_edit)


def become_service():
    # This session kills its own processes when it ends. WMI starts the
    # supervisor outside that job, with no console of its own.
    if "--service" in sys.argv or "--worker" in sys.argv:
        return
    script_path = str(Path(__file__).resolve())
    command = f'"{PY}" -u "{script_path}" --service'
    escaped = command.replace("'", "''")
    root = str(ROOT).replace("'", "''")
    powershell = (
        Path(os.environ.get("SystemRoot", r"C:\Windows"))
        / "System32"
        / "WindowsPowerShell"
        / "v1.0"
        / "powershell.exe"
    )
    ps = (
        "$r = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{ "
        f"CommandLine = '{escaped}'; CurrentDirectory = '{root}' "
        "}; if ($r.ReturnValue -ne 0) { Write-Error $r.ReturnValue; exit 1 }"
    )
    try:
        completed = subprocess.run(
            [str(powershell), "-NoProfile", "-Command", ps],
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            check=False,
            timeout=60,
        )
    except (OSError, subprocess.TimeoutExpired) as error:
        log(f"detached start failed ({error}); running here")
        return
    if completed.returncode == 0:
        log("detached supervisor started")
        raise SystemExit(0)
    detail = completed.stderr.strip() or completed.stdout.strip()
    log(f"detached start failed; running here: {detail}")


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
    try:
        return TRAIN_LOG.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return ""


def gpu_sample():
    root = Path(os.environ.get("SystemRoot", r"C:\Windows"))
    candidates = [
        root / "System32" / "nvidia-smi.exe",
        Path(r"C:\Program Files\NVIDIA Corporation\NVSMI\nvidia-smi.exe"),
    ]
    program = next((str(path) for path in candidates if path.exists()), "nvidia-smi")
    try:
        completed = subprocess.run(
            [program, "--query-gpu=memory.used,utilization.gpu", "--format=csv,noheader,nounits"],
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            check=False,
            timeout=30,
        )
    except (OSError, subprocess.TimeoutExpired):
        return None
    if completed.returncode != 0:
        return None
    numbers = [int(item) for item in re.findall(r"\d+", completed.stdout)]
    if len(numbers) < 2:
        return None
    return numbers[0], numbers[1]


def tail_after_marker(text):
    mark = text.rfind("=== cycle ")
    if mark < 0:
        return text
    return text[mark:]


def logged_step(text):
    found = [int(item) for item in re.findall(r"step\s+(\d+)\s*/\s*\d+", text)]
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
        "[Console]::OutputEncoding = [System.Text.Encoding]::UTF8; "
        "@(Get-CimInstance Win32_Process | "
        "Where-Object { $_.Name -match '^(python|cmd)(\\.exe)?$' } | "
        "Select-Object ProcessId, ParentProcessId, CommandLine) | ConvertTo-Json -Compress"
    )
    try:
        completed = subprocess.run(
            [str(powershell), "-NoProfile", "-Command", script],
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            check=False,
            timeout=45,
        )
    except subprocess.TimeoutExpired as error:
        raise RuntimeError("process list timed out") from error
    raw = completed.stdout.strip()
    if completed.returncode != 0 or not raw:
        raise RuntimeError(f"process list failed: {completed.stderr.strip()}")
    try:
        data = json.loads(raw)
    except json.JSONDecodeError as error:
        raise RuntimeError(f"process list was not json: {raw[:400]}") from error
    if isinstance(data, dict):
        data = [data]
    rows = []
    for item in data:
        command = item.get("CommandLine") or ""
        rows.append((int(item["ProcessId"]), int(item["ParentProcessId"]), command))
    if not rows:
        raise RuntimeError("process list was empty")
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


def kill_pid(pid):
    if not pid_exists(pid):
        return
    try:
        subprocess.run(
            ["taskkill", "/T", "/F", "/PID", str(pid)],
            capture_output=True,
            text=True,
            check=False,
            timeout=30,
        )
    except subprocess.TimeoutExpired:
        log(f"taskkill timed out for pid {pid}")


def stop_matching(marker):
    try:
        found = pids_matching(marker)
    except RuntimeError as error:
        log(f"{error} while stopping {marker}")
        return
    for pid in found:
        kill_pid(pid)
    for _ in range(15):
        try:
            if not pids_matching(marker):
                return
        except RuntimeError as error:
            log(str(error))
            return
        time.sleep(1)
    log(f"process still running after stop: {marker}")


def still_running(worker_pid):
    if pid_exists(worker_pid):
        return True
    try:
        return bool(pids_matching("train_qlora.py") or pids_matching("--worker"))
    except RuntimeError as error:
        log(str(error))
        return None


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
    disable_quick_edit()
    os.environ.setdefault("PYTHONUNBUFFERED", "1")
    os.environ.setdefault("TOKENIZERS_PARALLELISM", "false")
    os.environ["HF_HUB_OFFLINE"] = "1"
    os.environ["TRANSFORMERS_OFFLINE"] = "1"
    os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"
    TRAIN_LOG.parent.mkdir(parents=True, exist_ok=True)
    # The trainer writes straight to the log file. A pipe filled with
    # carriage-return progress left the reader waiting for a newline and the
    # trainer blocked on the next write, with the model still in GPU memory.
    log_handle = TRAIN_LOG.open("ab", buffering=0)
    proc = subprocess.Popen(
        [str(PY), "-u", str(TRAIN)],
        cwd=ROOT,
        stdout=log_handle,
        stderr=subprocess.STDOUT,
    )
    log_handle.close()

    def mirror():
        with TRAIN_LOG.open("rb") as follow:
            follow.seek(0, os.SEEK_END)
            while True:
                chunk = follow.read(65536)
                if chunk:
                    try:
                        sys.stdout.write(chunk.decode("utf-8", errors="replace"))
                        sys.stdout.flush()
                    except OSError:
                        return
                    continue
                if proc.poll() is not None:
                    return
                time.sleep(0.25)

    # Console output must not keep this process alive after the trainer exits.
    # A blocked console write used to leave the worker up, so the supervisor
    # never started the next cycle.
    threading.Thread(target=mirror, daemon=True).start()
    code = proc.wait()
    raise SystemExit(code)


def launch(start_step):
    with TRAIN_LOG.open("a", encoding="utf-8") as handle:
        stamp = time.strftime("%Y-%m-%d %H:%M:%S")
        handle.write(f"\n=== cycle {stamp} resume_step {start_step} ===\n")
    pid = open_train_window()
    log(f"opened train window pid {pid} from step {start_step}")
    return pid, time.time()


def wait_until_stopped(pid, seconds):
    deadline = time.time() + seconds
    while time.time() < deadline:
        left = still_running(pid)
        if left is False:
            return True
        time.sleep(2)
    return False


def stop_trainer(pid):
    kill_pid(pid)
    stop_matching("--worker")
    stop_matching("train_qlora.py")
    return still_running(pid) is False


def supervise():
    ctypes.windll.kernel32.SetConsoleTitleW("Undine supervisor")
    disable_quick_edit()
    # The launcher process is still exiting when WMI starts this one.
    if "--service" in sys.argv:
        time.sleep(3)
    others = other_supervisors()
    if others:
        log(f"supervisor already running: {others}")
        return
    log("supervisor start")
    stop_matching("train_qlora.py")
    stop_matching("--worker")
    time.sleep(5)
    start_step = checkpoint_step() or 0
    log(f"resume checkpoint {start_step}")
    failures = 0
    stalls = 0
    kill_failures = 0
    idle_since = None
    pid, started = launch(start_step)
    while True:
        time.sleep(POLL_SECONDS)
        text = read_log()
        if training_finished(text) and ADAPTER.exists():
            log(f"finished {ADAPTER}")
            return
        alive = still_running(pid)
        if alive is None:
            continue
        step = logged_step(tail_after_marker(text))
        saved = checkpoint_step()
        cycle_done = saved is not None and saved >= start_step + INTERVAL
        if alive and cycle_done:
            log(f"checkpoint {saved} is in, waiting for the trainer to exit, log step {step}")
            if not wait_until_stopped(pid, 180):
                log(f"trainer stayed up after checkpoint {saved}, stopping it")
                if not stop_trainer(pid):
                    kill_failures += 1
                    log(f"trainer still alive after stop, retry {kill_failures}")
                    if kill_failures >= 5:
                        log("stopped after repeated failed kills")
                        raise SystemExit(1)
                    continue
            time.sleep(5)
            start_step = checkpoint_step() or saved
            failures = 0
            stalls = 0
            kill_failures = 0
            idle_since = None
            pid, started = launch(start_step)
            continue
        sample = gpu_sample() if alive else None
        stalled = False
        if sample is not None:
            memory, util = sample
            # Low memory during load is normal. After the grace period it means
            # startup never loaded the model. High memory with almost no GPU
            # use means the model is resident and the step is stuck.
            loaded = memory >= GPU_IDLE_MIB
            past_grace = time.time() - started >= LOAD_GRACE_SECONDS
            if loaded and util < 15:
                stalled = True
            elif (not loaded) and past_grace:
                stalled = True
        if stalled:
            if idle_since is None:
                idle_since = time.time()
            elif time.time() - idle_since >= STALL_SECONDS:
                stalls += 1
                log(
                    f"gpu stalled memory={sample[0]} util={sample[1]} "
                    f"for {STALL_SECONDS // 60} min, restart {stalls}, checkpoint {saved}"
                )
                if stalls >= STALL_LIMIT:
                    log("stopped after repeated gpu-idle stalls")
                    raise SystemExit(1)
                if not stop_trainer(pid):
                    log("trainer still alive after stall stop, retry next poll")
                    continue
                time.sleep(20)
                start_step = checkpoint_step() or start_step
                failures = 0
                idle_since = None
                pid, started = launch(start_step)
                continue
        else:
            idle_since = None
        if alive:
            continue
        if training_finished(read_log()) and ADAPTER.exists():
            log(f"finished {ADAPTER}")
            return
        saved = checkpoint_step()
        if saved is not None and saved >= start_step + INTERVAL:
            log(f"cycle done at checkpoint {saved}, log step {step}")
            time.sleep(15)
            start_step = saved
            failures = 0
            stalls = 0
            kill_failures = 0
            idle_since = None
            pid, started = launch(start_step)
            continue
        failures += 1
        log(f"trainer exited, failure {failures}, checkpoint {checkpoint_step()}")
        if failures >= 8:
            log("stopped after 8 exits without a new checkpoint")
            raise SystemExit(1)
        time.sleep(min(300, 30 * failures))
        start_step = checkpoint_step() or start_step
        pid, started = launch(start_step)


if __name__ == "__main__":
    try:
        if "--worker" in sys.argv:
            worker()
        else:
            become_service()
            supervise()
    except Exception:
        import traceback
        log("crashed\n" + traceback.format_exc())
        raise
