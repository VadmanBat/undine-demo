# QLoRA on DeepSeek-R1-Distill-Qwen-7B from data/agent-traces.jsonl.
# The chat template is data/deepseek-r1-chat.jinja, the same file llama-server loads.
# llama-server is started with --reasoning on, so the prompt ends in an open think
# block. Labels cover that think text and the following tool call or answer.
# Checkpoints that do not carry this objective are not resumed.
#
# models/undine-lora is the previous adapter and is not read or overwritten.
# This run starts a new LoRA on the base model and writes models/undine-lora-points.

import os

os.environ.setdefault(
    "PYTORCH_CUDA_ALLOC_CONF",
    "expandable_segments:True,garbage_collection_threshold:0.8",
)
os.environ.setdefault(
    "PYTORCH_ALLOC_CONF",
    "expandable_segments:True,garbage_collection_threshold:0.8",
)

import json
from pathlib import Path

import torch
from peft import LoraConfig, get_peft_model
from transformers import (
    AutoModelForCausalLM,
    AutoTokenizer,
    BitsAndBytesConfig,
    Trainer,
    TrainerCallback,
    TrainingArguments,
)

ROOT = Path(__file__).resolve().parents[1]
TRACES = ROOT / "data" / "agent-traces.jsonl"
TOOLS = ROOT / "data" / "agent-tools.json"
TEMPLATE = ROOT / "data" / "deepseek-r1-chat.jinja"
BASE = "unsloth/DeepSeek-R1-Distill-Qwen-7B-bnb-4bit"
BASE_REVISION = "5c46879548e720d7b7d640251a09926b92627fcd"
PREVIOUS = ROOT / "models" / "undine-lora"
ADAPTER = ROOT / "models" / "undine-lora-points"
CHECKPOINTS = ADAPTER.parent / "undine-lora-points-checkpoints"
LIMIT = 4096
OBJECTIVE = "points-processes-v1"
HEADER = "<｜Assistant｜>"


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


class Stamp(TrainerCallback):
    def __init__(self):
        self.origin = 0

    def on_train_begin(self, args, state, control, **kwargs):
        # Resume loads save_steps from the checkpoint. Count ten steps from this
        # process, not from an absolute multiple of that stored interval.
        self.origin = int(state.global_step)
        state.save_steps = 1_000_000_000
        print(f"save every 10 optimizer steps from {self.origin}", flush=True)
        return control

    def on_step_end(self, args, state, control, **kwargs):
        done = int(state.global_step) - self.origin
        if done > 0 and done % 10 == 0:
            control.should_save = True
        return control

    def on_save(self, args, state, control, **kwargs):
        path = Path(args.output_dir) / f"checkpoint-{state.global_step}" / "objective.txt"
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(OBJECTIVE + "\n", encoding="utf-8")
        return control


def main():
    tools, rows = load_rows()
    tokenizer = AutoTokenizer.from_pretrained(BASE, revision=BASE_REVISION, trust_remote_code=False)
    tokenizer.chat_template = TEMPLATE.read_text(encoding="utf-8")
    if tokenizer.pad_token_id is None or tokenizer.pad_token in {None, "<|vision_pad|>"}:
        tokenizer.pad_token = tokenizer.eos_token
    pairs, longest = build_pairs(tokenizer, tools, rows)
    print(f"traces {len(rows)} pairs {len(pairs)} longest {longest}", flush=True)
    print(
        "speed tf32 sdpa empty_cache_steps 20 alloc "
        + os.environ.get("PYTORCH_CUDA_ALLOC_CONF", ""),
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

    quant = BitsAndBytesConfig(
        load_in_4bit=True,
        bnb_4bit_quant_type="nf4",
        bnb_4bit_use_double_quant=True,
        bnb_4bit_compute_dtype=torch.bfloat16,
    )
    model = AutoModelForCausalLM.from_pretrained(
        BASE,
        revision=BASE_REVISION,
        quantization_config=quant,
        device_map={"": 0},
        dtype=torch.bfloat16,
        attn_implementation="sdpa",
        trust_remote_code=False,
    )
    model.config.use_cache = False
    model.enable_input_require_grads()
    model.gradient_checkpointing_enable(gradient_checkpointing_kwargs={"use_reentrant": False})
    model = get_peft_model(
        model,
        LoraConfig(
            r=16,
            lora_alpha=32,
            lora_dropout=0.0,
            bias="none",
            task_type="CAUSAL_LM",
            target_modules=["q_proj", "k_proj", "v_proj", "o_proj", "gate_proj", "up_proj", "down_proj"],
        ),
    )
    if ADAPTER.resolve() == PREVIOUS.resolve():
        raise RuntimeError("refusing to overwrite models/undine-lora")
    print(f"fresh LoRA on {BASE} revision {BASE_REVISION}", flush=True)
    print(f"old adapter left untouched at {PREVIOUS}", flush=True)
    model.print_trainable_parameters()
    args = TrainingArguments(
        output_dir=str(CHECKPOINTS),
        per_device_train_batch_size=1,
        gradient_accumulation_steps=4,
        num_train_epochs=3,
        learning_rate=1e-4,
        lr_scheduler_type="cosine",
        warmup_steps=0.05,
        bf16=True,
        tf32=True,
        logging_steps=5,
        logging_first_step=True,
        save_strategy="steps",
        save_steps=10,
        save_total_limit=16,
        torch_empty_cache_steps=20,
        optim="paged_adamw_8bit",
        gradient_checkpointing=False,
        report_to="none",
        remove_unused_columns=False,
        max_grad_norm=1.0,
        dataloader_pin_memory=True,
        seed=7,
    )
    trainer = Trainer(
        model=model,
        args=args,
        train_dataset=pairs,
        data_collator=Collator(tokenizer.pad_token_id),
        callbacks=[Stamp()],
    )
    resume = latest_checkpoint(CHECKPOINTS)
    if resume is None:
        print("resume none", flush=True)
    else:
        print(f"resume {resume}", flush=True)
    result = trainer.train(resume_from_checkpoint=resume)
    print(f"train_loss {result.training_loss}", flush=True)
    ADAPTER.mkdir(parents=True, exist_ok=True)
    model.save_pretrained(ADAPTER)
    tokenizer.save_pretrained(ADAPTER)
    config_path = ADAPTER / "adapter_config.json"
    config = json.loads(config_path.read_text(encoding="utf-8"))
    config["base_model_name_or_path"] = "deepseek-ai/DeepSeek-R1-Distill-Qwen-7B"
    config_path.write_text(json.dumps(config, indent=2), encoding="utf-8")
    print(f"adapter {ADAPTER}", flush=True)


if __name__ == "__main__":
    os.environ.setdefault("TOKENIZERS_PARALLELISM", "false")
    main()
