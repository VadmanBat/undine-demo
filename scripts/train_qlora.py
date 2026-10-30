# QLoRA on DeepSeek-R1-0528-Qwen3-8B from data/agent-traces.jsonl.
# The chat template is data/deepseek-r1-chat.jinja, the same file llama-server loads.
# llama-server is started with --reasoning on, so the prompt ends in an open think
# block. Labels cover that think text and the following tool call or answer.
# Checkpoints that do not carry this objective are not resumed.
#
# Attention-only LoRA, one epoch, low learning rate. The adapter is written to
# models/undine-lora only when max_steps is reached, then converted to
# models/undine-lora.gguf. Each process trains SEGMENT new optimizer steps and
# exits. train_until_done.py starts the next process from that checkpoint.

import os

# expandable_segments is rejected on this Windows build and only produces a warning.
os.environ.setdefault(
    "PYTORCH_CUDA_ALLOC_CONF",
    "garbage_collection_threshold:0.8",
)
os.environ.setdefault(
    "PYTORCH_ALLOC_CONF",
    "garbage_collection_threshold:0.8",
)
os.environ.setdefault("TQDM_DISABLE", "1")
os.environ.setdefault("HF_HUB_DISABLE_PROGRESS_BARS", "1")
# The base model is already in the local Hugging Face cache. A hub request can
# block for days when the TLS handshake never finishes, and the process stays
# alive without using the GPU. Stay offline so load and save fail fast instead.
os.environ["HF_HUB_OFFLINE"] = "1"
os.environ["TRANSFORMERS_OFFLINE"] = "1"
os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"

import json
import subprocess
import sys
import time
from pathlib import Path

import torch
from peft import LoraConfig, get_peft_model
from transformers import (
    AutoModelForCausalLM,
    AutoTokenizer,
    PrinterCallback,
    Trainer,
    TrainerCallback,
    TrainingArguments,
)
from transformers.utils import logging as hf_logging

hf_logging.set_verbosity_error()
hf_logging.disable_progress_bar()

ROOT = Path(__file__).resolve().parents[1]
TRACES = ROOT / "data" / "agent-traces.jsonl"
TOOLS = ROOT / "data" / "agent-tools.json"
TEMPLATE = ROOT / "data" / "deepseek-r1-chat.jinja"
BASE = "unsloth/DeepSeek-R1-0528-Qwen3-8B-bnb-4bit"
BASE_REVISION = "6115346c3f9243e44d9fcf2737ff78ec59d535b2"
ADAPTER = ROOT / "models" / "undine-lora"
CHECKPOINTS = ROOT / "models" / "checkpoints"
LIMIT = 4096
OBJECTIVE = "undine"
HEADER = "<｜Assistant｜>"
# One process trains this many new optimizer steps, saves, and exits.
# train_until_done.py INTERVAL must stay equal to this.
SEGMENT = 10


def load_rows():
    tools = json.loads(TOOLS.read_text(encoding="utf-8"))
    rows = []
    for line in TRACES.read_text(encoding="utf-8").splitlines():
        if line.strip():
            rows.append(json.loads(line))
    return tools, rows


def render(tokenizer, messages, tools, add_generation_prompt):
    return tokenizer.apply_chat_template(
        messages,
        tools=tools,
        tokenize=False,
        add_generation_prompt=add_generation_prompt,
        enable_thinking=True,
    )


def assistant_piece(tokenizer, previous, message, tools):
    before = render(tokenizer, previous, tools, add_generation_prompt=False)
    after = render(tokenizer, previous + [message], tools, add_generation_prompt=False)
    if not after.startswith(before):
        raise RuntimeError("assistant turn is not a suffix of the chat template")
    return after[len(before) :]


def build_pairs(tokenizer, tools, rows):
    pairs = []
    longest = 0
    for row in rows:
        messages = row["messages"]
        for index, message in enumerate(messages):
            if message.get("role") != "assistant":
                continue
            prompt = render(tokenizer, messages[:index], tools, add_generation_prompt=True)
            piece = assistant_piece(tokenizer, messages[:index], message, tools)
            think = message.get("think")
            if not isinstance(think, str) or not think.strip():
                raise RuntimeError("assistant turn has no think")
            if "<think>" in think or "</think>" in think:
                raise RuntimeError("think must be plain text")
            if not prompt.endswith("<think>\n") or not piece.startswith(HEADER):
                raise RuntimeError("chat template and --reasoning on prompt diverged")
            piece = piece[len(HEADER) :]
            if not piece:
                raise RuntimeError("empty assistant target")
            piece = think.strip() + "\n</think>\n" + piece
            prompt_ids = tokenizer(prompt, add_special_tokens=False).input_ids
            piece_ids = tokenizer(piece, add_special_tokens=False).input_ids
            if len(prompt_ids) + len(piece_ids) > LIMIT:
                room = LIMIT - len(piece_ids)
                if room < 128:
                    raise RuntimeError(f"assistant target longer than {LIMIT}")
                prompt_ids = prompt_ids[-room:]
            input_ids = prompt_ids + piece_ids
            labels = [-100] * len(prompt_ids) + piece_ids
            longest = max(longest, len(input_ids))
            pairs.append({"input_ids": input_ids, "labels": labels})
    return pairs, longest


class Collator:
    def __init__(self, pad_id):
        self.pad_id = pad_id

    def __call__(self, features):
        width = max(len(feature["input_ids"]) for feature in features)
        input_ids = []
        labels = []
        attention = []
        for feature in features:
            pad = width - len(feature["input_ids"])
            input_ids.append(feature["input_ids"] + [self.pad_id] * pad)
            labels.append(feature["labels"] + [-100] * pad)
            attention.append([1] * len(feature["input_ids"]) + [0] * pad)
        return {
            "input_ids": torch.tensor(input_ids, dtype=torch.long),
            "labels": torch.tensor(labels, dtype=torch.long),
            "attention_mask": torch.tensor(attention, dtype=torch.long),
        }


def latest_checkpoint(directory):
    if not directory.exists():
        return None
    found = []
    for path in directory.glob("checkpoint-*"):
        step = path.name.removeprefix("checkpoint-")
        complete = (path / "trainer_state.json").exists() and (path / "adapter_model.safetensors").exists()
        same_objective = (path / "objective.txt").read_text(encoding="utf-8").strip() == OBJECTIVE if (
            path / "objective.txt"
        ).exists() else False
        if path.is_dir() and step.isdigit() and complete and same_objective:
            found.append((int(step), path))
    if not found:
        return None
    found.sort()
    return str(found[-1][1])


def format_duration(seconds):
    whole = int(round(max(0.0, float(seconds))))
    days, rest = divmod(whole, 86400)
    hours, rest = divmod(rest, 3600)
    minutes, secs = divmod(rest, 60)
    if days:
        return f"{days}d {hours:02d}h {minutes:02d}m"
    if hours:
        return f"{hours}h {minutes:02d}m {secs:02d}s"
    if minutes:
        return f"{minutes}m {secs:02d}s"
    return f"{secs}s"


def format_step(step, total, epoch, origin, step_seconds):
    done = step - origin
    last = step_seconds[-1]
    mean = sum(step_seconds) / len(step_seconds)
    left = mean * max(total - step, 0)
    pct = 100.0 * step / total if total else 0.0
    return (
        f"step {step:>4} / {total:<4}   {pct:5.1f}%   epoch {epoch:.4f}   "
        f"segment {done}/{SEGMENT}\n"
        f"      took {format_duration(last):>12}   "
        f"mean {format_duration(mean):>12}   "
        f"left {format_duration(left):>12}"
    )


def as_float(value):
    if value is None:
        return None
    if hasattr(value, "item"):
        value = value.item()
    return float(value)


def align_checkpoint_schedule(path, save_steps, logging_steps):
    state_path = Path(path) / "trainer_state.json"
    state = json.loads(state_path.read_text(encoding="utf-8"))
    changed = False
    if state.get("save_steps") != save_steps:
        state["save_steps"] = save_steps
        changed = True
    if state.get("logging_steps") != logging_steps:
        state["logging_steps"] = logging_steps
        changed = True
    if not changed:
        return
    state_path.write_text(json.dumps(state, indent=2) + "\n", encoding="utf-8")
    print(f"aligned schedule in {state_path}", flush=True)


def keep_adapter_weights_only(model):
    # Offline mode makes the "was the vocab resized?" check return unknown, and
    # peft warns on every save. Embeddings are not trained, so skip that check.
    original = model.save_pretrained

    def save_pretrained(*args, **kwargs):
        kwargs["save_embedding_layers"] = False
        return original(*args, **kwargs)

    model.save_pretrained = save_pretrained
    return model


class Stamp(TrainerCallback):
    def __init__(self):
        self.origin = 0
        self.interval_exit = False
        self.step_started = None
        self.step_seconds = []

    def on_train_begin(self, args, state, control, **kwargs):
        self.origin = int(state.global_step)
        state.save_steps = int(args.save_steps)
        state.logging_steps = int(args.logging_steps)
        target = self.origin + SEGMENT
        if target >= int(state.max_steps):
            print(f"final cycle  {self.origin} -> {state.max_steps}", flush=True)
        else:
            print(
                f"cycle  {self.origin} -> {target}   of {state.max_steps}   then save and exit",
                flush=True,
            )
        return control

    def on_step_begin(self, args, state, control, **kwargs):
        self.step_started = time.perf_counter()
        return control

    def on_step_end(self, args, state, control, **kwargs):
        now = time.perf_counter()
        if self.step_started is None:
            last = 0.0
        else:
            last = now - self.step_started
        self.step_started = None
        self.step_seconds.append(last)
        print(
            format_step(
                int(state.global_step),
                int(state.max_steps),
                float(state.epoch or 0.0),
                self.origin,
                self.step_seconds,
            ),
            flush=True,
        )
        done = int(state.global_step) - self.origin
        finished = int(state.global_step) >= int(state.max_steps)
        if done > 0 and done % SEGMENT == 0 and not finished:
            control.should_save = True
            control.should_training_stop = True
            self.interval_exit = True
        return control

    def on_log(self, args, state, control, logs=None, **kwargs):
        if not logs or "loss" not in logs:
            return control
        loss = as_float(logs.get("loss"))
        parts = [f"      loss {loss:.4f}"]
        grad = as_float(logs.get("grad_norm"))
        if grad is not None:
            parts.append(f"grad {grad:.3f}")
        learning_rate = as_float(logs.get("learning_rate"))
        if learning_rate is not None:
            parts.append(f"lr {learning_rate:.3e}")
        print("   ".join(parts), flush=True)
        return control

    def on_save(self, args, state, control, **kwargs):
        path = Path(args.output_dir) / f"checkpoint-{state.global_step}" / "objective.txt"
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(OBJECTIVE + "\n", encoding="utf-8")
        print(f"      saved checkpoint-{state.global_step}", flush=True)
        if self.interval_exit:
            print("      exit, next cycle starts from this checkpoint", flush=True)
        return control


def main():
    print("offline hub, load tokenizer", flush=True)
    tools, rows = load_rows()
    tokenizer = AutoTokenizer.from_pretrained(
        BASE,
        revision=BASE_REVISION,
        trust_remote_code=False,
        local_files_only=True,
    )
    tokenizer.chat_template = TEMPLATE.read_text(encoding="utf-8")
    if tokenizer.pad_token_id is None or tokenizer.pad_token in {None, "<|vision_pad|>"}:
        tokenizer.pad_token = tokenizer.eos_token
    pairs, longest = build_pairs(tokenizer, tools, rows)
    print(f"traces {len(rows)} pairs {len(pairs)} longest {longest}", flush=True)
    print(
        "tf32 sdpa alloc " + os.environ.get("PYTORCH_CUDA_ALLOC_CONF", ""),
        flush=True,
    )
    preview = ADAPTER.parent / "train-preview.txt"
    preview.parent.mkdir(parents=True, exist_ok=True)
    sample = pairs[0]
    text = tokenizer.decode(sample["input_ids"], skip_special_tokens=False)
    target = tokenizer.decode(
        [token for token in sample["labels"] if token != -100], skip_special_tokens=False
    )
    preview.write_text(text + "\n\n----- TARGET -----\n\n" + target, encoding="utf-8")
    if os.environ.get("UNDINE_PREVIEW_ONLY") == "1":
        print("preview only", flush=True)
        return

    # The cached model already stores nf4, double quant, and bfloat16 compute.
    # Passing another BitsAndBytesConfig is ignored and prints a warning.
    print("loading base model", flush=True)
    model = AutoModelForCausalLM.from_pretrained(
        BASE,
        revision=BASE_REVISION,
        device_map={"": 0},
        dtype=torch.bfloat16,
        attn_implementation="sdpa",
        trust_remote_code=False,
        local_files_only=True,
    )
    model.config.use_cache = False
    model.enable_input_require_grads()
    model.gradient_checkpointing_enable(gradient_checkpointing_kwargs={"use_reentrant": False})
    model = get_peft_model(
        model,
        LoraConfig(
            r=8,
            lora_alpha=16,
            lora_dropout=0.05,
            bias="none",
            task_type="CAUSAL_LM",
            target_modules=["q_proj", "k_proj", "v_proj", "o_proj"],
        ),
    )
    model = keep_adapter_weights_only(model)
    print(f"fresh LoRA on {BASE} revision {BASE_REVISION}", flush=True)
    model.print_trainable_parameters()
    args = TrainingArguments(
        output_dir=str(CHECKPOINTS),
        per_device_train_batch_size=1,
        gradient_accumulation_steps=4,
        num_train_epochs=1,
        learning_rate=2e-5,
        lr_scheduler_type="cosine",
        warmup_steps=0.03,
        bf16=True,
        tf32=True,
        logging_steps=1,
        logging_first_step=True,
        save_strategy="steps",
        save_steps=SEGMENT,
        disable_tqdm=True,
        save_total_limit=16,
        # A process resumed on a multiple of this interval cleared the CUDA
        # cache on its first step and then ran the whole segment several times
        # slower. The process exits every SEGMENT steps, which releases the
        # allocator without that clear.
        optim="paged_adamw_8bit",
        gradient_checkpointing=False,
        report_to="none",
        remove_unused_columns=False,
        max_grad_norm=1.0,
        dataloader_pin_memory=True,
        seed=7,
    )
    stamp = Stamp()
    trainer = Trainer(
        model=model,
        args=args,
        train_dataset=pairs,
        data_collator=Collator(tokenizer.pad_token_id),
        callbacks=[stamp],
    )
    trainer.remove_callback(PrinterCallback)
    resume = latest_checkpoint(CHECKPOINTS)
    if resume is None:
        print("resume none", flush=True)
    else:
        align_checkpoint_schedule(resume, SEGMENT, 1)
        print(f"resume {resume}", flush=True)
    result = trainer.train(resume_from_checkpoint=resume)
    if stamp.interval_exit:
        print(f"interval exit step {int(trainer.state.global_step)}", flush=True)
        # The checkpoint is already on disk. Skipping destructors avoids a CUDA
        # teardown that keeps the process, and the GPU, up for the next cycle.
        os._exit(0)
    print(f"train_loss {result.training_loss}", flush=True)
    ADAPTER.mkdir(parents=True, exist_ok=True)
    model.save_pretrained(ADAPTER)
    tokenizer.save_pretrained(ADAPTER)
    config_path = ADAPTER / "adapter_config.json"
    config = json.loads(config_path.read_text(encoding="utf-8"))
    config["base_model_name_or_path"] = "deepseek-ai/DeepSeek-R1-0528-Qwen3-8B"
    config_path.write_text(json.dumps(config, indent=2) + "\n", encoding="utf-8")
    export_gguf()
    print(f"adapter {ADAPTER}", flush=True)


def export_gguf():
    convert = ROOT / "tools" / "llama.cpp-b11669" / "convert_lora_to_gguf.py"
    base = ROOT / "tools" / "base-config"
    out = ROOT / "models" / "undine-lora.gguf"
    if not (base / "config.json").is_file():
        raise RuntimeError(f"missing {base / 'config.json'}")
    subprocess.run(
        [
            sys.executable,
            str(convert),
            "--base",
            str(base),
            "--outfile",
            str(out),
            "--outtype",
            "f16",
            str(ADAPTER),
        ],
        check=True,
    )
    print(f"gguf {out}", flush=True)


if __name__ == "__main__":
    os.environ.setdefault("TOKENIZERS_PARALLELISM", "false")
    main()
