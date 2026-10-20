# QLoRA on DeepSeek-R1-Distill-Qwen-7B from data/agent-traces.jsonl.
# The chat template is data/deepseek-r1-chat.jinja, the same file llama-server loads.
# llama-server is started with --reasoning off, which sets enable_thinking=false.
# The chat template then closes the forced-open think block, and the labels are
# only the following assistant turn.

import json
import os
from pathlib import Path

import torch
from peft import LoraConfig, get_peft_model
from transformers import (
    AutoModelForCausalLM,
    AutoTokenizer,
    BitsAndBytesConfig,
    Trainer,
    TrainingArguments,
)

ROOT = Path(__file__).resolve().parents[1]
TRACES = ROOT / "data" / "agent-traces.jsonl"
TOOLS = ROOT / "data" / "agent-tools.json"
TEMPLATE = ROOT / "data" / "deepseek-r1-chat.jinja"
BASE = "unsloth/DeepSeek-R1-Distill-Qwen-7B-bnb-4bit"
BASE_REVISION = "5c46879548e720d7b7d640251a09926b92627fcd"
ADAPTER = ROOT / "models" / "undine-lora"
LIMIT = 4096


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
        enable_thinking=False,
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
            header = "<｜Assistant｜>"
            if not prompt.endswith("</think>\n") or not piece.startswith(header):
                raise RuntimeError("chat template and --reasoning off prompt diverged")
            piece = piece[len(header) :]
            if not piece:
                raise RuntimeError("empty assistant target")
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


def main():
    tools, rows = load_rows()
    tokenizer = AutoTokenizer.from_pretrained(BASE, revision=BASE_REVISION, trust_remote_code=False)
    tokenizer.chat_template = TEMPLATE.read_text(encoding="utf-8")
    if tokenizer.pad_token_id is None or tokenizer.pad_token in {None, "<|vision_pad|>"}:
        tokenizer.pad_token = tokenizer.eos_token
    pairs, longest = build_pairs(tokenizer, tools, rows)
    print(f"traces {len(rows)} pairs {len(pairs)} longest {longest}", flush=True)
    preview = ADAPTER.parent / "train-preview.txt"
    preview.parent.mkdir(parents=True, exist_ok=True)
    sample = pairs[0]
    text = tokenizer.decode(sample["input_ids"], skip_special_tokens=False)
    target = tokenizer.decode(
        [token for token in sample["labels"] if token != -100], skip_special_tokens=False
    )
    preview.write_text(text + "\n\n----- TARGET -----\n\n" + target, encoding="utf-8")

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
    model.print_trainable_parameters()
    args = TrainingArguments(
        output_dir=str(ADAPTER.parent / "undine-lora-checkpoints"),
        per_device_train_batch_size=1,
        gradient_accumulation_steps=4,
        num_train_epochs=3,
        learning_rate=1e-4,
        lr_scheduler_type="cosine",
        warmup_steps=0.05,
        bf16=True,
        logging_steps=1,
        save_strategy="no",
        optim="paged_adamw_8bit",
        gradient_checkpointing=False,
        report_to="none",
        remove_unused_columns=False,
        max_grad_norm=1.0,
        dataloader_pin_memory=False,
        seed=7,
    )
    trainer = Trainer(model=model, args=args, train_dataset=pairs, data_collator=Collator(tokenizer.pad_token_id))
    result = trainer.train()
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
