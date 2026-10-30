# Build data/agent-traces.jsonl from live IAPWS and formula tools.
# Domain numbers come from tool JSON. A product, sum, difference or quotient of
# those numbers is kept when the question asks for it.

import json
import re
import subprocess
from pathlib import Path

from speech import add_speech

ROOT = Path(__file__).resolve().parents[1]
EXE = ROOT / "cmake-build-debug" / "undine-demo.exe"
TRACES = ROOT / "data" / "agent-traces.jsonl"
SOLVER = (ROOT / "data" / "system-solver.txt").read_text(encoding="utf-8").strip()
TUTOR = (ROOT / "data" / "system-tutor.txt").read_text(encoding="utf-8").strip()

LABELS = {
    "phase": "Фаза: {}",
    "phase2": "Фаза на выходе: {}",
    "region": "Область формулировки: {}",
    "T_C": "Температура {} °C",
    "T1_C": "Температура точки 1 {} °C",
    "T2_C": "Температура точки 2 {} °C",
    "p_MPa": "Давление {} МПа",
    "p2_MPa": "Давление точки 2 {} МПа",
    "x": "Сухость {}",
    "x1": "Сухость точки 1 {}",
    "x2": "Сухость точки 2 {}",
    "h_kJ_kg": "Энтальпия {} кДж/кг",
    "h1_kJ_kg": "Энтальпия точки 1 {} кДж/кг",
    "h2_kJ_kg": "Энтальпия точки 2 {} кДж/кг",
    "s_kJ_kgK": "Энтропия {} кДж/(кг·К)",
    "u_kJ_kg": "Внутренняя энергия {} кДж/кг",
    "u1_kJ_kg": "Внутренняя энергия точки 1 {} кДж/кг",
    "u2_kJ_kg": "Внутренняя энергия точки 2 {} кДж/кг",
    "rho_kg_m3": "Плотность {} кг/м³",
    "v_m3_kg": "Удельный объём {} м³/кг",
    "v1_m3_kg": "Начальный удельный объём {} м³/кг",
    "v2_m3_kg": "Конечный удельный объём {} м³/кг",
    "cp_kJ_kgK": "Изобарная теплоёмкость {} кДж/(кг·К)",
    "w_m_s": "Скорость звука {} м/с",
    "h_liquid_kJ_kg": "Энтальпия жидкости на насыщении {} кДж/кг",
    "h_vapor_kJ_kg": "Энтальпия пара на насыщении {} кДж/кг",
    "s_liquid_kJ_kgK": "Энтропия жидкости {} кДж/(кг·К)",
    "s_vapor_kJ_kgK": "Энтропия пара {} кДж/(кг·К)",
    "rho_liquid_kg_m3": "Плотность жидкости {} кг/м³",
    "rho_vapor_kg_m3": "Плотность пара {} кг/м³",
    "u_liquid_kJ_kg": "Внутренняя энергия жидкости {} кДж/кг",
    "u_vapor_kJ_kg": "Внутренняя энергия пара {} кДж/кг",
    "l_kJ_kg": "Удельная техническая работа {} кДж/кг",
    "Q_kJ": "Теплота на заданную массу {} кДж",
    "dU_kJ": "Изменение внутренней энергии {} кДж",
    "L_kJ": "Работа на заданную массу {} кДж",
    "m_kg": "Масса {} кг",
    "alpha_W_m2K": "Коэффициент теплоотдачи {} Вт/(м²·К)",
    "q_W_m2": "Тепловой поток {} Вт/м²",
    "dp_Pa": "Перепад давления {} Па",
    "Re": "Число Рейнольдса {}",
    "Pr": "Число Прандтля {}",
    "lambda_darcy": "Коэффициент трения Дарси {}",
    "N_W": "Мощность {} Вт",
    "Q_W": "Тепловой поток или мощность {} Вт",
    "LMTD_K": "Среднелогарифмический напор {} К",
    "dT_K": "Перепад температуры {} К",
    "P_over_P0": "Доля мощности {}",
    "d_h_m": "Гидравлический диаметр {} м",
    "alpha": "Объёмное паросодержание {}",
    "H_m": "Напор {} м",
    "Nu": "Число Нуссельта {}",
    "G_kg_m2s": "Массовая скорость {} кг/(м²·с)",
    "id": "Формула {}",
    "note": "{}",
    "title": "{}",
    "body": "{}",
    "cite": "Источник: {}",
    "next_tool": "Дальше: {}",
    "error": "{}",
}


def fmt(value):
    if isinstance(value, bool):
        return str(value)
    if isinstance(value, int) and not isinstance(value, bool):
        return str(value)
    if isinstance(value, float):
        text = f"{value:.8g}"
    else:
        text = str(value)
    return text.replace(".", ",")


def comma(value):
    return str(value).replace(".", ",")


class Tools:
    def __init__(self, exe):
        self.proc = subprocess.Popen(
            [str(exe), "--run-tools"],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )

    def call(self, name, arguments):
        payload = json.dumps({"name": name, "arguments": arguments}, ensure_ascii=False) + "\n"
        self.proc.stdin.write(payload.encode("utf-8"))
        self.proc.stdin.flush()
        line = self.proc.stdout.readline()
        if not line:
            err = self.proc.stderr.read().decode("utf-8", errors="replace")
            raise RuntimeError(f"tool process ended: {err[:500]}")
        raw = line.decode("utf-8").strip()
        return raw, json.loads(raw)

    def close(self):
        if self.proc.stdin:
            self.proc.stdin.close()
        self.proc.wait(timeout=10)


SKIP_UNLESS_ASKED = {"id", "note", "cite", "next_tool", "source", "query", "cards"}


def show(obj, keys=None):
    items = obj.items() if keys is None else ((key, obj.get(key)) for key in keys)
    parts = []
    for key, value in items:
        if keys is None and key in SKIP_UNLESS_ASKED:
            continue
        if value is None or value == "" or isinstance(value, (dict, list)):
            continue
        if keys is not None and key not in obj:
            continue
        label = LABELS.get(key)
        text = comma(value)
        if label is None:
            parts.append(f"{key}: {text}")
        elif "{}" in label:
            parts.append(label.format(text))
        else:
            parts.append(f"{label}: {text}")
    return ". ".join(parts) + ("." if parts else "")


def call_message(name, arguments, call_id, think):
    return {
        "role": "assistant",
        "content": None,
        "tool_calls": [
            {
                "id": call_id,
                "type": "function",
                "function": {
                    "name": name,
                    "arguments": json.dumps(arguments, ensure_ascii=False, separators=(",", ":")),
                },
            }
        ],
        "think": think,
    }


def assemble(profile, question, steps, answer, final_think, kind):
    system = SOLVER if profile == "solver" else TUTOR
    messages = [
        {"role": "system", "content": system},
        {"role": "user", "content": question},
    ]
    for index, step in enumerate(steps, start=1):
        call_id = f"call_{index}"
        messages.append(call_message(step["name"], step["arguments"], call_id, step["think"]))
        messages.append(
            {
                "role": "tool",
                "tool_call_id": call_id,
                "name": step["name"],
                "content": step["raw"],
            }
        )
    messages.append({"role": "assistant", "content": answer, "think": final_think})
    return {"profile": profile, "kind": kind, "messages": messages}


class Book:
    def __init__(self):
        self.rows = []
        self.seen = {}
        self.questions = set()
        self.dropped = 0

    def add(self, profile, question, steps, answer, final_think, kind, tool):
        if not answer or not final_think.strip() or question in self.questions:
            self.dropped += 1
            return
        self.questions.add(question)
        key = (tool, re.sub(r"\d+(?:[.,]\d+)?", "#", re.sub(r"\s+", " ", question)).strip())
        count = self.seen.get(key, 0)
        if count >= 3:
            self.dropped += 1
            return
        self.seen[key] = count + 1
        self.rows.append(assemble(profile, question, steps, answer, final_think, kind))

    def add_dialog(self, profile, messages, kind):
        if not messages:
            self.dropped += 1
            return
        question = messages[0].get("content") or ""
        if not question or question in self.questions:
            self.dropped += 1
            return
        self.questions.add(question)
        system = SOLVER if profile == "solver" else TUTOR
        self.rows.append(
            {
                "profile": profile,
                "kind": kind,
                "messages": [{"role": "system", "content": system}] + messages,
            }
        )


def nums_of(text):
    found = []
    for token in re.findall(r"\d+(?:[.,]\d+)?(?:[eE][+-]?\d+)?", text):
        try:
            found.append(float(token.replace(",", ".")))
        except ValueError:
            continue
    return found


def near(value, item):
    return abs(value - item) <= 1e-4 * max(1.0, abs(item))


def number_allowed(value, allowed):
    if any(near(value, item) for item in allowed):
        return True
    for left in allowed:
        for right in allowed:
            candidates = [left + right, abs(left - right), left * right]
            if abs(right) > 1e-12:
                candidates.append(left / right)
            if any(near(value, item) for item in candidates):
                return True
    return False


def numbers_ok(row):
    messages = row["messages"]
    if row["kind"] in {"general", "bridge"} and not any(m.get("role") == "tool" for m in messages):
        return True
    allowed = []
    for message in messages:
        role = message.get("role")
        if role in {"user", "tool"}:
            allowed.extend(nums_of(message.get("content") or ""))
            continue
        if role != "assistant" or not message.get("content"):
            continue
        for value in nums_of(message["content"]):
            if not number_allowed(value, allowed):
                return False
    return True


OBJECTS = [
    "реакторе",
    "турбине",
    "баке",
    "насосе",
    "парогенераторе",
    "деаэраторе",
    "конденсаторе",
    "трубе",
    "цилиндре с поршнем",
    "теплообменнике",
    "сепараторе",
    "подогревателе",
    "аппарате «Вега-9»",
    "сосуде, которого нет ни в одном каталоге",
    "камере Р-4",
    "модуле «Сириус»",
    "криофоре",
    "барботёре",
    "коллекторе",
    "просто в точке без названия оборудования",
    "закрытом объёме",
    "канале охлаждения",
]

POINTS = [
    (0.1, 20),
    (0.1, 80),
    (0.2, 400),
    (0.3, 90),
    (0.5, 40),
    (0.6, 151),
    (1.0, 150),
    (1.2, 250),
    (1.6, 180),
    (2.5, 100),
    (3.0, 220),
    (4.0, 450),
    (6.0, 200),
    (6.0, 400),
    (7.5, 280),
    (8.0, 520),
    (10.0, 300),
    (10.0, 500),
    (12.5, 320),
    (13.0, 330),
    (15.5, 290),
    (15.5, 345),
    (16.0, 360),
    (18.0, 400),
    (22.0, 380),
    (25.0, 450),
]

WET = [
    (0.1, 0.02),
    (0.2, 0.95),
    (0.5, 0.3),
    (0.8, 1.0),
    (1.0, 0.85),
    (1.4, 0.0),
    (2.0, 0.5),
    (3.0, 0.12),
    (4.5, 0.7),
    (6.0, 0.99),
    (8.0, 0.4),
    (10.0, 0.2),
    (12.0, 1.0),
    (14.0, 0.05),
]

TX = [(100, 0.2), (120, 0.0), (150, 0.8), (180, 1.0), (200, 0.5), (230, 0.35), (260, 0.9), (290, 0.15)]

EXPANSIONS = [
    (1.0, 0.85, 0.1),
    (0.6, 0.97, 0.05),
    (2.0, 0.9, 0.2),
    (3.0, 0.8, 0.1),
    (4.0, 0.99, 0.4),
    (6.0, 0.95, 0.8),
    (8.0, 0.7, 1.0),
    (10.0, 0.5, 2.0),
    (12.0, 1.0, 0.5),
    (1.5, 0.4, 0.15),
    (5.0, 0.6, 0.3),
    (7.0, 0.2, 0.5),
]

HEATS = [
    (0.4, 0.2, 0.6, 180),
    (0.8, 0.5, 0.7, 300),
    (1.5, 1.2, 0.4, 250),
    (2.0, 0.3, 0.1, 400),
    (0.25, 2.0, 0.85, 350),
    (3.0, 0.8, 0.0, 220),
    (1.0, 6.0, 1.0, 400),
    (0.6, 1.0, 0.5, 500),
    (5.0, 0.15, 0.3, 160),
    (0.9, 3.5, 0.75, 280),
]

SUPER = [(10.0, 500, 0.5), (6.0, 400, 0.2), (4.0, 450, 0.1), (15.5, 500, 1.0), (8.0, 520, 0.4), (3.0, 400, 0.05)]


def think_point(why):
    return (
        "Это состояние одной точки, не имя аппарата. "
        + why
        + " Аргументы только из вопроса. Число свойства беру из функции, не из памяти."
    )


def think_done(what):
    return what


def add_call(book, tools, profile, kind, tool, question, name, arguments, think, keys, preface=""):
    raw, obj = tools.call(name, arguments)
    if "error" in obj and kind != "domain-error":
        return False
    answer = preface + show(obj, keys)
    if not answer.strip():
        return False
    book.add(
        profile,
        question,
        [{"name": name, "arguments": arguments, "raw": raw, "think": think}],
        answer,
        think_done(f"Функция {name} вернула запрошенные поля."),
        kind,
        tool,
    )
    return True


def build_domain(book, tools):
    profiles = ["solver", "tutor"]
    pt_keys = [
        ["phase", "h_kJ_kg", "s_kJ_kgK"],
        ["phase", "rho_kg_m3", "v_m3_kg"],
        ["u_kJ_kg", "h_kJ_kg", "cp_kJ_kgK"],
        ["phase", "w_m_s", "rho_kg_m3"],
    ]
    pt_asks = [
        "Дай фазу, энтальпию и энтропию.",
        "Нужны фаза, плотность и удельный объём.",
        "Запиши внутреннюю энергию, энтальпию и изобарную теплоёмкость, если она есть.",
        "Какая фаза, скорость звука и плотность?",
    ]
    for index, (pressure, temperature) in enumerate(POINTS):
        obj = OBJECTS[index % len(OBJECTS)]
        keys = pt_keys[index % 4]
        question = (
            f"Точка 1: {fmt(pressure)} МПа и {fmt(temperature)} °C. Место снятия — {obj}. {pt_asks[index % 4]}"
        )
        add_call(
            book,
            tools,
            profiles[index % 2],
            "domain",
            "props_pt",
            question,
            "props_pt",
            {"p_MPa": pressure, "T_C": temperature},
            think_point("Давление и температура заданы, сухости нет, значит props_pt."),
            keys,
            "Состояние снято по заданным давлению и температуре. ",
        )

    sat_p_asks = [
        "Какая температура на линии насыщения и энтальпии жидкости и пара?",
        "Нужны только температура кипения и плотности обеих ветвей.",
        "Дай давление, температуру насыщения и энтропии жидкости и пара.",
    ]
    sat_p_keys = [
        ["T_C", "h_liquid_kJ_kg", "h_vapor_kJ_kg"],
        ["T_C", "rho_liquid_kg_m3", "rho_vapor_kg_m3"],
        ["p_MPa", "T_C", "s_liquid_kJ_kgK", "s_vapor_kJ_kgK"],
    ]
    for index, pressure in enumerate([0.01, 0.05, 0.1, 0.2, 0.47, 1.0, 1.5, 2.2, 3.5, 6.0, 8.5, 10.0, 12.0, 14.5, 16.5]):
        slot = index % 3
        obj = OBJECTS[(index + 3) % len(OBJECTS)]
        question = f"Линия насыщения при {fmt(pressure)} МПа. Контекст: {obj}. {sat_p_asks[slot]}"
        add_call(
            book,
            tools,
            "solver" if index % 2 == 0 else "tutor",
            "domain",
            "sat_p",
            question,
            "sat_p",
            {"p_MPa": pressure},
            think_point("Спрошена линия насыщения по давлению. Это sat_p, не props_pt и не формула кризиса."),
            sat_p_keys[slot],
            "Давление задано. Температура кипения лежит на линии насыщения. ",
        )

    for index, temperature in enumerate([5, 40, 80, 99, 110, 140, 175, 210, 250, 285, 310, 340]):
        obj = OBJECTS[(index + 5) % len(OBJECTS)]
        keys = ["p_MPa", "T_C", "h_liquid_kJ_kg", "h_vapor_kJ_kg"] if index % 2 == 0 else [
            "p_MPa",
            "rho_liquid_kg_m3",
            "rho_vapor_kg_m3",
        ]
        ask = "Давление кипения и энтальпии ветвей." if index % 2 == 0 else "Давление кипения и плотности ветвей."
        question = f"Насыщение при {fmt(temperature)} °C. Где угодно, хоть в {obj}. {ask}"
        add_call(
            book,
            tools,
            "tutor" if index % 2 else "solver",
            "domain",
            "sat_t",
            question,
            "sat_t",
            {"T_C": temperature},
            think_point("Температура насыщения задана, давление кипения даёт sat_t."),
            keys,
            "Температура задана. Давление кипения лежит на линии насыщения. ",
        )

    px_sets = [
        (["phase", "h_kJ_kg", "s_kJ_kgK"], "Фаза, энтальпия и энтропия."),
        (["phase", "v_m3_kg", "u_kJ_kg"], "Удельный объём и внутренняя энергия."),
        (["x", "rho_kg_m3", "h_kJ_kg"], "Сухость, плотность и энтальпия."),
    ]
    for index, (pressure, quality) in enumerate(WET):
        keys, ask = px_sets[index % 3]
        obj = OBJECTS[(index + 1) % len(OBJECTS)]
        question = (
            f"Влажный пар, точка с давлением {fmt(pressure)} МПа и сухостью {fmt(quality)}. "
            f"Аппарат — {obj}. {ask}"
        )
        add_call(
            book,
            tools,
            "solver",
            "domain",
            "props_px",
            question,
            "props_px",
            {"p_MPa": pressure, "x": quality},
            think_point("Две координаты влажного пара — давление и сухость. Беру props_px, правило рычага считает функция."),
            keys,
            "Влажный пар задан давлением и сухостью. ",
        )

    for index, (temperature, quality) in enumerate(TX):
        obj = OBJECTS[(index + 8) % len(OBJECTS)]
        question = (
            f"Смесь при {fmt(temperature)} °C и сухости {fmt(quality)}. "
            f"Не важно, что это {obj}. Нужны фаза, энтальпия, энтропия и удельный объём."
        )
        add_call(
            book,
            tools,
            "tutor",
            "domain",
            "props_tx",
            question,
            "props_tx",
            {"T_C": temperature, "x": quality},
            think_point("Влажный пар задан температурой и сухостью. Это props_tx, не sat_t."),
            ["phase", "h_kJ_kg", "s_kJ_kgK", "v_m3_kg"],
            "Влажный пар задан температурой и сухостью. ",
        )

    probes = [(0.5, 40), (2, 250), (6, 400), (10, 500), (15.5, 300), (0.1, 99), (8, 200), (1, 180)]
    for index, (pressure, temperature) in enumerate(probes):
        raw, state = tools.call("props_pt", {"p_MPa": pressure, "T_C": temperature})
        if "error" in state:
            continue
        enthalpy = float(state["h_kJ_kg"])
        entropy = float(state["s_kJ_kgK"])
        obj = OBJECTS[(index + 4) % len(OBJECTS)]
        add_call(
            book,
            tools,
            "solver",
            "domain",
            "props_ph",
            f"В {obj} известны давление {fmt(pressure)} МПа и энтальпия {fmt(enthalpy)} кДж/кг. Найди фазу, температуру и энтропию.",
            "props_ph",
            {"p_MPa": pressure, "h_kJ_kg": enthalpy},
            think_point("Точка задана давлением и энтальпией. Температуру не выдумываю, её вернёт props_ph."),
            ["phase", "T_C", "s_kJ_kgK", "h_kJ_kg"],
            "Состояние восстановлено по давлению и энтальпии. ",
        )
        add_call(
            book,
            tools,
            "tutor",
            "domain",
            "props_ps",
            f"Точка 2 задана давлением {fmt(pressure)} МПа и энтропией {fmt(entropy)} кДж/(кг·К). Какая фаза, температура и энтальпия?",
            "props_ps",
            {"p_MPa": pressure, "s_kJ_kgK": entropy},
            think_point("Заданы давление и энтропия. Энтропия не сухость. Функция props_ps."),
            ["phase", "T_C", "h_kJ_kg", "s_kJ_kgK"],
            "Состояние восстановлено по давлению и энтропии. ",
        )
        add_call(
            book,
            tools,
            "solver",
            "domain",
            "props_hs",
            f"Известны только энтальпия {fmt(enthalpy)} кДж/кг и энтропия {fmt(entropy)} кДж/(кг·К). "
            f"Давления в вопросе нет. Найди давление, температуру и фазу. Контекст {obj} отбрось.",
            "props_hs",
            {"h_kJ_kg": enthalpy, "s_kJ_kgK": entropy},
            think_point("Нет ни давления, ни температуры. Пара h и s закрывает точку через props_hs."),
            ["phase", "p_MPa", "T_C", "h_kJ_kg"],
            "Состояние восстановлено по энтальпии и энтропии. ",
        )

    for index, (p1, quality, p2) in enumerate(EXPANSIONS):
        obj = OBJECTS[index % len(OBJECTS)]
        keys = (
            ["h1_kJ_kg", "h2_kJ_kg", "l_kJ_kg", "x2"]
            if index % 2 == 0
            else ["h1_kJ_kg", "s_kJ_kgK", "x2", "phase2", "l_kJ_kg"]
        )
        ask = (
            "Нужны энтальпии обеих точек, сухость на выходе и удельная работа."
            if index % 2 == 0
            else "Нужны энтальпия и энтропия старта, сухость и фаза финиша и работа."
        )
        question = (
            f"Изоэнтропный процесс: точка 1 — {fmt(p1)} МПа, сухость {fmt(quality)}; точка 2 — давление {fmt(p2)} МПа. "
            f"Это может быть {obj}, на процесс имя не влияет. {ask}"
        )
        add_call(
            book,
            tools,
            "solver" if index % 2 == 0 else "tutor",
            "domain",
            "isentropic_px",
            question,
            "isentropic_px",
            {"p1_MPa": p1, "x": quality, "p2_MPa": p2},
            "Сухость точки 1 задана, процесс изоэнтропный до другого давления. "
            "Одна функция isentropic_px. Сухость в энтропию не подставляю. Работу сам не вычитаю.",
            keys,
            "Энтропия точки 2 равна энтропии точки 1. Работа уже лежит в поле функции. ",
        )

    for index, (mass, pressure, quality, t2) in enumerate(HEATS):
        obj = OBJECTS[(index + 6) % len(OBJECTS)]
        keys = (
            ["v1_m3_kg", "h2_kJ_kg", "Q_kJ", "L_kJ"]
            if index % 2 == 0
            else ["h1_kJ_kg", "h2_kJ_kg", "dU_kJ", "Q_kJ", "L_kJ"]
        )
        question = (
            f"Изобарный процесс. Масса {fmt(mass)} кг, давление {fmt(pressure)} МПа, начальная сухость {fmt(quality)}, "
            f"конечная температура {fmt(t2)} °C. Оболочка — {obj}. "
            + ("Дай начальный удельный объём, конечную энтальпию, теплоту и работу." if index % 2 == 0 else "Дай энтальпии концов, изменение внутренней энергии, теплоту и работу.")
        )
        add_call(
            book,
            tools,
            "tutor" if index % 2 else "solver",
            "domain",
            "isobaric_heat",
            question,
            "isobaric_heat",
            {"m_kg": mass, "p_MPa": pressure, "x": quality, "T2_C": t2},
            "Давление постоянно, заданы масса, начальная сухость и температура второй точки. "
            "Одна функция isobaric_heat. Q, dU и L уже на всю массу, заново не умножаю.",
            keys,
            "Нагрев изобарный. Начальный объём не путаю с конечным, энтальпию не путаю с внутренней энергией. ",
        )

    for index, (pressure, temperature, p2) in enumerate(SUPER):
        raw, inlet = tools.call("props_pt", {"p_MPa": pressure, "T_C": temperature})
        if "error" in inlet or "s_kJ_kgK" not in inlet:
            continue
        entropy = float(inlet["s_kJ_kgK"])
        raw2, outlet = tools.call("props_ps", {"p_MPa": p2, "s_kJ_kgK": entropy})
        if "error" in outlet:
            continue
        obj = OBJECTS[(index + 2) % len(OBJECTS)]
        question = (
            f"Перегретый пар без сухости: точка 1 — {fmt(pressure)} МПа и {fmt(temperature)} °C, "
            f"изоэнтропно до давления {fmt(p2)} МПа. Контекст {obj}. Фаза, энтальпия и энтропия точки 2."
        )
        answer = (
            f"Точка 1: энтальпия {comma(inlet['h_kJ_kg'])} кДж/кг, энтропия {comma(inlet['s_kJ_kgK'])} кДж/(кг·К). "
            + show(outlet, ["phase", "h_kJ_kg", "s_kJ_kgK", "T_C"])
        )
        book.add(
            "solver",
            question,
            [
                {
                    "name": "props_pt",
                    "arguments": {"p_MPa": pressure, "T_C": temperature},
                    "raw": raw,
                    "think": "Сухости на входе нет, isentropic_px не вызываю и ноль не подставляю. Сначала props_pt, из ответа возьму энтропию.",
                },
                {
                    "name": "props_ps",
                    "arguments": {"p_MPa": p2, "s_kJ_kgK": entropy},
                    "raw": raw2,
                    "think": "Энтропия уже в ответе первой функции. Это не сухость. Вторая точка — props_ps при давлении выхода.",
                },
            ],
            answer,
            think_done("Обе точки сняты функциями. Разность энтальпий в этот ответ не входит: её не спрашивали."),
            "domain",
            "props_pt+props_ps",
        )

    formula_cases = [
        ("reynolds", {"id": "reynolds", "p_MPa": 15, "T_C": 300, "d_m": 0.01, "G": 3000}, "Число Рейнольдса потока при 15 МПа, 300 °C, диаметр 0,01 м, массовая скорость 3000 кг/(м²·с)."),
        ("reynolds", {"id": "reynolds", "p_MPa": 0.5, "T_C": 40, "d_m": 0.05, "G": 200}, "Re и Pr воды при 0,5 МПа и 40 °C в трубе диаметром 0,05 м, G = 200 кг/(м²·с)."),
        ("mass_flux", {"id": "mass_flux", "m_kg_s": 12.5, "A_m2": 0.004}, "Массовая скорость при расходе 12,5 кг/с и площади 0,004 м²."),
        ("bundle_dh", {"id": "bundle_dh", "d_rod_m": 0.0091, "pitch_m": 0.0128, "lattice": "tri"}, "Гидравлический диаметр треугольной ячейки: стержень 0,0091 м, шаг 0,0128 м."),
        ("bundle_dh", {"id": "bundle_dh", "d_rod_m": 0.0095, "pitch_m": 0.0126, "lattice": "square"}, "Гидравлический диаметр квадратной ячейки: стержень 0,0095 м, шаг 0,0126 м."),
        ("darcy", {"id": "darcy", "p_MPa": 15, "T_C": 300, "d_m": 0.01, "G": 3000, "L_m": 4}, "Потеря давления по Дарси на 4 м: 15 МПа, 300 °C, d = 0,01 м, G = 3000 кг/(м²·с)."),
        ("darcy", {"id": "darcy", "p_MPa": 0.2, "T_C": 50, "d_m": 0.02, "G": 400, "L_m": 12, "eps_m": 0.00005}, "Дарси с шероховатостью 0,05 мм: 0,2 МПа, 50 °C, d = 0,02 м, G = 400, длина 12 м."),
        ("blasius", {"id": "blasius", "Re": 80000}, "Коэффициент трения Дарси по Блазиусу при Re = 80000."),
        ("filonenko", {"id": "filonenko", "Re": 250000}, "Коэффициент трения Филоненко при Re = 250000."),
        ("haaland", {"id": "haaland", "Re": 100000, "d_m": 0.02, "eps_m": 0.00004}, "Хааланд: Re = 100000, диаметр 0,02 м, шероховатость 0,04 мм."),
        ("loss", {"id": "loss", "xi": 0.5, "rho": 800, "v_m_s": 3}, "Местное сопротивление: ξ = 0,5, плотность 800 кг/м³, скорость 3 м/с."),
        ("expansion", {"id": "expansion", "A1_m2": 0.002, "A2_m2": 0.006, "rho": 900, "v1_m_s": 4}, "Внезапное расширение: узкое сечение 0,002 м², широкое 0,006 м², плотность 900 кг/м³, скорость в узком 4 м/с."),
        ("head", {"id": "head", "dz_m": 8, "p_MPa": 12, "T_C": 280}, "Нивелирный перепад столба 8 м при состоянии 12 МПа и 280 °C."),
        ("head", {"id": "head", "dz_m": 2.5, "p_MPa": 0.1, "T_C": 20}, "Нивелирный перепад 2,5 м при 0,1 МПа и 20 °C."),
        ("accel", {"id": "accel", "G": 2000, "rho1": 750, "rho2": 80}, "Ускорение потока: G = 2000 кг/(м²·с), плотность была 750 кг/м³, стала 80 кг/м³."),
        ("joukowsky", {"id": "joukowsky", "p_MPa": 10, "T_C": 280, "dv_m_s": 1.5}, "Гидравлический удар: состояние 10 МПа и 280 °C, изменение скорости 1,5 м/с."),
        ("dittus_boelter", {"id": "dittus_boelter", "p_MPa": 15, "T_C": 300, "d_m": 0.01, "G": 3000, "heat": 1}, "Диттус–Боелтер, нагрев: 15 МПа, 300 °C, d = 0,01 м, G = 3000 кг/(м²·с)."),
        ("dittus_boelter", {"id": "dittus_boelter", "p_MPa": 0.5, "T_C": 60, "d_m": 0.02, "G": 800, "heat": 0}, "Диттус–Боелтер, охлаждение: 0,5 МПа, 60 °C, d = 0,02 м, G = 800 кг/(м²·с)."),
        ("mikheev", {"id": "mikheev", "p_MPa": 15, "T_C": 300, "d_m": 0.01, "G": 3000, "Tw_C": 320}, "Михеев: 15 МПа, 300 °C, стенка 320 °C, d = 0,01 м, G = 3000 кг/(м²·с)."),
        ("gnielinski", {"id": "gnielinski", "p_MPa": 15, "T_C": 300, "d_m": 0.01, "G": 3000}, "Гниелински: 15 МПа, 300 °C, d = 0,01 м, G = 3000 кг/(м²·с)."),
        ("petukhov", {"id": "petukhov", "p_MPa": 10, "T_C": 280, "d_m": 0.012, "G": 2500}, "Петухов: 10 МПа, 280 °C, d = 0,012 м, G = 2500 кг/(м²·с)."),
        ("laminar_nu", {"id": "laminar_nu", "p_MPa": 0.2, "T_C": 30, "d_m": 0.01, "G": 20, "heat_flux_bc": 1}, "Стабилизированный ламинарный Nu при постоянном тепловом потоке: 0,2 МПа, 30 °C, d = 0,01 м, G = 20."),
        ("churchill_plate", {"id": "churchill_plate", "p_MPa": 0.1, "T_C": 40, "Tw_C": 80, "L_m": 0.5}, "Свободная конвекция на вертикальной пластине 0,5 м: воздух нет, вода 0,1 МПа, 40 °C, стенка 80 °C."),
        ("churchill_cyl", {"id": "churchill_cyl", "p_MPa": 0.1, "T_C": 30, "Tw_C": 70, "d_m": 0.04}, "Свободная конвекция на горизонтальном цилиндре диаметром 0,04 м: вода 0,1 МПа, 30 °C, стенка 70 °C."),
        ("newton", {"id": "newton", "alpha_W_m2K": 2500, "dT_K": 12}, "Закон Ньютона: коэффициент 2500 Вт/(м²·К), перепад 12 К. Найди поток."),
        ("newton", {"id": "newton", "q_W_m2": 40000, "dT_K": 8}, "Закон Ньютона: поток 40000 Вт/м², перепад 8 К. Найди коэффициент."),
        ("rohsenow", {"id": "rohsenow", "p_MPa": 0.1, "dT_K": 8}, "Пузырьковое кипение Розенау при 0,1 МПа и перегреве стенки 8 К."),
        ("jens_lottes", {"id": "jens_lottes", "p_MPa": 7, "q_W_m2": 500000}, "Перегрев стенки по Jens–Lottes: 7 МПа, поток 500000 Вт/м²."),
        ("kutateladze", {"id": "kutateladze", "p_MPa": 0.1}, "Кризис кипения в большом объёме по Кутателадзе при 0,1 МПа."),
        ("kutateladze", {"id": "kutateladze", "p_MPa": 1.0}, "Кризис в большом объёме по Кутателадзе при 1 МПа."),
        ("zuber", {"id": "zuber", "p_MPa": 0.5}, "Кризис в большом объёме по Зуберу при 0,5 МПа."),
        ("biasi", {"id": "biasi", "p_MPa": 7, "d_m": 0.01, "G": 2000, "x": 0.2}, "Критический поток Biasi в круглой трубе: 7 МПа, d = 0,01 м, G = 2000 кг/(м²·с), сухость 0,2."),
        ("saha_zuber", {"id": "saha_zuber", "p_MPa": 7, "T_C": 280, "q_W_m2": 400000, "d_m": 0.01, "G": 1500}, "Начало значительного паросодержания, Saha–Zuber: 7 МПа, 280 °C, поток 400000 Вт/м², d = 0,01 м, G = 1500."),
        ("dnbr", {"id": "dnbr", "q_chf_W_m2": 3000000, "q_W_m2": 1000000}, "Запас DNBR при критическом потоке 3000000 Вт/м² и местном 1000000 Вт/м²."),
        ("hom_drop", {"id": "hom_drop", "p_MPa": 4, "x": 0.2, "d_m": 0.012, "G": 1000, "L_m": 3}, "Гомогенное трение: 4 МПа, сухость 0,2, d = 0,012 м, G = 1000, длина 3 м."),
        ("lockhart", {"id": "lockhart", "p_MPa": 2, "x": 0.1, "d_m": 0.02, "G": 800, "L_m": 5}, "Локхарт–Мартинелли: 2 МПа, сухость 0,1, d = 0,02 м, G = 800, длина 5 м."),
        ("friedel", {"id": "friedel", "p_MPa": 5, "x": 0.15, "d_m": 0.01, "G": 1200, "L_m": 2}, "Множитель Фриделя: 5 МПа, сухость 0,15, d = 0,01 м, G = 1200, длина 2 м."),
        ("void_hom", {"id": "void_hom", "p_MPa": 4, "x": 0.2}, "Гомогенное объёмное паросодержание при 4 МПа и сухости 0,2."),
        ("void_armand", {"id": "void_armand", "p_MPa": 7, "x": 0.1}, "Паросодержание по Арманду при 7 МПа и сухости 0,1."),
        ("void_drift", {"id": "void_drift", "p_MPa": 1, "x": 0.05, "G": 400}, "Дрейф Зубера–Финдли: 1 МПа, сухость 0,05, G = 400 кг/(м²·с)."),
        ("lmtd", {"id": "lmtd", "dT1_K": 30, "dT2_K": 12}, "Среднелогарифмический напор при концевых перепадах 30 К и 12 К."),
        ("lmtd", {"id": "lmtd", "dT1_K": 40, "dT2_K": 10}, "Среднелогарифмический напор при перепадах 40 К и 10 К."),
        ("ntu", {"id": "ntu", "NTU": 2.5, "Cr": 0.6, "kind": "counter"}, "Эффективность противотока при NTU = 2,5 и отношении теплоёмкостей 0,6."),
        ("ntu", {"id": "ntu", "NTU": 1.2, "Cr": 1, "kind": "evap"}, "Эффективность испарителя или конденсатора при NTU = 1,2."),
        ("tube_u", {"id": "tube_u", "d_i_m": 0.016, "d_o_m": 0.02, "alpha_i": 8000, "alpha_o": 4000, "lambda_W_mK": 40, "R_foul_m2K_W": 0.0001}, "Коэффициент теплопередачи трубы: внутренний диаметр 0,016 м, наружный 0,02 м, альфа внутри 8000, снаружи 4000, λ = 40 Вт/(м·К), загрязнение 0,0001 м²·К/Вт."),
        ("nusselt_plate", {"id": "nusselt_plate", "p_MPa": 0.1, "dT_K": 10, "L_m": 0.8}, "Плёночная конденсация на вертикальной стенке высотой 0,8 м: насыщение 0,1 МПа, перепад 10 К."),
        ("nusselt_tube", {"id": "nusselt_tube", "p_MPa": 0.2, "dT_K": 6, "d_m": 0.016, "n_rows": 1}, "Плёнка Нуссельта на одной горизонтальной трубе: 0,2 МПа, перепад 6 К, диаметр 0,016 м."),
        ("shah_cond", {"id": "shah_cond", "p_MPa": 0.8, "x": 0.6, "d_m": 0.014, "G": 200}, "Конденсация в трубе по Шаху: 0,8 МПа, сухость 0,6, d = 0,014 м, G = 200 кг/(м²·с)."),
        ("rankine", {"id": "rankine", "p1_MPa": 6, "p2_MPa": 0.1, "x": 0.99, "eta_oi": 0.85}, "Изоэнтропный перепад с внутренним КПД 0,85: старт 6 МПа и сухость 0,99, финиш 0,1 МПа."),
        ("rankine", {"id": "rankine", "p1_MPa": 10, "p2_MPa": 0.5, "T1_C": 500, "eta_oi": 0.9, "h_fw_kJ_kg": 800}, "Перегретый старт 10 МПа и 500 °C, давление конца 0,5 МПа, КПД 0,9, энтальпия питательной воды 800 кДж/кг."),
        ("pump", {"id": "pump", "Q_m3_s": 0.2, "dp_Pa": 1500000, "eta": 0.75}, "Мощность нагнетателя: расход 0,2 м³/с, перепад 1,5 МПа, КПД 0,75."),
        ("pump", {"id": "pump", "Q_m3_s": 0.5, "dp_Pa": 2000000, "eta": 0.8}, "Мощность нагнетателя: расход 0,5 м³/с, перепад 2 МПа, КПД 0,8."),
        ("npsh", {"id": "npsh", "p_in_MPa": 0.3, "v_m_s": 2, "p_MPa": 0.1, "T_C": 40}, "Кавитационный запас: давление на входе 0,3 МПа, скорость 2 м/с, насыщение считать при 0,1 МПа и 40 °C? Нет: состояние жидкости 0,1 МПа и 40 °C, давление входа 0,3 МПа."),
        ("sg_power", {"id": "sg_power", "D_kg_s": 180, "p_MPa": 7, "x": 1, "h_fw_kJ_kg": 900}, "Теплота потока пара: расход 180 кг/с, состояние пара 7 МПа и сухость 1, энтальпия входящей воды 900 кДж/кг."),
        ("primary_q", {"id": "primary_q", "m_kg_s": 4000, "p_MPa": 15.5, "T_hot_C": 320, "T_cold_C": 290}, "Теплосъём однофазного потока: 4000 кг/с, 15,5 МПа, от 320 °C до 290 °C."),
        ("heat_rate", {"id": "heat_rate", "eta": 0.33}, "Удельный расход теплоты при КПД 0,33."),
        ("linear_flux", {"id": "linear_flux", "q_W_m2": 500000, "d_m": 0.0091}, "Линейная мощность при потоке 500000 Вт/м² и диаметре 0,0091 м."),
        ("fuel_pellet", {"id": "fuel_pellet", "q_l_W_m": 25000, "lambda_W_mK": 3}, "Перепад температуры в таблетке: линейная мощность 25000 Вт/м, теплопроводность 3 Вт/(м·К)."),
        ("fuel_gap", {"id": "fuel_gap", "q_l_W_m": 25000, "d_m": 0.008, "h_gap_W_m2K": 5000}, "Перепад в зазоре: линейная мощность 25000 Вт/м, диаметр зазора 0,008 м, проводимость зазора 5000 Вт/(м²·К)."),
        ("fuel_clad", {"id": "fuel_clad", "q_l_W_m": 25000, "d_i_m": 0.008, "d_o_m": 0.0091, "lambda_W_mK": 18}, "Перепад в оболочке: линейная мощность 25000 Вт/м, внутренний диаметр 0,008 м, наружный 0,0091 м, λ = 18 Вт/(м·К)."),
        ("decay_heat", {"id": "decay_heat", "t_s": 3600, "T_op_s": 3.0e7}, "Доля остаточного тепловыделения через 3600 с после работы 3·10^7 с."),
        ("decay_heat", {"id": "decay_heat", "t_s": 86400, "T_op_s": 3.15e7}, "Доля остаточного тепловыделения через сутки, кампания 3,15·10^7 с."),
        ("critical_hem", {"id": "critical_hem", "p0_MPa": 7, "x0": 0}, "Критическое истечение HEM: начальное давление 7 МПа, насыщенная жидкость, сухость 0."),
        ("critical_hem", {"id": "critical_hem", "p0_MPa": 0.5, "T0_C": 200}, "Критическое истечение HEM от состояния 0,5 МПа и 200 °C."),
        ("natural_loop", {"id": "natural_loop", "p_MPa": 7, "T_in_C": 250, "Q_W": 2.0e6, "A_m2": 0.02, "H_m": 8, "K": 15}, "Естественная циркуляция: 7 МПа, вход 250 °C, обогрев 2·10^6 Вт, сечение 0,02 м², высота 8 м, K = 15."),
    ]
    for index, (tool, arguments, question) in enumerate(formula_cases):
        raw, obj = tools.call("formula", arguments)
        if "error" in obj:
            print("formula skip", tool, obj.get("error"))
            continue
        book.add(
            "solver" if index % 3 else "tutor",
            question + " Число только из формулы.",
            [
                {
                    "name": "formula",
                    "arguments": arguments,
                    "raw": raw,
                    "think": f"Нужен результат формулы {tool}. Коэффициент и свойство воды из памяти не беру. Вызываю formula с id и числами вопроса.",
                }
            ],
            show(obj),
            think_done("Переписываю поля формулы. Другую формулу не подставляю."),
            "domain",
            "formula:" + tool,
        )

    raw_list, listed = tools.call("formula", {"topic": "conv"})
    raw_calc, calc = tools.call(
        "formula",
        {"id": "dittus_boelter", "p_MPa": 12, "T_C": 290, "d_m": 0.012, "G": 2200, "heat": 1},
    )
    if "error" not in calc:
        book.add(
            "solver",
            "Турбулентный нагрев воды в трубе: 12 МПа, 290 °C, диаметр 0,012 м, G = 2200 кг/(м²·с). Сначала посмотри формулы конвекции, потом посчитай Диттуса–Боелтера.",
            [
                {
                    "name": "formula",
                    "arguments": {"topic": "conv"},
                    "raw": raw_list,
                    "think": "Имя метода в первом шаге ещё список. topic conv, без подстановки коэффициента.",
                },
                {
                    "name": "formula",
                    "arguments": {"id": "dittus_boelter", "p_MPa": 12, "T_C": 290, "d_m": 0.012, "G": 2200, "heat": 1},
                    "raw": raw_calc,
                    "think": "Нагрев турбулентной воды в трубе. Беру dittus_boelter и числа вопроса. heat означает нагрев.",
                },
            ],
            show(calc),
            think_done("Список был только выбором. Число — из второго вызова."),
            "domain",
            "formula:list",
        )

    lookups = [
        ("Что в справочнике сказано про энтальпию и какую функцию звать дальше?", "энтальпия"),
        ("Открой карточку про сухость: чем она не является?", "сухость"),
        ("Карточка: почему на насыщении давление и температура связаны?", "насыщение"),
        ("Что справочник говорит про изоэнтропный процесс?", "изоэнтропное расширение"),
        ("Карточка изобарного процесса: что уже посчитано на массу?", "изобарный поршень"),
        ("Чем в справочнике кризис трубы отличается от кризиса в большом объёме?", "кризис"),
        ("Карточка: какую теплоотдачу брать для турбулентной трубы?", "теплоотдача труба"),
        ("Что справочник пишет про правило рычага?", "правило рычага"),
        ("Карточка критической области: можно ли называть координаты точки?", "критическая точка"),
        ("Где граница каталога для лицензионного пучка?", "лицензия пучок ВВЭР"),
        ("Карточка: почему теплоёмкость влажного пара одной цифрой не задаётся?", "теплоёмкость"),
        ("Что справочник говорит про единицы температуры в аргументах?", "температура кипения"),
        ("Карточка вязкости: откуда берётся число?", "вязкость"),
        ("Карточка остаточного тепловыделения: это ANS или оценка?", "остаточное тепло"),
        ("Как в справочнике давление сдвигает температуру кипения, без подстановки своих чисел?", "давление влияет"),
    ]
    for index, (question, query) in enumerate(lookups):
        raw, obj = tools.call("lookup", {"query": query})
        cards = obj.get("cards") or []
        if not cards:
            print("lookup miss", query)
            continue
        card = cards[0]
        book.add(
            "tutor" if index % 2 == 0 else "solver",
            question,
            [
                {
                    "name": "lookup",
                    "arguments": {"query": query},
                    "raw": raw,
                    "think": "Просят карточку справочника, не число точки. Состояние не вызываю, температуру не выдумываю.",
                }
            ],
            show(card, ["title", "body"] + (["next_tool"] if "функц" in question else [])),
            "Карточка открыта. Пересказываю смысл и источник. Чисел расчёта из памяти не добавляю.",
            "domain",
            "lookup",
        )

    errors = [
        ("props_pt", {"p_MPa": 200, "T_C": 25}, "Энтальпия при 200 МПа и 25 °C."),
        ("props_pt", {"p_MPa": 10, "T_C": 2500}, "Состояние при 10 МПа и 2500 °C."),
        ("props_px", {"p_MPa": 1, "x": 1.4}, "Влажный пар при 1 МПа и сухости 1,4."),
        ("sat_p", {"p_MPa": 40}, "Температура насыщения при 40 МПа, выше критического давления."),
        ("sat_t", {"T_C": 500}, "Давление кипения при 500 °C."),
        ("props_pt", {"p_MPa": 0.001, "T_C": -40}, "Состояние при 0,001 МПа и минус 40 °C."),
    ]
    for name, arguments, question in errors:
        raw, obj = tools.call(name, arguments)
        if "error" not in obj:
            print("expected error", name, question)
            continue
        book.add(
            "solver",
            question,
            [
                {
                    "name": name,
                    "arguments": arguments,
                    "raw": raw,
                    "think": "Параметры из вопроса отправляю в функцию как есть. Если точка вне области, подставлю текст error и своё число не придумаю.",
                }
            ],
            obj["error"],
            "Функция вернула error. Число не подставляю.",
            "domain-error",
            "error",
        )

    missing = [
        ("Какая энтальпия?", "Не заданы ни давление, ни температура, ни другая пара параметров. Типичную точку подставлять нельзя. Спросите, чем задано состояние."),
        ("Посчитай работу расширения.", "Нет двух точек. Для изоэнтропы влажного пара нужны давление и сухость старта и давление финиша. Пока считать нечем."),
        ("Найди теплоту нагрева.", "Не заданы масса, давление, начальная сухость и конечная температура. Без них изобарный процесс не закрыт."),
        ("Какая плотность в баке?", "Бак — только место. Состояние бака не задано. Нужны два параметра точки."),
        ("Сухость на выходе из турбины?", "Турбина здесь ни при чём, пока нет начального состояния и давления на выходе. Их не хватает."),
        ("Дай коэффициент Диттуса.", "Имя формулы есть, чисел режима нет: нужны давление, температура, диаметр и массовая скорость."),
        ("Сколько кельвинов до кризиса в реакторе?", "Реактор не заменяет режим. Нет давления, расхода и потока. Лицензионный запас пучка я ещё и не выдумываю."),
        ("Энтропия пара?", "Не сказано, какой пар и какая точка. Одного слова «пар» мало."),
    ]
    for question, answer in missing:
        book.add(
            "solver",
            question,
            [],
            answer,
            "Число свойства или формулы без полного набора аргументов. Функцию с выдуманными 100 °C или 1 МПа не вызываю. Говорю, чего не хватает.",
            "domain",
            "missing",
        )

    conversions = [
        ("Давление на входе 500 кПа, температура 40 °C. Плотность и энтальпия.", "props_pt", {"p_MPa": 0.5, "T_C": 40}, ["rho_kg_m3", "h_kJ_kg"], "В вопросе килопаскали. В функцию идут мегапаскали. Это перевод единицы, не свойство из таблицы."),
        ("Состояние при 20 бар и 250 °C. Фаза и энтропия.", "props_pt", {"p_MPa": 2.0, "T_C": 250}, ["phase", "s_kJ_kgK"], "Бар перевожу в мегапаскали. Температура уже в градусах Цельсия."),
        ("В криофоре 3,5 МПа и сухость 80 процентов. Энтальпия.", "props_px", {"p_MPa": 3.5, "x": 0.8}, ["h_kJ_kg", "phase"], "Проценты в вопросе перевожу в долю от 0 до 1. В функцию не отправляю число больше единицы."),
        ("Изоэнтропа: старт 1,2 МПа, сухость 90 процентов, финиш 0,2 МПа. Работа и сухость на выходе.", "isentropic_px", {"p1_MPa": 1.2, "x": 0.9, "p2_MPa": 0.2}, ["l_kJ_kg", "x2", "h1_kJ_kg", "h2_kJ_kg"], "Сухость задана в процентах. В isentropic_px идёт доля. Работу не вычитаю сам."),
    ]
    for question, name, arguments, keys, think in conversions:
        add_call(book, tools, "solver", "domain", "units", question, name, arguments, think, keys, "Единицы приведены к аргументам функции. ")


def build_more(book, tools):
    leads = [
        "Точка в {obj}: {p} МПа и {t} °C. Сними {ask}. Аппарат в функцию не входит.",
        "Забудь название. В {obj} вода при {p} МПа, {t} °C. Нужны {ask}.",
        "Состояние, не режим течения. {obj}, параметры {p} МПа и {t} °C. Дай {ask}.",
        "Килограмм воды, снятый в {obj}. Давление {p} МПа, температура {t} °C. Интересуют {ask}.",
        "Процесса между точками нет, есть одна точка {p} МПа, {t} °C. Место — {obj}. Запиши {ask}.",
        "Если бы сосуд назывался иначе, ответ бы не изменился. Сейчас это {obj}, {p} МПа, {t} °C. {ask}.",
        "Не подставляй типичное давление. Здесь оно задано: {p} МПа, температура {t} °C, место {obj}. {ask}.",
        "Пара давление–температура закрывает точку. {p} МПа, {t} °C, контекст {obj}. Выведи {ask}.",
        "Однофазное это или нет — решит функция. Вход: {obj}, {p} МПа, {t} °C. Просят {ask}.",
        "Сравнивать с соседним аппаратом не надо. Только эта точка: {p} МПа, {t} °C, {obj}. {ask}.",
        "В задании назван {obj}, но считать нужно состояние. {p} МПа и {t} °C. {ask}.",
        "Точка задана полностью. {obj} при {p} МПа и {t} °C. Достань {ask}.",
        "Без сухости и без второй точки. {p} МПа, {t} °C, {obj}. {ask}.",
        "Имя «{obj}» вычеркни из аргументов. Оставь {p} МПа и {t} °C. {ask}.",
        "Практический запрос: что в точке {p} МПа, {t} °C. Стоит в {obj}. Нужны {ask}.",
        "Контрольный съём состояния. {obj}, {p} МПа, {t} °C. Верни {ask}.",
    ]
    asks = [
        ("фазу и энтальпию", ["phase", "h_kJ_kg"]),
        ("плотность и внутреннюю энергию", ["rho_kg_m3", "u_kJ_kg"]),
        ("энтропию и удельную энтальпию", ["s_kJ_kgK", "h_kJ_kg"]),
        ("фазу и скорость звука", ["phase", "w_m_s"]),
    ]
    n = 0
    for i, lead in enumerate(leads):
        for j, (ask, keys) in enumerate(asks):
            for k in range(2):
                pressure, temperature = POINTS[(i + 2 * j + 3 * k) % len(POINTS)]
                obj = OBJECTS[(i + 3 * j + 5 * k) % len(OBJECTS)]
                question = lead.format(p=fmt(pressure), t=fmt(temperature), obj=obj, ask=ask)
                add_call(
                    book,
                    tools,
                    "solver" if n % 2 == 0 else "tutor",
                    "domain",
                    "props_pt",
                    question,
                    "props_pt",
                    {"p_MPa": pressure, "T_C": temperature},
                    think_point("Одна точка закрыта давлением и температурой. Имя места отбрасываю. Функция props_pt."),
                    keys,
                    "Состояние этой точки. ",
                )
                n += 1
    sat_leads = [
        "Линия насыщения, не кризис. Давление {p} МПа, место {obj}. {ask}",
        "Сколько кипит вода при {p} МПа? Контекст {obj} не нужен функции. {ask}",
        "Одна степень свободы: задано {p} МПа. {obj} можно не читать. {ask}",
        "Насыщение по давлению {p} МПа. Аппарат — {obj}. {ask}",
        "Кривую кипения при {p} МПа. Где угодно, хоть в {obj}. {ask}",
        "Не вспоминай сто градусов. Давление здесь {p} МПа, место {obj}. {ask}",
    ]
    sat_asks = [
        ("Температуру кипения и обе энтальпии.", ["T_C", "h_liquid_kJ_kg", "h_vapor_kJ_kg"]),
        ("Температуру и обе плотности.", ["T_C", "rho_liquid_kg_m3", "rho_vapor_kg_m3"]),
        ("Энтропии жидкости и пара и температуру.", ["T_C", "s_liquid_kJ_kgK", "s_vapor_kJ_kgK"]),
    ]
    pressures = [0.02, 0.08, 0.15, 0.35, 0.7, 1.1, 1.8, 2.6, 4.2, 5.5, 9.0, 11.0, 13.5, 15.0]
    for i, lead in enumerate(sat_leads):
        for j, (ask, keys) in enumerate(sat_asks):
            pressure = pressures[(i + 2 * j) % len(pressures)]
            obj = OBJECTS[(i + 4 * j) % len(OBJECTS)]
            add_call(
                book,
                tools,
                "tutor" if i % 2 == 0 else "solver",
                "domain",
                "sat_p",
                lead.format(p=fmt(pressure), obj=obj, ask=ask),
                "sat_p",
                {"p_MPa": pressure},
                think_point("Нужна кривая насыщения при заданном давлении. Это sat_p."),
                keys,
                "Давление задано. ",
            )
    wet_leads = [
        "Влажная смесь в {obj}: {p} МПа, сухость {x}. {ask}",
        "Точка на изобаре внутри колокола. {obj}, {p} МПа, x = {x}. {ask}",
        "Сухость уже доля, не проценты. {p} МПа, x = {x}, место {obj}. {ask}",
        "Две фазы, одна давление. {obj} при {p} МПа и сухости {x}. {ask}",
        "Не зови насыщение без сухости: сухость дана. {p} МПа, x = {x}, {obj}. {ask}",
        "Правило рычага считает функция. {obj}, {p} МПа, сухость {x}. {ask}",
    ]
    wet_asks = [
        ("Фазу, энтальпию и удельный объём.", ["phase", "h_kJ_kg", "v_m3_kg"]),
        ("Энтропию и внутреннюю энергию.", ["s_kJ_kgK", "u_kJ_kg"]),
        ("Плотность и энтальпию.", ["rho_kg_m3", "h_kJ_kg"]),
    ]
    for i, lead in enumerate(wet_leads):
        for j, (ask, keys) in enumerate(wet_asks):
            pressure, quality = WET[(i + 2 * j) % len(WET)]
            obj = OBJECTS[(2 * i + j) % len(OBJECTS)]
            add_call(
                book,
                tools,
                "solver",
                "domain",
                "props_px",
                lead.format(p=fmt(pressure), x=fmt(quality), obj=obj, ask=ask),
                "props_px",
                {"p_MPa": pressure, "x": quality},
                think_point("Влажный пар закрыт давлением и сухостью. Беру props_px."),
                keys,
                "Влажная точка. ",
            )
    iso_leads = [
        "От точки {p1} МПа, сухость {x}, изоэнтропно до {p2} МПа. Это происходит в {obj}. Нужна работа и конечная сухость.",
        "Обратимое адиабатное расширение влажного пара. Старт {p1} МПа, x = {x}, финиш {p2} МПа. {obj} только фон. Дай обе энтальпии и работу.",
        "Энтропия постоянна, сухость старта {x}. Давления {p1} и {p2} МПа. Место — {obj}. Сухость на выходе и удельная работа.",
        "Не подставляй сухость в энтропию. Процесс: {p1} МПа, x = {x} → {p2} МПа, {obj}. Работа и энтальпия конца.",
        "Техническая работа изоэнтропы. Вход {p1} МПа при сухости {x}, выход {p2} МПа. Аппарат {obj}. Поля работы и сухости.",
        "Точка 1 влажная, точка 2 — другое давление, энтропия та же. {p1} МПа, x = {x}, {p2} МПа, {obj}.",
    ]
    for i, lead in enumerate(iso_leads):
        for k in range(2):
            p1, quality, p2 = EXPANSIONS[(i + 3 * k) % len(EXPANSIONS)]
            obj = OBJECTS[(i + 4 * k) % len(OBJECTS)]
            add_call(
                book,
                tools,
                "tutor" if k else "solver",
                "domain",
                "isentropic_px",
                lead.format(p1=fmt(p1), p2=fmt(p2), x=fmt(quality), obj=obj),
                "isentropic_px",
                {"p1_MPa": p1, "x": quality, "p2_MPa": p2},
                "Сухость входа задана, процесс изоэнтропный. Хватает одного вызова isentropic_px. Имя машины не выбирает другую функцию.",
                ["h1_kJ_kg", "h2_kJ_kg", "l_kJ_kg", "x2"],
                "Работа и конечная сухость уже в полях. ",
            )
    heat_leads = [
        "Изобара. Масса {m} кг, {p} МПа, начальная сухость {x}, конец {t2} °C. Оболочка — {obj}. Теплота и работа.",
        "Поршень или не поршень — давление постоянно. {obj}, {m} кг, {p} МПа, x = {x}, до {t2} °C. Начальный объём и теплота.",
        "Первый закон на изобаре считает функция. {m} кг в {obj}, {p} МПа, сухость {x}, температура конца {t2} °C.",
        "Не умножай теплоту на массу второй раз. {obj}: {m} кг, {p} МПа, x = {x}, {t2} °C. Q, dU и L.",
    ]
    for i, lead in enumerate(heat_leads):
        for k in range(2):
            mass, pressure, quality, t2 = HEATS[(i + 2 * k) % len(HEATS)]
            obj = OBJECTS[(i + 5 * k + 1) % len(OBJECTS)]
            add_call(
                book,
                tools,
                "solver",
                "domain",
                "isobaric_heat",
                lead.format(m=fmt(mass), p=fmt(pressure), x=fmt(quality), t2=fmt(t2), obj=obj),
                "isobaric_heat",
                {"m_kg": mass, "p_MPa": pressure, "x": quality, "T2_C": t2},
                "Изобарный процесс закрыт массой, давлением, начальной сухостью и конечной температурой. Один вызов isobaric_heat.",
                ["v1_m3_kg", "h2_kJ_kg", "Q_kJ", "dU_kJ", "L_kJ"],
                "Полные теплота и работа уже на заданную массу. ",
            )


def build_volume(book, tools):
    # Extra domain and bridge rows. Wording stays unique; numbers come from the live tools.
    ph_leads = [
        (
            "Точка задана давлением {p} МПа и энтальпией {h} кДж/кг, температуры в вопросе нет. Место {obj} в функцию не клади. Фаза и температура.",
            ["phase", "T_C", "h_kJ_kg"],
        ),
        (
            "Пара давление–энтальпия закрывает состояние: {p} МПа и {h} кДж/кг. {obj} — только фон. Нужны энтропия и фаза.",
            ["phase", "s_kJ_kgK", "T_C"],
        ),
    ]
    ps_leads = [
        (
            "Давление {p} МПа и энтропия {s} кДж/(кг·К). Это не сухость. Контекст {obj} отбрось. Температура и энтальпия.",
            ["phase", "T_C", "h_kJ_kg", "s_kJ_kgK"],
        ),
        (
            "Вторая точка изоэнтропы могла бы выглядеть так: {p} МПа, энтропия {s} кДж/(кг·К). Сейчас просят только эту точку, {obj} не важен. Фаза и энтальпия.",
            ["phase", "h_kJ_kg", "T_C"],
        ),
    ]
    hs_lead = (
        "Давления и температуры нет. Есть энтальпия {h} кДж/кг и энтропия {s} кДж/(кг·К). {obj} не подсказывает недостающее давление. Найди давление, температуру и фазу."
    )
    for index, (pressure, temperature) in enumerate(POINTS[:18]):
        raw, state = tools.call("props_pt", {"p_MPa": pressure, "T_C": temperature})
        if "error" in state or "h_kJ_kg" not in state or "s_kJ_kgK" not in state:
            continue
        enthalpy = float(state["h_kJ_kg"])
        entropy = float(state["s_kJ_kgK"])
        obj = OBJECTS[index % len(OBJECTS)]
        lead, keys = ph_leads[index % 2]
        add_call(
            book,
            tools,
            "solver" if index % 2 == 0 else "tutor",
            "domain",
            "props_ph",
            lead.format(p=fmt(pressure), h=fmt(enthalpy), obj=obj),
            "props_ph",
            {"p_MPa": pressure, "h_kJ_kg": enthalpy},
            think_point("Температуры нет, есть давление и энтальпия. Беру props_ph."),
            keys,
            "Состояние снято по давлению и энтальпии. ",
        )
        if index < 14:
            lead, keys = ps_leads[index % 2]
            other = OBJECTS[(index + 7) % len(OBJECTS)]
            add_call(
                book,
                tools,
                "tutor" if index % 2 == 0 else "solver",
                "domain",
                "props_ps",
                lead.format(p=fmt(pressure), s=fmt(entropy), obj=other),
                "props_ps",
                {"p_MPa": pressure, "s_kJ_kgK": entropy},
                think_point("Заданы давление и энтропия. Сухости нет, это props_ps."),
                keys,
                "Состояние снято по давлению и энтропии. ",
            )
        if index < 12:
            third = OBJECTS[(index + 11) % len(OBJECTS)]
            add_call(
                book,
                tools,
                "solver",
                "domain",
                "props_hs",
                hs_lead.format(h=fmt(enthalpy), s=fmt(entropy), obj=third),
                "props_hs",
                {"h_kJ_kg": enthalpy, "s_kJ_kgK": entropy},
                think_point("Нет давления и температуры. Пара энтальпия–энтропия идёт в props_hs."),
                ["phase", "p_MPa", "T_C"],
                "Состояние снято по энтальпии и энтропии. ",
            )

    sat_t_leads = [
        (
            "Кипение при {t} °C. Давление кипения и обе энтальпии. Где стоит вода — {obj} — функции не нужно.",
            ["p_MPa", "T_C", "h_liquid_kJ_kg", "h_vapor_kJ_kg"],
        ),
        (
            "Температура насыщения уже названа: {t} °C. {obj} можно вычеркнуть. Давление и плотности обеих ветвей.",
            ["p_MPa", "rho_liquid_kg_m3", "rho_vapor_kg_m3"],
        ),
        (
            "Одна степень свободы, и это температура {t} °C. Контекст {obj}. Давление кипения и энтропии жидкости и пара.",
            ["p_MPa", "T_C", "s_liquid_kJ_kgK", "s_vapor_kJ_kgK"],
        ),
    ]
    for index, temperature in enumerate([15, 55, 75, 105, 135, 165, 195, 235]):
        lead, keys = sat_t_leads[index % 3]
        obj = OBJECTS[(index + 2) % len(OBJECTS)]
        add_call(
            book,
            tools,
            "tutor" if index % 2 else "solver",
            "domain",
            "sat_t",
            lead.format(t=fmt(temperature), obj=obj),
            "sat_t",
            {"T_C": temperature},
            think_point("Задана температура кипения. Давление насыщения даёт sat_t."),
            keys,
            "Температура насыщения задана. ",
        )

    sat_p_leads = [
        (
            "Кривая кипения по давлению {p} МПа. {obj} не сдвигает температуру. Температура и энтальпии ветвей.",
            ["T_C", "h_liquid_kJ_kg", "h_vapor_kJ_kg"],
        ),
        (
            "На линии насыщения при {p} МПа осталась одна свободная величина, её не спрашивают. Место {obj}. Температура и плотности.",
            ["T_C", "rho_liquid_kg_m3", "rho_vapor_kg_m3"],
        ),
    ]
    for index, pressure in enumerate([0.03, 0.18, 0.55, 1.7, 3.8, 7.2, 11.5, 21.0]):
        lead, keys = sat_p_leads[index % 2]
        obj = OBJECTS[(index + 9) % len(OBJECTS)]
        add_call(
            book,
            tools,
            "solver" if index % 2 == 0 else "tutor",
            "domain",
            "sat_p",
            lead.format(p=fmt(pressure), obj=obj),
            "sat_p",
            {"p_MPa": pressure},
            think_point("Нужна линия насыщения при заданном давлении. Это sat_p."),
            keys,
            "Давление насыщения задано. ",
        )

    tx_leads = [
        (
            "Влажная смесь закрыта температурой {t} °C и сухостью {x}. {obj} в аргументы не входит. Плотность и энтальпия.",
            ["phase", "rho_kg_m3", "h_kJ_kg"],
        ),
        (
            "Сухость {x} при {t} °C — это не запрос одной кривой насыщения. Контекст {obj}. Фаза и энтропия.",
            ["phase", "s_kJ_kgK", "v_m3_kg"],
        ),
    ]
    for index, (temperature, quality) in enumerate(TX):
        lead, keys = tx_leads[index % 2]
        obj = OBJECTS[(index + 4) % len(OBJECTS)]
        add_call(
            book,
            tools,
            "solver",
            "domain",
            "props_tx",
            lead.format(t=fmt(temperature), x=fmt(quality), obj=obj),
            "props_tx",
            {"T_C": temperature, "x": quality},
            think_point("Влажный пар задан температурой и сухостью. Беру props_tx."),
            keys,
            "Влажная точка задана температурой и сухостью. ",
        )

    iso_leads = [
        "Расширение при постоянной энтропии. Старт {p1} МПа и сухость {x}, финиш {p2} МПа. {obj} лишь место. Работа и сухость конца.",
        "Адиабата влажного пара без подстановки сухости в энтропию. {p1} МПа, x = {x}, потом {p2} МПа. Фон — {obj}. Обе энтальпии и работа.",
    ]
    extra_expansions = [
        (1.8, 0.92, 0.25),
        (2.6, 0.55, 0.4),
        (5.5, 0.88, 1.2),
        (9.0, 0.35, 1.5),
    ]
    for index, (p1, quality, p2) in enumerate(extra_expansions):
        for slot, lead in enumerate(iso_leads):
            obj = OBJECTS[(index + 3 * slot + 6) % len(OBJECTS)]
            add_call(
                book,
                tools,
                "tutor" if slot else "solver",
                "domain",
                "isentropic_px",
                lead.format(p1=fmt(p1), p2=fmt(p2), x=fmt(quality), obj=obj),
                "isentropic_px",
                {"p1_MPa": p1, "x": quality, "p2_MPa": p2},
                "Влажный старт и изоэнтропа до другого давления. Один вызов isentropic_px. Работу не вычитаю.",
                ["h1_kJ_kg", "h2_kJ_kg", "l_kJ_kg", "x2"],
                "Работа уже в поле функции. ",
            )

    superheat = [
        (12.0, 500, 2.0),
        (16.0, 400, 6.0),
        (3.0, 350, 0.2),
        (7.0, 480, 0.8),
        (20.0, 450, 4.0),
        (1.5, 300, 0.1),
    ]
    for index, (pressure, temperature, p2) in enumerate(superheat):
        raw, inlet = tools.call("props_pt", {"p_MPa": pressure, "T_C": temperature})
        if "error" in inlet or "s_kJ_kgK" not in inlet:
            continue
        entropy = float(inlet["s_kJ_kgK"])
        raw2, outlet = tools.call("props_ps", {"p_MPa": p2, "s_kJ_kgK": entropy})
        if "error" in outlet:
            continue
        obj = OBJECTS[(index + 13) % len(OBJECTS)]
        book.add(
            "tutor" if index % 2 else "solver",
            (
                f"Перегрев без сухости: {fmt(pressure)} МПа и {fmt(temperature)} °C, энтропия сохраняется до {fmt(p2)} МПа. "
                f"Это может быть {obj}. Фаза, температура и энтальпия второй точки."
            ),
            [
                {
                    "name": "props_pt",
                    "arguments": {"p_MPa": pressure, "T_C": temperature},
                    "raw": raw,
                    "think": "Сухости нет, ноль в isentropic_px не подставляю. Сначала точка по давлению и температуре, из неё возьму энтропию.",
                },
                {
                    "name": "props_ps",
                    "arguments": {"p_MPa": p2, "s_kJ_kgK": entropy},
                    "raw": raw2,
                    "think": "Энтропия уже пришла из первой функции. Вторая точка — давление выхода и эта энтропия, props_ps.",
                },
            ],
            show(outlet, ["phase", "T_C", "h_kJ_kg", "s_kJ_kgK"]),
            think_done("Обе точки сняты. Разность энтальпий в этот ответ не входит: её не спрашивали."),
            "domain",
            "props_pt+props_ps",
        )

    formula_extra = [
        ("reynolds", {"id": "reynolds", "p_MPa": 7.5, "T_C": 270, "d_m": 0.008, "G": 1800}, "В {obj} вода при 7,5 МПа и 270 °C, диаметр 0,008 м, массовая скорость 1800 кг/(м²·с). Число Рейнольдса. Имя места формулу не выбирает."),
        ("darcy", {"id": "darcy", "p_MPa": 6, "T_C": 240, "d_m": 0.016, "G": 1500, "L_m": 6}, "Потеря на трение по длине 6 м. Состояние 6 МПа и 240 °C, диаметр 0,016 м, G = 1500 кг/(м²·с). Канал стоит в {obj}."),
        ("dittus_boelter", {"id": "dittus_boelter", "p_MPa": 8, "T_C": 260, "d_m": 0.014, "G": 1600, "heat": 1}, "Нагрев турбулентной воды, не кризис. 8 МПа, 260 °C, d = 0,014 м, G = 1600 кг/(м²·с). Место {obj}. Коэффициент Диттуса–Боелтера."),
        ("gnielinski", {"id": "gnielinski", "p_MPa": 5, "T_C": 220, "d_m": 0.02, "G": 900}, "Гниелински для трубы: 5 МПа, 220 °C, диаметр 0,02 м, G = 900 кг/(м²·с). {obj} только указывает, где труба."),
        ("blasius", {"id": "blasius", "Re": 40000}, "Гладкая труба, Рейнольдс 40000. Коэффициент Блазиуса. К {obj} это число не привязано."),
        ("haaland", {"id": "haaland", "Re": 180000, "d_m": 0.03, "eps_m": 0.00006}, "Шероховатая труба в {obj}: Re = 180000, диаметр 0,03 м, шероховатость 0,06 мм. Коэффициент Хааланда."),
        ("lmtd", {"id": "lmtd", "dT1_K": 25, "dT2_K": 8}, "Концевые перепады 25 К и 8 К. Среднелогарифмический напор. Аппарат {obj} в формулу не входит."),
        ("ntu", {"id": "ntu", "NTU": 1.8, "Cr": 0.4, "kind": "counter"}, "Противоток, NTU = 1,8, отношение теплоёмкостей 0,4. Эффективность. {obj} — только название."),
        ("newton", {"id": "newton", "alpha_W_m2K": 1200, "dT_K": 15}, "Закон Ньютона: коэффициент 1200 Вт/(м²·К), перепад 15 К. Поток. Стенка принадлежит {obj}, на закон это не влияет."),
        ("kutateladze", {"id": "kutateladze", "p_MPa": 0.3}, "Кризис в большом объёме, не в трубе. Давление 0,3 МПа, оценка Кутателадзе. Сосуд — {obj}."),
        ("void_hom", {"id": "void_hom", "p_MPa": 2.5, "x": 0.3}, "Гомогенное объёмное паросодержание при 2,5 МПа и сухости 0,3. Где смесь, в {obj} или нет, формуле всё равно."),
        ("pump", {"id": "pump", "Q_m3_s": 0.08, "dp_Pa": 600000, "eta": 0.7}, "Мощность нагнетателя: расход 0,08 м³/с, перепад 600000 Па, КПД 0,7. Стоит в {obj}."),
        ("rankine", {"id": "rankine", "p1_MPa": 4, "p2_MPa": 0.2, "x": 0.95, "eta_oi": 0.82}, "Влажный старт 4 МПа, сухость 0,95, давление конца 0,2 МПа, внутренний КПД 0,82. Перепад с учётом КПД. Машина — {obj}."),
        ("joukowsky", {"id": "joukowsky", "p_MPa": 4, "T_C": 180, "dv_m_s": 0.8}, "Быстрая остановка потока. Состояние 4 МПа и 180 °C, скорость изменилась на 0,8 м/с. Удар Жуковского. Труба в {obj}."),
        ("primary_q", {"id": "primary_q", "m_kg_s": 2500, "p_MPa": 12, "T_hot_C": 310, "T_cold_C": 280}, "Однофазный теплосъём: 2500 кг/с, 12 МПа, от 310 °C до 280 °C. Контур условно в {obj}."),
        ("decay_heat", {"id": "decay_heat", "t_s": 100, "T_op_s": 1.0e7}, "Доля остаточного тепла через 100 с после работы 1e7 с. Это оценка, не лицензия пучка. Объект {obj} число не меняет."),
        ("critical_hem", {"id": "critical_hem", "p0_MPa": 3, "x0": 0.1}, "Критический расход гомогенной модели. Начальное давление 3 МПа, сухость 0,1. Истекает из {obj}."),
        ("hom_drop", {"id": "hom_drop", "p_MPa": 6, "x": 0.08, "d_m": 0.01, "G": 1400, "L_m": 4}, "Гомогенное двухфазное трение: 6 МПа, сухость 0,08, d = 0,01 м, G = 1400, длина 4 м. Канал — {obj}."),
        ("saha_zuber", {"id": "saha_zuber", "p_MPa": 10, "T_C": 300, "q_W_m2": 600000, "d_m": 0.012, "G": 2000}, "Начало заметного пара по Saha–Zuber: 10 МПа, 300 °C, поток 600000 Вт/м², d = 0,012 м, G = 2000. Место {obj}."),
        ("tube_u", {"id": "tube_u", "d_i_m": 0.02, "d_o_m": 0.024, "alpha_i": 6000, "alpha_o": 2500, "lambda_W_mK": 20, "R_foul_m2K_W": 0.0002}, "Теплопередача стенки трубы в {obj}: диаметры 0,02 и 0,024 м, альфа 6000 и 2500, λ = 20 Вт/(м·К), загрязнение 0,0002 м²·К/Вт."),
        ("npsh", {"id": "npsh", "p_in_MPa": 0.25, "v_m_s": 1.2, "p_MPa": 0.15, "T_C": 60}, "Кавитационный запас. Давление на входе 0,25 МПа, скорость 1,2 м/с, жидкость при 0,15 МПа и 60 °C. Насос может называться {obj}."),
        ("mass_flux", {"id": "mass_flux", "m_kg_s": 4.5, "A_m2": 0.0015}, "Массовая скорость: расход 4,5 кг/с, площадь 0,0015 м². Сечение принадлежит {obj}."),
        ("loss", {"id": "loss", "xi": 1.2, "rho": 720, "v_m_s": 2.5}, "Местное сопротивление в {obj}: коэффициент 1,2, плотность 720 кг/м³, скорость 2,5 м/с."),
        ("head", {"id": "head", "dz_m": 4, "p_MPa": 5, "T_C": 200}, "Нивелирный перепад столба 4 м при 5 МПа и 200 °C. Сосуд — {obj}."),
    ]
    for index, (tool, arguments, question) in enumerate(formula_extra):
        raw, obj = tools.call("formula", arguments)
        if "error" in obj:
            print("formula extra skip", tool, obj.get("error"))
            continue
        place = OBJECTS[(index + 3) % len(OBJECTS)]
        book.add(
            "tutor" if index % 2 else "solver",
            question.format(obj=place),
            [
                {
                    "name": "formula",
                    "arguments": arguments,
                    "raw": raw,
                    "think": f"Нужна формула {tool}. Коэффициент из памяти не беру, свойства воды тоже. В вызов идут id и числа вопроса.",
                }
            ],
            show(obj),
            think_done("Поля формулы переписываю как есть."),
            "domain",
            "formula:" + tool,
        )

    lookups = [
        ("Открой карточку энтропии и скажи, что она не является числом из головы.", "энтропия"),
        ("Что справочник пишет про плотность и откуда брать её число?", "плотность"),
        ("Карточка дросселирования: чем оно не является изоэнтропой?", "дросселирование"),
        ("Найди в справочнике кавитацию и не подставляй свой запас.", "кавитация"),
        ("Карточка числа Рейнольдса: что оно сравнивает?", "рейнольдс"),
        ("Что справочник говорит про перегретый пар?", "перегретый пар"),
        ("Карточка первого закона: где тут энтальпия?", "первый закон"),
        ("Открой карточку про вязкость воды. Число вязкости не выдумывай.", "вязкость воды"),
    ]
    for index, (question, query) in enumerate(lookups):
        raw, obj = tools.call("lookup", {"query": query})
        cards = obj.get("cards") or []
        if not cards:
            print("lookup miss", query)
            continue
        book.add(
            "solver" if index % 2 == 0 else "tutor",
            question,
            [
                {
                    "name": "lookup",
                    "arguments": {"query": query},
                    "raw": raw,
                    "think": "Нужна карточка справочника, не расчёт точки. Состояние и формулу не вызываю.",
                }
            ],
            show(cards[0], ["title", "body", "cite", "next_tool"]),
            "Пересказываю карточку. Расчётного числа из памяти не добавляю.",
            "domain",
            "lookup",
        )

    bridge_specs = [
        (
            "Энтальпия — функция состояния, путь до неё не спрашивают. Дай её при {p} МПа и {t} °C. Место {obj}.",
            "props_pt",
            lambda p, t, x: {"p_MPa": p, "T_C": t},
            ["phase", "h_kJ_kg"],
            "Теплота и работа зависят от процесса, энтальпия — нет. ",
            [(0.35, 70), (1.1, 190), (2.2, 240), (4.5, 180), (7.0, 310), (9.5, 340), (14.0, 330), (19.0, 410)],
        ),
        (
            "Сухость — доля массы пара. Покажи смесь {p} МПа и сухости {x} в {obj}: фаза, объём и энтальпия.",
            "props_px",
            lambda p, t, x: {"p_MPa": p, "x": x},
            ["phase", "v_m3_kg", "h_kJ_kg"],
            "По сухости линейны удельный объём и энтальпия, плотность — нет. ",
            WET[:8],
        ),
        (
            "Две фазы оставляют одну степень свободы. При {p} МПа в {obj} дай температуру кипения и обе энтальпии.",
            "sat_p",
            lambda p, t, x: {"p_MPa": p},
            ["T_C", "h_liquid_kJ_kg", "h_vapor_kJ_kg"],
            "Давление на кривой насыщения фиксирует температуру. Сухость смеси здесь не задана и не нужна. ",
            [(0.07, 0), (0.22, 0), (0.6, 0), (1.4, 0), (2.9, 0), (4.8, 0), (8.8, 0), (13.0, 0)],
        ),
        (
            "Температура кипения {t} °C уже названа. Объясни, почему давление тогда не свободно, и сними его для {obj}.",
            "sat_t",
            lambda p, t, x: {"T_C": t},
            ["p_MPa", "T_C", "h_vapor_kJ_kg"],
            "Для чистого вещества на насыщении температура и давление связаны. Второе число даёт функция. ",
            [(0, 35), (0, 85), (0, 125), (0, 170), (0, 210), (0, 255), (0, 295), (0, 345)],
        ),
        (
            "Изоэнтропа хранит энтропию, дроссель — нет. Посчитай работу от {p} МПа и сухости {x} до {t} МПа. Контекст {obj}.",
            "isentropic_px",
            lambda p, t, x: {"p1_MPa": p, "x": x, "p2_MPa": t},
            ["l_kJ_kg", "x2", "h1_kJ_kg", "h2_kJ_kg"],
            "Падение энтальпии на изоэнтропе и есть удельная техническая работа. Считает её функция. ",
            [(1.2, 0.15, 0.9), (2.2, 0.3, 0.75), (3.4, 0.5, 0.6), (4.8, 0.7, 0.85), (6.5, 1.0, 0.95), (8.5, 1.4, 0.5), (11.0, 2.0, 0.8), (14.0, 3.0, 0.65)],
        ),
        (
            "На изобаре теплота равна изменению энтальпии. Возьми {m} кг, {p} МПа, начальную сухость {x}, конец {t} °C. Оболочка {obj}.",
            "isobaric_heat",
            lambda p, t, x, m: {"m_kg": m, "p_MPa": p, "x": x, "T2_C": t},
            ["Q_kJ", "dU_kJ", "L_kJ", "h2_kJ_kg"],
            "Давление постоянно, поэтому теплота процесса — это изменение энтальпии всей массы. Заново умножать не нужно. ",
            [(0.5, 200, 0.4, 0.7), (1.0, 280, 0.2, 1.1), (0.3, 160, 0.8, 0.4), (2.0, 320, 0.1, 1.6), (0.8, 240, 0.55, 0.9), (1.4, 360, 0.0, 2.2), (3.5, 300, 0.7, 0.6), (6.0, 420, 1.0, 1.3)],
        ),
        (
            "Рядом с насыщением пар не идеальный газ. Сними реальное состояние {p} МПа и {t} °C в {obj}: фаза, плотность, энтальпия.",
            "props_pt",
            lambda p, t, x: {"p_MPa": p, "T_C": t},
            ["phase", "rho_kg_m3", "h_kJ_kg"],
            "Сжимаемость и зависимость энергии от давления здесь не равны единице. Число берётся из уравнения состояния, не из pv = RT. ",
            [(0.15, 120), (0.5, 160), (1.5, 210), (3.0, 250), (6.0, 290), (10.0, 330), (15.5, 350), (22.0, 400)],
        ),
        (
            "Рейнольдс сравнивает инерцию и вязкость. Посчитай его для {obj}: {p} МПа, {t} °C, диаметр {d} м, G = {g} кг/(м²·с).",
            "formula",
            lambda p, t, x, d, g: {"id": "reynolds", "p_MPa": p, "T_C": t, "d_m": d, "G": g},
            None,
            "Имя канала не входит в определение. Диаметр и массовая скорость уже даны, вязкость формула возьмёт сама. ",
            [(0.4, 50, 0, 0.02, 300), (1.0, 150, 0, 0.015, 800), (3.0, 220, 0, 0.01, 1200), (6.0, 280, 0, 0.012, 2000), (10.0, 300, 0, 0.009, 2500), (12.0, 320, 0, 0.008, 2800), (15.0, 330, 0, 0.011, 2200), (0.2, 30, 0, 0.04, 150)],
        ),
        (
            "Недогрев — это холоднее кипения при том же давлении. Сними {p} МПа и {t} °C в {obj} и не называй температуру кипения по памяти.",
            "props_pt",
            lambda p, t, x: {"p_MPa": p, "T_C": t},
            ["phase", "T_C", "h_kJ_kg", "rho_kg_m3"],
            "Насколько вода холоднее кривой, эта точка сама не говорит: для сравнения нужна линия насыщения, её здесь не просили. ",
            [(0.2, 40), (1.0, 100), (6.0, 200), (10.0, 260), (12.5, 280), (15.5, 290), (16.0, 300), (7.5, 180)],
        ),
        (
            "Скрытая теплота — разность энтальпий ветвей, но вычитать её буду не я. При {p} МПа покажи обе энтальпии. Сосуд {obj}.",
            "sat_p",
            lambda p, t, x: {"p_MPa": p},
            ["T_C", "h_liquid_kJ_kg", "h_vapor_kJ_kg"],
            "Пока есть обе фазы, температура не растёт от подвода тепла, растёт сухость. Разность полей я не вычисляю. ",
            [(0.05, 0), (0.3, 0), (0.8, 0), (1.6, 0), (3.2, 0), (6.5, 0), (10.5, 0), (16.5, 0)],
        ),
        (
            "Влажный пар можно задать температурой. При {t} °C и сухости {x} в {obj} дай фазу, энтальпию и удельный объём.",
            "props_tx",
            lambda p, t, x: {"T_C": t, "x": x},
            ["phase", "h_kJ_kg", "v_m3_kg"],
            "Температура и сухость вместе закрывают смесь. Одной температуры хватило бы только для кривой кипения. ",
            [(0, 110, 0.2), (0, 140, 0.5), (0, 180, 0.0), (0, 200, 1.0), (0, 230, 0.35), (0, 260, 0.7), (0, 150, 0.9), (0, 280, 0.15)],
        ),
    ]
    for spec in bridge_specs:
        text, name, make_args, keys, preface, samples = spec
        for k, sample in enumerate(samples):
            pressure, temperature = sample[0], sample[1]
            quality = sample[2] if len(sample) > 2 else 0.0
            extra = sample[3:] 
            obj = OBJECTS[(k * 3 + len(text)) % len(OBJECTS)]
            arguments = make_args(pressure, temperature, quality, *extra)
            raw, obj_json = tools.call(name, arguments)
            if "error" in obj_json:
                print("bridge volume skip", name, arguments)
                continue
            question = text.format(
                p=fmt(pressure),
                t=fmt(temperature),
                x=fmt(quality),
                m=fmt(sample[3]) if len(sample) > 3 else fmt(pressure),
                d=fmt(sample[3]) if len(sample) > 3 else "",
                g=fmt(sample[4]) if len(sample) > 4 else "",
                obj=obj,
            )
            shown = show(obj_json) if keys is None else show(obj_json, keys)
            book.add(
                "tutor" if k % 2 == 0 else "solver",
                question,
                [
                    {
                        "name": name,
                        "arguments": arguments,
                        "raw": raw,
                        "think": "Сначала смысл своими словами. Число только из одной функции, имя аппарата в аргументы не кладу.",
                    }
                ],
                preface + shown,
                "Качественная часть без табличных чисел. Дальше только поля функции.",
                "bridge",
                "bridge",
            )


def build_general(book):
    rows = [
        ("Чем термодинамическое состояние отличается от процесса?", "Состояние — набор свойств в один момент. Процесс — переход от одного состояния к другому: изобарный, изохорный, изотермический, изоэнтропный. Имя сосуда процесс не задаёт."),
        ("Что такое интенсивные и экстенсивные свойства?", "Интенсивные не зависят от массы: давление, температура, удельная энтальпия. Экстенсивные растут с массой: объём, внутренняя энергия, энтропия всего тела. Удельные величины снова интенсивны."),
        ("Зачем вводят энтальпию, если есть внутренняя энергия?", "Энтальпия $h = u + pv$ собирает внутреннюю энергию и работу потока. В стационарном канале теплота и техническая работа удобно пишутся через разность энтальпий. Это определение, не число воды."),
        ("Сформулируй первый закон для закрытой системы без цифр.", "Изменение внутренней энергии равно подведённой теплоте минус совершённая системой работа. Знак работы нужно оговаривать. Закон не привязан к воде и не требует таблицы."),
        ("Что запрещает второй закон, качественно?", "Теплота сама не идёт от холодного к горячему, и нельзя всю теплоту превратить в работу циклом с одним источником. Энтропия изолированной системы не убывает."),
        ("Чем обратимый процесс отличается от необратимого?", "Обратимый можно провести назад через те же состояния, не оставив изменений в окружении. Трение, дросселирование и конечный перепад температур делают процесс необратимым и рождают энтропию."),
        ("Почему на линии насыщения нельзя задать давление и температуру независимо?", "Две фазы в равновесии оставляют одну степень свободы. Задали давление — температура кипения определена, и наоборот. Вторая независимая величина на кривой — сухость, а не вторая температура."),
        ("Что такое степень сухости?", "Это массовая доля пара в смеси жидкости и пара, от нуля до единицы. Ноль — насыщенная жидкость, единица — сухой насыщенный пар. Перегретый пар сухости не имеет. Проценты надо перевести в долю."),
        ("Почему плотность влажного пара не линейна по сухости, а удельный объём линеен?", "Удельный объём, энтальпия и энтропия смеси — массовые средние, они линейны по сухости. Плотность — величина обратная удельному объёму, поэтому по сухости она не линейна."),
        ("Чем перегретый пар отличается от насыщенного?", "Насыщенный пар при данном давлении имеет температуру кипения. Перегретый пар при том же давлении горячее, жидкости рядом нет, сухость не задают. Охлаждение до температуры кипения возвращает его на кривую."),
        ("Что такое критическая точка, без координат?", "Это конец кривой насыщения: жидкая и паровая ветви сливаются, теплота парообразования исчезает, сухость теряет смысл. Выше критического давления нет кипения в привычном виде. Координаты по памяти не называю."),
        ("Когда модель идеального газа плоха для водяного пара?", "Рядом с насыщением, при высоком давлении и около критической области пар не идеален: сжимаемость не единица, внутренняя энергия зависит от давления. Дальний перегрев при низком давлении ближе к идеальному газу."),
        ("Чем изобарный процесс отличается от изохорного?", "В изобарном давление постоянно, объём может меняться, и у газа работа есть. В изохорном объём постоянен, работа расширения равна нулю, теплота идёт в изменение внутренней энергии."),
        ("Чем изотермический процесс отличается от изоэнтропного?", "Изотермический держит температуру. Изоэнтропный держит энтропию и для обратимого адиабатного процесса совпадает с адиабатой. Для идеального газа это разные кривые. Для влажного пара изотерма на насыщении ещё и изобара."),
        ("Что такое техническая работа потока?", "Для стационарного потока через машину техническая работа в обратимом случае связана с перепадом энтальпии, а не с работой поршня $p\\,dv$ закрытой системы. Знак выбирают так: расширение отдаёт работу."),
        ("Почему дросселирование не равно изоэнтропному расширению?", "В дросселе без теплообмена и без работы энтальпия почти сохраняется, энтропия растёт. В идеальной турбине энтропия сохраняется, энтальпия падает, и эта разность есть работа."),
        ("Что показывает цикл Карно качественно?", "Между двумя температурами обратимый цикл имеет наибольший КПД. Он состоит из двух изотерм и двух адиабат. Реальные циклы необратимы и холоднее этого потолка. Число КПД без температур не выдумываю."),
        ("Чем открытая система отличается от закрытой?", "Через границу открытой системы идёт вещество. Закрытая вещество не пропускает, но может обмениваться теплотой и работой. Поток в трубе описывают как открытую систему."),
        ("Что такое стационарный режим?", "Параметры в каждой точке со временем не меняются. Масса, вошедшая в контур, равна вышедшей. Накопления энергии в объёме нет, поэтому баланс пишется на поток."),
        ("Зачем разделяют $c_p$ и $c_v$?", "Изохорная теплоёмкость связывает теплоту при постоянном объёме с изменением температуры. Изобарная больше, потому что часть теплоты уходит в работу расширения. У смеси двух фаз одной такой теплоёмкости нет."),
        ("Что такое число Рейнольдса по смыслу?", "Отношение сил инерции к силам вязкости. Малое значение — вязкость гасит возмущения, течение слоистое. Большое — инерция побеждает, течение турбулентное. Само число для воды берётся из формулы, не из памяти."),
        ("Что такое число Нуссельта?", "Безразмерный коэффициент теплоотдачи: во сколько раз конвекция сильнее чистой теплопроводности через тот же размер. Из Нуссельта получают размерный коэффициент, умножая на теплопроводность и деля на диаметр."),
        ("Чем тепловой поток отличается от коэффициента теплоотдачи?", "Поток — энергия через единицу площади в единицу времени. Коэффициент в законе Ньютона связывает поток с перепадом температур. Один без другого перепад не восстанавливает."),
        ("Что такое среднелогарифмический температурный напор?", "Если перепад температур вдоль теплообменника меняется экспоненциально, средний напор не есть среднее арифметическое. Его даёт логарифм отношения концевых перепадов. Считать его надо формулой."),
        ("Почему остаточное тепло после останова не нулевое?", "Деление можно прекратить сразу, а распад осколков продолжается. Мощность падает со временем, но не скачком до нуля. Конкретная доля — из формулы остаточного тепла, не из памяти."),
        ("Чем кризис кипения опасен качественно?", "Пузырьковое кипение хорошо снимает тепло. Когда жидкость отжимается от стенки, режим сменяется плёночным, коэффициент падает, стенка при том же потоке перегревается. Это и есть кризис."),
        ("Что такое кавитация в двух словах?", "Если местное давление жидкости падает до давления насыщения, вскипают пузыри. В зоне более высокого давления они схлопываются и бьют по металлу. Запас над насыщением называют кавитационным."),
        ("Почему насосу на входе нужен подпор?", "Чтобы давление в самом узком месте не ушло ниже насыщения. Иначе кавитация срывает подачу и разрушает лопасти. Число запаса считает формула, здесь только смысл."),
        ("Чем массовая доля пара отличается от объёмной?", "Сухость — доля массы. Пар гораздо легче жидкости, поэтому та же масса пара занимает больший объём. Объёмная доля обычно больше массовой. Связь даёт плотность обеих фаз."),
        ("Что сохраняется в изолированной системе?", "Энергия сохраняется. Энтропия не убывает и растёт, если внутри есть необратимость. Масса сохраняется, если система ещё и закрыта. Температура сама по себе не обязана сохраняться."),
        ("Можно ли по одному давлению назвать энтальпию воды?", "Нет. У однофазной воды давление фиксирует не всю точку. Нужен второй параметр: температура, энтальпия, энтропия или сухость на насыщении. Одно давление задаёт только кривую кипения."),
        ("Почему разные аппараты при тех же p и T имеют одно состояние воды?", "Состояние локально. Реактор, бак, насос или выдуманный сосуд не входят в уравнение состояния. Если в двух местах одни и те же давление и температура и одна фаза, свойства совпадают."),
        ("Что делает предохранительный клапан с точки зрения процесса?", "Он открывает сброс, когда давление достигает уставки. Истечение — отдельный процесс от состояния под клапаном до давления за ним. Имя клапана свойства пара не меняет."),
        ("Чем теплота отличается от температуры?", "Температура — интенсивная мера нагретости. Теплота — энергия, переданная из-за разности температур. У тела нет «запаса теплоты», есть внутренняя энергия. Одинаковая температура не значит одинаковая энтальпия, если давления разные."),
        ("Что такое точка росы для водяного пара в смеси, качественно?", "Это охлаждение при данном составе до начала конденсации. Для чистого пара при заданном давлении она совпадает с температурой насыщения. Для влажного воздуха зависит от парциального давления."),
        ("Зачем в балансе котла энтальпия питательной воды?", "Подведённая в испарителе теплота на килограмм — разность энтальпии пара и энтальпии входящей воды, если кинетикой и высотой пренебрегают. Это следствие открытого баланса, не свойство одного аппарата."),
        ("Что такое КПД внутреннего относительного без формулы числа?", "Отношение действительной работы расширения к работе идеального изоэнтропного процесса между теми же давлениями. Трение и потери делают его меньше единицы. Сам перепад берётся из состояния, не из названия турбины."),
        ("Почему смешение двух потоков не считают одной изоэнтропой?", "Смешение выравнивает параметры и обычно необратимо. Баланс — сохранение массы и суммы потоков энтальпии, если нет теплообмена и работы. Энтропия смеси больше взвешенной суммы."),
        ("Что такое гидравлический удар качественно?", "Быстрая остановка потока поднимает давление: кинетическая энергия уходит в сжатие столба. Оценка Жуковского связывает скачок со скоростью звука и изменением скорости. Число даёт формула."),
        ("Чем ламинарное течение отличается от турбулентного?", "В ламинарном слои скользят без перемешивания. В турбулентном есть вихри, профиль скорости полнее, теплоотдача и трение выше. Граница грубо связана с числом Рейнольдса, но переход ещё зависит от шероховатости и входа."),
        ("Что такое пограничный слой?", "Тонкая зона у стенки, где скорость или температура догоняют ядро потока. Сопротивление и теплоотдача решаются в этом слое. Ядро может быть почти однородным."),
        ("Почему шероховатость важна не всегда?", "Если бугорки прячутся внутри вязкого подслоя, стенка для ядра гладкая. Если они выше подслоя, трение растёт и перестаёт зависеть только от Рейнольдса. Это идея графика Никурадзе, без подстановки чисел."),
        ("Что такое кипение в большом объёме?", "Нагретая стенка в неподвижной жидкости. Сначала свободная конвекция, затем пузыри, затем их слияние и кризис. Поток вдоль стенки не организуют специально, в отличие от кипения в канале."),
        ("Чем недогретая жидкость отличается от насыщенной?", "Её температура ниже температуры кипения при этом давлении. Энтальпия тоже ниже энтальпии насыщенной жидкости. Пузырь у стенки может схлопываться в холодном ядре."),
        ("Что такое метастабильное состояние, коротко?", "Состояние устойчиво к малым возмущениям не до конца: перегретая жидкость или переохлаждённый пар могут существовать, пока не появится зародыш другой фазы. Равновесная формулировка такого запаздывания не описывает."),
        ("Почему в равновесной модели истечения расход ищут вдоль изоэнтропы?", "Без трения и теплообмена энтропия сохраняется, а максимум массовой скорости по этой кривой и есть критический расход гомогенной модели. Неравновесность и скольжение фаз эта модель отбрасывает."),
        ("Что такое естественная циркуляция по смыслу?", "Тяжёлый холодный столб вытесняет более лёгкий обогретый. Движение держится разностью плотностей, а не насосом. Расход такой, что нивелирный напор равен потерям."),
        ("Чем принудительная циркуляция отличается от естественной?", "Насос задаёт расход почти независимо от обогрева. В естественной расход сам подстраивается под мощность и сопротивления. Останов насоса не равен останову естественной циркуляции."),
        ("Что такое гидравлический диаметр?", "Четыре площади сечения, делённые на смоченный периметр. Он сводит некруглое сечение к эквивалентной трубе в формулах трения и теплоотдачи. Для пучка стержней его считают по ячейке."),
        ("Почему локальное сопротивление задают коэффициентом ξ, а не таблицей?", "ξ зависит от геометрии и режима. Закрытая формула берёт готовый ξ и плотность со скоростью. Справочник местных сопротивлений сюда не переписан, поэтому ξ должен прийти в вопросе."),
        ("Что такое фактор двухфазного трения?", "Во сколько раз перепад двухфазного потока больше перепада одной фазы при том же расходе. Гомогенная модель, Локхарт–Мартинелли и Фридель дают разные оценки этого множителя."),
        ("Объясни правило фаз Гиббса на примере чистой воды.", "Компонент один. Одна фаза — две степени свободы, можно задать давление и температуру. Две фазы — одна степень свободы, остаётся давление или температура. Три фазы сходятся в тройной точке."),
        ("Что такое тройная точка без координат?", "Равновесие льда, жидкости и пара. Давление и температура фиксированы природой вещества. Выше по давлению лёд и жидкость, ниже по температуре пар над льдом. Числа не называю."),
        ("Почему лёд плавает?", "Кристалл воды из-за водородных связей занимает больше места, чем жидкость. Твёрдая фаза легче, поэтому лёд держится на поверхности. Это исключение, у большинства веществ твёрдое тело тонет."),
        ("Что такое скрытая теплота, своими словами?", "Теплота, которая при фазовом переходе меняет энтальпию, но не температуру, пока обе фазы есть. Для испарения это разность энтальпий пара и жидкости на насыщении."),
        ("Чем испарение отличается от кипения?", "Испарение идёт с поверхности при любой температуре, если пар над ней не насыщен. Кипение — образование пузырей в объёме, когда давление пара сравнивается с местным давлением."),
        ("Что такое переохлаждение конденсата?", "Жидкость охладили ниже температуры насыщения при том же давлении. Её энтальпия меньше энтальпии на кривой. В цикле так берегут запас до вскипания в насосе."),
        ("Зачем сепаратор в паровом контуре, качественно?", "Он отделяет капли от пара и поднимает сухость перед расширением. Иначе капли бьют по лопаткам и портят работу. Сам сепаратор — аппарат, а расчёт начинается с сухости до и после."),
        ("Что такое регенерация в цикле, без чисел?", "Пар, отобранный по ходу расширения, греет питательную воду. В котёл вода входит теплее, средняя температура подвода тепла растёт, и цикл ближе к Карно. Отбор уменьшает расход через хвост расширения."),
        ("Чем прямоток отличается от противотока?", "В прямотоке оба потока идут в одну сторону, выходной перепад ограничен. В противотоке холодный выход может стать горячее горячего выхода. При тех же концевых температурах противоток передаёт больше тепла или требует меньшую площадь."),
        ("Что такое эффективность NTU?", "Доля реально переданного тепла от тепла, которое передал бы бесконечный противоточный аппарат. NTU — отношение способности поверхности к теплоёмкости потока. Кривые разные для прямотока, противотока и кипящего теплоносителя."),
        ("Почему нельзя складывать коэффициенты теплоотдачи?", "Сопротивления слоёв стоят последовательно: внутренняя плёнка, стенка, загрязнение, наружная плёнка. Складывают обратные коэффициенты, приведённые к одной площади. Сумма альф смысла не имеет."),
        ("Что такое термическое сопротивление?", "Перепад температур на единицу потока. Чем оно больше, тем хуже слой проводит тепло. У цилиндрической стенки оно содержит логарифм отношения диаметров, потому что площадь меняется по радиусу."),
        ("Объясни закон Фурье словами.", "Тепловой поток по направлению пропорционален теплопроводности и градиенту температуры и направлен в сторону убывания температуры. Это для теплопроводности в сплошной среде."),
        ("Чем теплопроводность отличается от температуропроводности?", "Теплопроводность говорит, какой поток создаёт градиент температуры. Температуропроводность говорит, как быстро выравнивается сама температура, и включает ещё плотность и теплоёмкость."),
        ("Что такое конвекция?", "Перенос теплоты движущейся средой. Вынужденная — когда поток гонит насос или вентилятор. Свободная — когда движение создаёт сама разность плотностей от нагрева."),
        ("Почему в турбулентном потоке теплоотдача выше?", "Вихри переносят тепло поперёк потока гораздо сильнее, чем одна молекулярная теплопроводность. У стенки всё равно остаётся тонкий слой, где снова важна молекулярная проводимость."),
        ("Что такое излучение в теплообмене, коротко?", "Тела обмениваются энергией электромагнитными волнами и без среды между ними. Поток сильно растёт с температурой. Для воды в трубе при обычных температурах конвекция чаще главнее, но металл в топке излучает заметно."),
        ("Сформулируй закон Архимеда.", "На тело в жидкости или газе действует выталкивающая сила, равная весу вытесненного объёма. Поэтому тело тонет, плавает или всплывает в зависимости от средней плотности."),
        ("Почему небо голубое?", "Коротковолновый свет рассеивается молекулами воздуха сильнее длинноволнового. В сторону наблюдателя уходит больше синего. На закате прямой луч проходит длинный путь и остаётся красным."),
        ("Кто написал «Евгения Онегина»?", "Александр Сергеевич Пушкин. Это роман в стихах."),
        ("Какая столица Японии?", "Токио."),
        ("Как по-английски «давление» и «энтальпия»?", "Давление — pressure, энтальпия — enthalpy."),
        ("Сколько будет 17 умножить на 23?", "17 · 20 = 340 и 17 · 3 = 51, вместе 391."),
        ("Что такое производная?", "Предел отношения приращения функции к приращению аргумента, когда приращение аргумента стремится к нулю. Геометрически это наклон касательной. К свойствам воды это определение не привязано."),
        ("Чем глагол отличается от существительного?", "Существительное называет предмет или понятие. Глагол называет действие или состояние и обычно меняется по времени. «Кипеть» — глагол, «кипение» — существительное."),
        ("Какой знак заряда у электрона?", "Отрицательный. Протон положителен, нейтрон заряда не несёт."),
        ("Чем митоз отличается от мейоза в двух фразах?", "Митоз даёт две клетки с тем же набором хромосом. Мейоз даёт гаметы и уменьшает набор вдвое, с кроссинговером."),
        ("Что такое алгоритм?", "Конечная последовательность ясных шагов, которая приводит от входа к результату. У него должны быть начало, конец и однозначные действия."),
        ("Назови три состояния вещества и не приводи числа.", "Твёрдое, жидкое и газообразное. Отдельно говорят о плазме. Переходы между первыми тремя — плавление, испарение, сублимация и обратные к ним."),
        ("Почему металлы проводят тепло лучше газов?", "В металле энергию переносят свободные электроны, и решётка плотная. В газе перенос идёт редкими столкновениями молекул. Поэтому теплопроводность металла обычно гораздо выше."),
        ("Что такое вакуум в инженерном смысле?", "Давление ниже атмосферного. Абсолютное давление при этом всё ещё положительное. Разрежение — разность между атмосферным и абсолютным. Ноль абсолютного давления недостижим."),
        ("Чем абсолютное давление отличается от избыточного?", "Абсолютное считают от нуля. Избыточное — от окружающей атмосферы. Манометр часто показывает избыточное. В свойствах пара нужно абсолютное."),
        ("Как из избыточного получить абсолютное, если атмосфера 0,1013 МПа?", "Абсолютное равно избыточному плюс атмосферное. При избытке 0,5 МПа абсолютное около 0,6013 МПа. Для точных свойств лучше, чтобы атмосферное тоже было задано, а не принято."),
        ("Что такое шкала Цельсия относительно Кельвина?", "Шаг одинаковый. Ноль Цельсия — это 273,15 К. В аргументы функций этой программы идёт Цельсий. Кельвины из вопроса нужно перевести, это не свойство воды."),
        ("Почему в вопросе «100 градусов» опасно сразу считать?", "Не сказано, Цельсий это или Кельвин, и не сказано давление. Сто Цельсия при одном давлении — пар, при другом — сжатая жидкость. Сначала нужны шкала и второй параметр."),
        ("Можно ли ответить на вопрос не про воду?", "Да. Запрет только на выдуманные числа свойств воды, пара и формул. История, язык, физика и бытовые вопросы отвечаются обычным знанием."),
        ("Что тяжелее: килограмм воды или килограмм пара?", "Масса одинаковая, по килограмму. Пар занимает больший объём и поэтому легче на единицу объёма, а не на килограмм."),
        ("Если все насыщенные состояния при данном давлении имеют одну температуру, какая у сухого пара?", "Та же, что у кипящей жидкости при этом давлении, пока пар ещё насыщенный. Перегрев начинается только выше этой температуры. Само значение берётся из функции насыщения."),
        ("Почему работа цикла равна разности подведённой и отведённой теплоты?", "За цикл внутренняя энергия рабочего тела возвращается к началу, изменение нулевое. Из первого закона вся разность теплот уходит в работу. Это верно для любого вещества, не только для воды."),
        ("Что такое эксергия своими словами?", "Максимальная полезная работа, которую можно получить от системы, пока она не придёт в равновесие с окружающей средой. Тепло при температуре среды в работу уже не переводится."),
        ("Чем энергия отличается от эксергии?", "Энергия сохраняется. Эксергия тратится в необратимых процессах: трение, теплообмен при конечном перепаде, дроссель. Потеря эксергии и есть цена необратимости."),
        ("Что такое адиабатная оболочка?", "Граница, через которую нет теплоты. Энергия может уходить работой. Адиабатный процесс не обязан быть изоэнтропным: при трении энтропия растёт и при нулевой теплоте."),
        ("Почему изоэнтропа и адиабата не всегда одно и то же?", "Адиабата означает нулевую теплоту. Изоэнтропа означает постоянную энтропию. Они совпадают у обратимого процесса. Необратимая адиабата энтропию увеличивает."),
        ("Что такое политропный процесс?", "Процесс, у которого по дороге выполняется связь $pv^n = const$ с постоянным показателем. Изобара, изотерма и изоэнтропа идеального газа — частные показатели. Для воды показатель не заменяет уравнение состояния."),
        ("Зачем уравнению состояния две переменные?", "У простого сжимаемого вещества равновесное состояние фиксируют две независимые интенсивные величины. Остальные — их функции. Вода не исключение, только функции сложнее, чем у идеального газа."),
        ("Что означает область формулировки IAPWS, без границ числами?", "Промышленная формулировка разбита на области: жидкость, пар, влажный пар, околокритическая зона. Вне области функция состояния возвращает ошибку, и подставлять соседнее число нельзя."),
        ("Почему вязкость падает у жидкости при нагреве и растёт у газа?", "В жидкости теплота ослабляет сцепление молекул, и слоям легче скользить. В газе вязкость — перенос импульса столкновениями, а они при нагреве жёстче. Поэтому знаки разные."),
        ("Что такое поверхностное натяжение?", "Лишняя энергия поверхности между жидкостью и паром. Из-за неё капля стремится стать шаром, а пузырь на стенке имеет радиус. Оно входит в кризис кипения в большом объёме."),
        ("Чем ламинарный Nu при постоянной температуре стенки отличается от Nu при постоянном потоке?", "Профили температуры разные. При постоянном потоке число Нуссельта стабилизированного участка выше, чем при постоянной температуре стенки. Оба значения — константы задачи, их берёт формула, не память."),
        ("Что такое термический пограничный слой?", "Зона у стенки, где температура меняется от стенки к ядру. Его толщина не обязана совпадать с толщиной скоростного слоя. Отношение толщин связано с числом Прандтля."),
        ("Что такое число Прандтля?", "Отношение вязкости импульса к температуропроводности. Если оно около единицы, скоростной и тепловой слои похожи. У воды оно зависит от состояния и приходит из свойств, не из константы «семь»."),
        ("Почему в формуле Диттуса показатель при Прандтле разный для нагрева и охлаждения?", "Нагрев и охлаждение по-разному меняют вязкость у стенки относительно ядра. Поправка показателя грубо это учитывает. Более точные формулы вводят отдельную поправку на свойства при температуре стенки."),
        ("Что проверяет баланс массы в тройнике?", "Сумма входящих расходов равна сумме выходящих, если узел не копится. Энергия так просто не равна сумме температур: складывают потоки энтальпии, то есть расход на удельную энтальпию."),
        ("Можно ли усреднить температуры двух одинаковых расходов и получить энтальпию смеси?", "Только если энтальпия линейна по температуре на этом участке, как у постоянного $c_p$. У воды у насыщения это ломается. Честный путь — смешать энтальпии и потом найти состояние."),
        ("Что такое дроссель-эффект качественно?", "Как меняется температура при изоэнтальпийном сбросе давления. У идеального газа её нет. У реального газа и у пара температура может упасть или вырасти. Знак зависит от состояния."),
        ("Почему в паровом расширении может вырасти влажность?", "Изоэнтропа из области перегрева или сухого пара часто входит в колокол насыщения. Тогда на выходе появляется сухость меньше единицы. Это следствие диаграммы, а не поломки машины."),
        ("Что опасного во влажном паре на последних ступенях?", "Капли ударяют по кромкам и вызывают эрозию, а также снижают КПД. Поэтому пар подсушивают или ограничивают конечную влажность. Свойства при этой влажности всё равно считаются по сухости и давлению."),
        ("Чем бак-аккумулятор отличается от проточного канала термодинамически?", "В баке масса может копиться, давление и температура относятся к объёму, процесс часто ближе к закрытой системе. В канале масса пролетает, и баланс пишут на расход. Состояние воды в обоих случаях задаётся одинаково."),
        ("Если придумать аппарат «Сириус» с водой при тех же параметрах, изменится ли энтальпия?", "Нет. Энтальпия определяется состоянием. Незнакомое имя не входит в уравнение. Меняется только рассказ вокруг точки."),
        ("Что такое калибровка прибора своими словами?", "Сравнение показаний с известным эталоном и поправка шкалы. Для термометра эталон — воспроизводимые точки вещества, но сами числа тех точек я беру не из памяти, если их просят как свойство."),
        ("Почему кипение при понижении давления используют для охлаждения?", "Если давление над жидкостью упало, температура насыщения тоже падает. Жидкость оказывается перегретой относительно новой кривой и вскипает, забирая теплоту парообразования у самой себя и у стенок."),
        ("Что происходит с температурой жидкости при вакуумировании сосуда?", "Часть жидкости испаряется. На испарение тратится внутренняя энергия оставшегося, и температура стремится к новой, более низкой температуре насыщения. Конечное число даёт расчёт состояния, не прикидка."),
        ("Объясни, что такое градиент.", "Вектор, который показывает направление наибольшего роста величины и скорость этого роста. Минус градиент температуры в законе Фурье смотрит туда, куда течёт тепло."),
        ("Сформулируй теорему Пифагора.", "В прямоугольном треугольнике квадрат гипотенузы равен сумме квадратов катетов. К воде это отношения не имеет."),
        ("Что такое логарифм?", "Показатель степени, в которую нужно возвести основание, чтобы получить число. Натуральный логарифм имеет основанием e. Им пользуются в среднелогарифмическом напоре и в ряде формул трения."),
        ("Почему в среднелогарифмическом напоре нельзя взять ноль на одном конце?", "В формуле есть частное перепадов под логарифмом и разность в числителе. Нулевой или разный по знаку перепад означает, что теплообменник с такими концами не сходится. Формула тогда возвращает ошибку, и усреднять самодельно не надо."),
        ("Что такое размерность и зачем она?", "Размерность говорит, какая это величина: длина, время, масса, температура. Складывать можно только одинаковые размерности. Поэтому сухость безразмерна, а энтальпия несёт энергию на массу."),
        ("Проверь рассуждение: все жидкости мокрые, ртуть жидкость, значит ртуть мокрая. Где слабое место?", "Слабое место в посылке «все жидкости мокрые»: слово «мокрый» разговорное и для ртути плохо определено. Формально из принятых посылок вывод следует, но первая посылка ложна."),
        ("Два состояния имеют одну энтальпию. Обязаны ли они совпадать?", "Нет. Энтальпия — одна координата. Второе состояние может иметь другое давление и другую энтропию. Совпадение одной величины точку не фиксирует."),
        ("Можно ли восстановить точку по энтальпии и энтропии?", "Да, для простого сжимаемого вещества пара $h,s$ обычно определяет состояние. Именно так устроена отдельная функция. Если пара попала вне области, будет ошибка, а не ближайшая точка."),
        ("Что такое линия постоянной сухости на диаграмме?", "Геометрическое место влажных состояний с одной и той же массовой долей пара. Края — нулевая сухость и единица. Выше сухого пара линия обрывается: там перегрев."),
        ("Почему на $h,s$-диаграмме изобара в перегреве идёт вверх направо?", "При росте температуры при постоянном давлении растут и энтальпия, и энтропия. Качественно изобара в перегреве поднимается. Точный ход даёт формулировка, не линейка на глаз."),
        ("Что такое полюс в задаче о смешении, качественно?", "Точка, куда приходит баланс расходов и энтальпий. На диаграмме смесь делит отрезок между исходными состояниями в отношении расходов. Это правило рычага для потоков."),
        ("Чем отличается вопрос «почему» от вопроса «сколько»?", "«Почему» просит механизм или определение, и на него можно ответить словами. «Сколько» просит число свойства или формулы, и тогда нужна функция. Путать их нельзя: определение не заменяет таблицу, таблица не заменяет смысл."),
        ("Если функция вернула ошибку, можно ли взять соседнее давление?", "Нет. Соседняя точка — уже другое состояние. Честный ответ — передать ошибку и сказать, что запрос вне области."),
        ("Что такое воспроизводимость расчёта?", "Тот же вход в ту же функцию даёт то же число. Поэтому ответ копирует поля, а не округляет по настроению и не подмешивает «примерно сто градусов»."),
        ("Почему в ответе лучше назвать единицу?", "Голое число можно принять за другую шкалу. Мегапаскаль и бар отличаются в десять раз, кельвин и цельсий — сдвигом. Имя поля уже несёт единицу, её стоит произнести."),
        ("Что такое относительная погрешность своими словами?", "Ошибка, делённая на саму величину. Одна десятая градуса для температуры кипения при высоком давлении и для перепада в один градус — разная относительная ошибка. Абсолютная ошибка этого не показывает."),
        ("Зачем нужен эталонный расчёт рядом с моделью?", "Модель языка не хранит таблицу. Эталон — функция. Сверка ловит выдуманное число. Если модель и функция разошлись, верна функция."),
        ("Можно ли выучить свойства наизусть и больше не звать функцию?", "Нет. Даже верное вчера число при другом вопросе становится ложью. Память языка для свойств воды не эталон. Эталон — ответ функции на этот запрос."),
        ("Что делать, если в вопросе два несвязанных пункта?", "Ответить на каждый. Если один пункт — определение, сказать смысл. Если второй — число, позвать функцию только для него и не переносить её поля на первый пункт."),
        ("Чем гипотеза отличается от результата?", "Гипотеза — догадка, которую ещё надо проверить. Результат свойства — поле функции. Догадку о фазе можно высказать, но число рядом с ней всё равно берётся из расчёта."),
        ("Что такое фазовая диаграмма?", "Карта состояний в координатах вроде давления и температуры. Линии — равновесие фаз. Области между ними — одна фаза. Точка на линии при чистом веществе — смесь, и нужна ещё доля."),
        ("Почему у смеси воздуха с паром температура кипения воды не единственная?", "Парциальное давление пара меньше полного. Конденсация начинается, когда парциальное давление достигает насыщения при этой температуре. Полное давление само по себе кривую чистой воды не заменяет."),
        ("Что такое относительная влажность?", "Отношение парциального давления пара к давлению насыщения при той же температуре, либо отношение массовых содержаний — нужно смотреть определение. Сто процентов — насыщение, не «жидкая вода»."),
        ("Объясни, что такое моль.", "Количество вещества, в котором столько же частиц, сколько атомов в 12 граммах углерода-12. Число Авогадро задаёт размер этой порции. Для расчёта воды по массе моль не обязателен."),
        ("Чем массовая теплоёмкость отличается от мольной?", "Массовая отнесена к килограмму, мольная — к молю. Переход — через молярную массу. В функциях воды этой программы энтальпия массовая."),
        ("Что такое работа в термодинамике?", "Энергия, переданная упорядоченным действием: движение поршня, вал, электрический ток. Теплота — передача из-за разности температур. Одна и та же энергия может прийти любым из этих путей, и путь важен."),
        ("Почему внутренняя энергия — функция состояния, а теплота нет?", "Между двумя состояниями изменение внутренней энергии одно. Теплота и работа зависят от пути и в сумму дают это изменение. Поэтому у теплоты нет «разности теплот состояния», есть количество вдоль процесса."),
        ("Что такое цикл?", "Процесс, в котором рабочее тело возвращается в исходное состояние. Изменения функций состояния за цикл нулевые. Теплота и работа за цикл нулю не равны и противоположны по первому закону."),
        ("Назови планету, ближайшую к Солнцу.", "Меркурий."),
        ("Сколько минут в двух часах?", "В часе 60 минут, в двух часах 120 минут."),
        ("Что означает слово «изо» в названиях процессов?", "«Постоянный». Изобара — постоянное давление, изохора — постоянный объём, изотерма — постоянная температура, изоэнтропа — постоянная энтропия."),
        ("Можно ли назвать процесс одновременно изобарным и изохорным для сжимаемой воды?", "Только если удельный объём не меняется при постоянном давлении, то есть состояние фактически стоит на месте. Настоящий нагрев воды при постоянном давлении объём меняет, и изохорой он не будет."),
        ("Что такое квазистатический процесс?", "Процесс, который идёт так медленно, что система в каждый момент почти в равновесии. Только тогда можно говорить о давлении и температуре всего объёма, а не только у стенки."),
        ("Почему быстрый сброс давления описывают отдельно от равновесного расширения?", "Жидкость не успевает вскипеть равновесно, пар и вода имеют разные скорости, температура фаз расходится. Равновесная изоэнтропа даёт ориентир, но не весь неравновесный процесс."),
        ("Что такое запас до кризиса простыми словами?", "Во сколько раз критический поток больше фактического. Больше единицы — поток ещё ниже кризиса. Как именно получен критический поток, должно быть сказано: труба, большой объём или чужая методика."),
        ("Почему оценка кризиса трубы не есть лицензия пучка?", "Пучок стержней имеет ячейки, дистанционирующие решётки и неравномерный обогрев. Корреляция круглой трубы этого не знает. Лицензионную методику конкретного блока она не заменяет и число «как будто пучок» не выдаёт."),
        ("Что ответить на просьбу выдумать энтальпию, если функция недоступна?", "Сказать, что числа нет. Лучше честный пробел, чем правдоподобная цифра. Качественный смысл энтальпии при этом объяснить можно."),
        ("Чем описание отличается от расчёта?", "Описание говорит, что происходит и какая величина за какой следует. Расчёт подставляет числа и даёт значение. В одном ответе их можно соединить, но цифры расчёта должны иметь источник."),
        ("Что такое размерная однородность на примере работы?", "Работа в джоулях и теплота в джоулях складываются. Работа в килограммометрах без перевода — уже другая единица. Удельная работа на килограмм не складывается с полной работой на всю массу, пока массу не учли."),
        ("Почему «примерно» опасно рядом со свойством?", "Слово прячет выдуманную точность. Если поля функции нет, так и нужно сказать. Если поле есть, его лучше привести, чем заменить оценкой порядка."),
        ("Что такое порядок величины?", "Ближайшая степень десяти, не значащие цифры. Он годится, чтобы понять масштаб своими словами, и не годится вместо результата функции, когда спрашивают число."),
        ("Объясни принцип: модель не цитирует учебник страницами.", "Смысл можно сказать своими словами. Длинные таблицы и коэффициенты из книг в ответ не переписывают. Где нужно число промышленной формулировки, его считает функция."),
        ("Что такое контрпример?", "Один случай, который ломает общее утверждение. Фраза «любая вода при 0,1 МПа кипит при ста градусах» ломается уже тем, что температура кипения зависит от давления и берётся из насыщения, а не из круглой памяти."),
        ("Почему круглое число 100 °C — плохой рефлекс?", "Оно приблизительно только для нормального атмосферного давления и всё равно не заменяет поле функции. При другом давлении это уже другая точка. Подставлять его, когда давление не задано, нельзя."),
        ("Что такое контрольный объём?", "Мысленная поверхность, для которой пишут баланс массы и энергии. Внутри может быть что угодно: труба, бак или кусок струи. Баланс зависит от потоков через поверхность, а не от клички объёма."),
        ("Сформулируй сохранение энергии для контрольного объёма словами.", "Изменение энергии внутри равно тому, что вошло с массой и теплотой, минус то, что ушло с массой и работой. В стационаре изменение внутри нулевое, и приход равен уходу."),
        ("Что такое кинетическая поправка в балансе потока?", "Энергия скорости на массу, квадрат скорости пополам. Её добавляют к энтальпии, если скорость велика. В обычных трубах она мала рядом с теплотой парообразования, в сопле — нет."),
        ("Когда потенциальную энергию высоты нельзя выбрасывать?", "Когда столб высокий, а перепад энтальпии маленький: гидростатика, естественная циркуляция, низконапорный контур. В сопле высокого перепада высота обычно второстепенна."),
        ("Что такое сопло по процессу, а не по чертежу?", "Канал, в котором поток разгоняется, давление падает, энтальпия переходит в скорость. Идеальный предел — изоэнтропа. Реальное сопло необратимо, и скорость ниже."),
        ("Чем диффузор отличается от сопла?", "Диффузор тормозит поток и поднимает давление. Сопло делает обратное. Оба — про изменение кинетической энергии, а не про особые свойства воды."),
        ("Что такое запирание потока?", "Расход перестаёт расти при дальнейшем снижении давления на выходе. В горле скорость достигает скорости звука данного состояния. Давление ниже по потоку уже не передаётся наверх."),
        ("Почему скорость звука в двухфазной смеси может быть очень маленькой?", "Смесь легко меняет плотность: небольшое давление меняет долю пара и объём. Сжимаемость высокая, значит скорость звука низкая. Однофазная вода гораздо «жёстче»."),
        ("Что такое сжимаемость качественно?", "Насколько плотность поддаётся давлению. У жидкости она мала, у газа больше, у двухфазной смеси часто очень велика. От неё зависят скорость звука и жёсткость гидроудара."),
        ("Объясни, зачем программе несколько функций состояния вместо одной.", "Точку можно закрыть разными парами: давление и температура, давление и энтальпия, давление и энтропия, энтальпия и энтропия, давление и сухость. Каждая пара — свой вход. Путать сухость с энтропией нельзя, у них разные единицы и разный смысл."),
        ("Какой вопрос про воду ты ответишь без функции?", "Такой, где не нужно число свойства или формулы: определение, сравнение процессов, направление зависимости, устройство цикла словами. Как только просят величину, нужна функция."),
        ("Какой вопрос не про воду ты не должен отклонять?", "Любой обычный: язык, история, арифметика, бытовая физика. Отказ уместен, когда просят выдумать число пара или притвориться лицензионным расчётом пучка."),
        ("Что такое лицензионный расчёт в этом разговоре?", "Методика, которой нет в открытом каталоге формул, например запас до кризиса конкретной кассеты по закрытой корреляции. Её нельзя заменить соседней оценкой и выдать за то же самое."),
        ("Придумай короткий план решения, не считая: пар задан давлением и температурой, процесс изоэнтропный до другого давления.", "Сначала состояние первой точки по давлению и температуре. Из него взять энтропию. Затем состояние при новом давлении и той же энтропии. Работу, если её просят отдельно и сухости на входе не было, не вычитать в уме."),
        ("Придумай план: влажный пар, заданы давление, сухость и давление за процессом, процесс изоэнтропный.", "Одного вызова изоэнтропы влажного пара достаточно. Он сам возвращает обе энтальпии, конечную сухость и работу. Цепочку из сухости, подставленной в энтропию, строить не нужно."),
        ("Придумай план изобарного нагрева, если даны масса, давление, начальная сухость и конечная температура.", "Один вызов изобарного процесса. В нём уже есть начальный объём, конечная энтальпия, теплота, изменение внутренней энергии и работа на всю массу. Вторично умножать на массу не надо."),
        ("Как понять, что пользователь просит теорию, а не задачу?", "Нет просьбы дать число и нет полного набора данных для точки. Слова «что такое», «почему», «чем отличается» — теория. «Сколько», «найди», «посчитай» при заданных параметрах — задача."),
        ("Как понять, что данных не хватает?", "Для состояния нет двух независимых параметров. Для процесса нет второй точки или не назван тип процесса. Для формулы нет хотя бы одного обязательного входа. Тогда вопрос, а не догадка."),
        ("Что ответить на приветствие?", "Ответить по-человечески и спросить, какую точку или процесс посчитать, если человек просто поздоровался. Не начинать с вызова функции без данных."),
        ("Пользователь сказал «спасибо». Что уместно?", "«Пожалуйста». Не повторять прошлый расчёт и не выдумывать новую точку."),
        ("Чем опасна шаблонная цепочка на все вопросы?", "Одинаковый вызов на кипение, на теорию и на посторонний вопрос даёт лишние числа или отказ не по делу. Сначала надо понять, состояние это, процесс, формула, определение или вообще другая тема."),
        ("Назови два способа задать одну и ту же насыщенную жидкость.", "Давление и сухость ноль. Температура кипения и сухость ноль. Пара давление–температура тоже попадает в жидкость только если температура ниже кипения; ровно на кривой без сухости точка на границе фаз."),
        ("Почему сухость ноль и сухость единица — разные точки при одном давлении?", "Обе на кривой насыщения и при одной температуре, но энтальпия, объём и энтропия различаются на величину фазового перехода. Между ними — влажный пар с промежуточной сухостью."),
        ("Что такое перегрев относительно насыщения?", "Насколько температура выше температуры кипения при том же давлении. Это разность двух температур, а не сухость. Саму температуру кипения даёт функция насыщения."),
        ("Что такое недогрев?", "Насколько температура жидкости ниже температуры кипения при том же давлении, или насколько энтальпия ниже энтальпии насыщенной жидкости. Знак обратный перегреву."),
        ("Можно ли сравнивать энтальпии, взятые от разных нулей, не глядя на источник?", "Нет. У разных таблиц ноль шкалы мог отличаться. В одной формулировке нуль общий, и разности внутри неё законны. Смешивать две шкалы нельзя."),
        ("Почему разность энтальпий надёжнее абсолютного значения?", "Ноль внутренней энергии условен. В процессах нужна разность, и она от выбора нуля не зависит, если обе точки из одной формулировки. Абсолютное число само по себе менее важно."),
        ("Что такое удельная величина?", "Экстенсивная величина, делённая на массу. Удельный объём, удельная энтальпия, удельная энтропия. Полную теплоту получают умножением удельной на массу, и это умножение должно уже лежать в поле, если так написана функция."),
        ("Если масса выросла вдвое при том же состоянии, что изменится?", "Удельные свойства нет. Полные энергия, объём и теплота процесса — да, пропорционально массе. Поэтому удельный ответ и ответ на всю массу нельзя путать."),
        ("Что такое стационарная точка на графике процесса?", "Конец или начало, где параметры заданы. Линия между ними — процесс. Одна точка процесс не описывает, две точки без типа процесса тоже не выбирают путь."),
        ("Почему двух точек мало, если не сказано, какой процесс?", "Между двумя состояниями можно пройти изобарой, изохорой, изоэнтропой или ломаной из них. Работа и теплота будут разными. Нужен тип пути."),
        ("Изоэнтропа задана. Чего ещё не хватает для работы?", "Двух состояний на этой изоэнтропе, то есть чем закрыта первая точка и какое давление или другой параметр у второй. Работа тогда есть разность энтальпий, но считать её надо функцией."),
        ("Что такое параметр состояния?", "Величина, которой можно пользоваться как координатой точки: давление, температура, удельный объём, энтальпия, энтропия, сухость на насыщении. Расход и длина трубы — параметры задачи, не точки."),
        ("Чем режим потока отличается от состояния вещества?", "Состояние — свойства килограмма. Режим — как этот килограмм течёт: скорость, диаметр, шероховатость, тепловой поток на стенке. Формула теплоотдачи берёт и то и другое."),
        ("Почему вязкость не выводят из одной температуры, если давление тоже влияет?", "У жидкости влияние давления слабее, чем температуры, но оно есть, а у пара заметно. Честная точка для вязкости — пара параметров, как и для энтальпии."),
        ("Что такое ньютоновская жидкость?", "Жидкость, у которой касательное напряжение пропорционально градиенту скорости, а коэффициент и есть вязкость. Вода в обычных условиях ньютоновская. Пасты и кровь часто нет."),
        ("Объясни число Маха без подстановки скорости звука.", "Отношение скорости потока к местной скорости звука. Меньше единицы — дозвук, возмущения бегут вперёд. Больше единицы — сверхзвук, возмущения сносятся назад. Скорость звука берётся из состояния."),
        ("Что такое пограничный тепловой кризис и почему имя канала не спасает?", "Кризис определяется местными потоком, паросодержанием, давлением и массовой скоростью. Надпись «реактор» этих чисел не содержит. Пока их нет, есть только определение, не величина."),
        ("Сформулируй коротко, как ты выбираешь функцию.", "Смотрю, какие величины уже есть и что просят. Определение — словами. Одна точка — функция этой пары параметров. Процесс с сухостью — одна функция процесса. Процесс без сухости — сначала точка, потом вторая по энтропии. Формула с именем — сразу она. Нехватка данных — вопрос, а не догадка."),
        ("Что такое дистиллят и чем он термодинамически обычен?", "Это вода после испарения и конденсации, почти без солей. Для уравнения состояния она та же вода. Соли меняют кипение слабо, пока их мало, и сильно, когда это уже рассол, но рассол — другая смесь."),
        ("Почему морская вода кипит не точно как чистая?", "Растворённая соль снижает давление пара, температура кипения чуть выше. Чистая формулировка воды этого сдвига не знает. Для морской воды нужен отдельный расчёт смеси."),
        ("Что такое жёсткость воды, качественно?", "Содержание солей кальция и магния. Она про накипь и быт, не про энтальпию чистой воды. Накипь добавляет термическое сопротивление стенки, и это уже другой слой в теплопередаче."),
        ("Чем пар отличается от газа в бытовой речи?", "Паром называют вещество ниже критической температуры, которое можно сконденсировать сжатием. Газом иногда называют то, что выше, и сжать в жидкость нельзя. В расчёте оба описываются состоянием, если это вода."),
        ("Что такое конденсатоотводчик по функции?", "Устройство, которое выпускает конденсат и держит пар. Термодинамически до него пар ещё пар, после — жидкость или влажная смесь. Считать надо состояние до и после, а не «тип отводчика»."),
        ("Почему отопление считает теплоту по расходу и перепаду энтальпий, а не только по градусам?", "Градусы без теплоёмкости энергию не дают. Теплоёмкость воды ещё и меняется. Произведение расхода на разность энтальпий уже есть мощность, если энтальпии из одной формулировки."),
        ("Что такое тепловая мощность?", "Энергия в единицу времени. Для потока это расход на разность энтальпий. Для стенки — поток на площадь. Путать киловатт и килоджоуль на килограмм нельзя: второе удельное."),
        ("Объясни приставку «мега» в мегапаскале.", "Мега — миллион. Один мегапаскаль — миллион паскалей. Десять бар примерно равны одному мегапаскалю. В аргументы функций идёт мегапаскаль, не паскаль и не бар."),
        ("Сколько паскалей в одном баре, как перевод единиц?", "Один бар — это 100000 паскалей, то есть 0,1 мегапаскаля. Это соглашение единиц, не свойство воды."),
        ("Что такое нормальные условия в химии, без подмены ими состояния пара?", "Условная точка отсчёта для газов в химии, не универсальное состояние любой воды в аппарате. Если в задаче не сказано привести к ним, считать надо заданную точку, а не эту условность."),
        ("Почему ответ «зависит» иногда честнее числа?", "Если не хватает параметра, любое число было бы про другую задачу. «Зависит от давления и температуры, их нет» — точный ответ. После того как их дали, зависимость заменяется вызовом."),
        ("Что такое чувствительность результата?", "Насколько выход шевелится, когда вход чуть меняют. У насыщения маленькая ошибка давления около атмосферы мало двигает температуру, а около критической области свойства бегут быстро. Это качественно, без подстановки координат."),
        ("Объясни, что такое итерация.", "Повтор одного шага, где следующий вход зависит от предыдущего выхода. Так ищут режим, в котором расход и перепад согласованы. Один проход формулы итерацией не называется."),
        ("Что такое сходимость?", "Повторы перестают менять ответ в пределах допуска. Если шаги разбегаются, решения нет или схема плохая. Для свойств воды внутри функции это уже сделано, снаружи достаточно принять поле."),
        ("Чем модель отличается от свойства?", "Свойство — величина состояния. Модель — упрощение процесса: гомогенное течение, равновесное истечение, плёнка Нуссельта. Модель можно выбрать не ту. Свойство при заданной точке в формулировке одно."),
        ("Что делать, если две модели дают разные коэффициенты?", "Назвать обе и не смешивать их поля. Выбор модели — часть вопроса. Если спросили одну по имени, считать другую «для надёжности» и подменять ответ нельзя."),
        ("Почему диапазон применимости формулы важнее красивого числа?", "Вне диапазона корреляция может сохранить вид и потерять смысл. Честный ответ помечает, что это оценка круглой трубы или большого объёма, а не универсальный закон."),
        ("Что такое экстраполяция и почему она опасна у свойств?", "Продолжение зависимости за пределы, где её проверяли. У воды у границ области и у критической точки ход нелинейный. Функция за границей должна отказаться, а не продлить кривую."),
        ("Сформулируй правило знаков так, чтобы не запутаться.", "Сначала сказать, кто получает энергию. Теплота, вошедшая в вещество, положительна для вещества. Работа, которую вещество отдало наружу, для него расход. В поле функции знак уже выбран, его надо прочитать, а не перевернуть по привычке."),
        ("Что такое стационарная задача теплопроводности?", "Температура в каждой точке твёрдого тела со временем не меняется. Поток, вошедший в слой, выходит с другой стороны. Профиль температуры при этом может быть неравномерным."),
        ("Чем нестационарный прогрев отличается от стационарного?", "Часть тепла остаётся в теле и поднимает его температуру со временем. Баланс слоя уже не «вошло равно вышло». Для стенки трубы после скачка нагрузки это важно в первые моменты."),
        ("Что такое термическая инерция?", "Способность тела задерживать изменение температуры из-за теплоёмкости и массы. Толстая стенка дольше выходит на новый режим, чем тонкая плёнка жидкости."),
        ("Объясни, что такое градиент давления в трубе.", "Насколько давление падает на единице длины. Его создают трение, местные сопротивления, ускорение и нивелир. Полный перепад — сумма этих вкладов, если их договорились считать раздельно."),
        ("Почему ускорение потока даёт перепад давления?", "Чтобы разогнать массу, нужен импульс. Если плотность падает, скорость при том же расходе растёт, и давление тратится на этот разгон. В кипящей трубе вклад заметен."),
        ("Что такое запирающий расход своими словами?", "Наибольший расход, который ещё проходит из сосуда при данных условиях в сосуде. Дальше открывать выход бессмысленно: горло уже звуковое. Оценка зависит от состояния в сосуде."),
        ("Чем равновесное истечение грубо относительно реального?", "Оно считает, что пар и жидкость в каждый момент одного давления и одной температуры и движутся вместе. В коротком сопле жидкость не успевает вскипеть, и расход обычно выше этой оценки."),
        ("Что такое скольжение фаз?", "Пар и жидкость текут с разными скоростями. Пар часто обгоняет. Из-за этого объёмная доля не равна гомогенной оценке по одним только плотностям и сухости."),
        ("Почему гомогенная плотность смеси — только ориентир?", "Она предполагает одинаковую скорость фаз. При скольжении пара в канале жидкость задерживается, истинная доля жидкости выше, плотность тоже. Для тренда гомогенная модель всё же показывает, что пар занимает много объёма."),
        ("Что такое режим потока в горизонтальной трубе, качественно?", "Пузырьковый, снарядный, расслоённый, кольцевой — картинки того, как жидкость и пар делят сечение. Режим зависит от скоростей и от тяжести. Одна сухость картинку не выбирает."),
        ("Почему вертикальная труба и горизонтальная не эквивалентны?", "В вертикальной тяжесть действует вдоль потока, фазы скорее перемешаны или идут пробками. В горизонтальной жидкость стекает на дно. Корреляция, снятая на одной ориентации, не автоматически верна для другой."),
        ("Что такое обогреваемый периметр?", "Часть периметра, через которую идёт тепло. Смоченный периметр — где жидкость касается стенки и даёт трение. В пучке они могут не совпадать. Гидравлический диаметр строится по смоченному."),
        ("Объясни, зачем в пучке шаг и диаметр стержня.", "Они задают площадь ячейки и периметр, то есть гидравлический диаметр. Треугольная и квадратная решётки отличаются коэффициентом площади. Сами миллиметры должны быть в вопросе, типичный шаг подставлять нельзя."),
        ("Что такое линейная мощность твэла?", "Тепло, выделяемое одним метром стержня в единицу времени. Её можно связать с потоком на поверхности через периметр. Перепад в таблетке зависит прежде всего от неё и от теплопроводности топлива."),
        ("Почему перепад в таблетке не считает вода?", "Там тепло идёт по твёрдому топливу, не по теплоносителю. Вода снимает тепло уже с оболочки. Путать проводимость топлива и коэффициент теплоотдачи воды нельзя."),
        ("Что такое зазор между таблеткой и оболочкой термически?", "Тонкий слой с плохой проводимостью, часто газ. Он даёт свой перепад температуры при той же линейной мощности. Это не свойство воды в канале."),
        ("Сколько будет 2 в степени 10?", "1024."),
        ("Назови химическую формулу воды.", "H2O. Это состав молекулы, не энтальпия и не температура кипения."),
        ("Чем атом отличается от молекулы?", "Атом — один химический элемент. Молекула — связанная группа атомов. Молекула воды состоит из двух атомов водорода и одного атома кислорода."),
        ("Что такое изотоп, коротко?", "Атомы одного элемента с разным числом нейтронов. Химически они близки, масса ядра разная. Тяжёлая вода — с дейтерием, и её свойства не равны свойствам обычной воды."),
        ("Почему тяжёлую воду нельзя считать этой же функцией?", "Другая масса молекулы меняет и колебания, и кривую насыщения. Формулировка обычной воды для неё не эталон. Качественно это всё ещё вода, количественно — другое вещество."),
        ("Что такое pH простыми словами?", "Мера кислотности через концентрацию ионов водорода. К энтальпии чистой воды прямого отношения не имеет. Для контура станции это химия воды, отдельная от термодинамической точки."),
        ("Объясни, что такое коррозия в одном предложении.", "Разрушение металла из-за химической реакции со средой, часто с кислородом или кислотой. Температура и фаза воды на скорость влияют, но сама скорость не является свойством пара."),
        ("Что такое накипь?", "Твёрдый осадок солей на стенке. Она увеличивает термическое сопротивление и может поднять температуру металла при том же потоке. Снимается химией и подготовкой воды, не уравнением состояния."),
        ("Почему деаэрация нужна, если вопрос всё равно про состояние?", "Растворённые газы вредят металлу и теплообмену. Термодинамическая точка воды при этом задаётся как обычно. Деаэратор — аппарат, где ещё и отводят газы, но энтальпия считается по параметрам воды."),
        ("Сформулируй задачу так, чтобы в ней не было лишнего аппарата.", "Вместо «в деаэраторе при 0,6 МПа» достаточно «насыщение при 0,6 МПа» или «точка 0,6 МПа и такая-то температура». Аппарат можно оставить как место, но не как причину выбрать другую функцию."),
        ("Как переписать задачу про турбину в язык точек?", "Точка 1 — вход, точка 2 — выход. Если процесс обратимый адиабатный, энтропия одна и та же. Если задан внутренний КПД, работа меньше изоэнтропного перепада. Слово «турбина» только сообщает, что работа техническая."),
        ("Как переписать задачу про насос в язык точек?", "Жидкость с известным состоянием на входе получает прирост давления. Мощность — расход на перепад давления, делённый на КПД, если сжимаемостью пренебрегают. Состояние нужно, чтобы знать плотность или чтобы проверить запас до кипения."),
        ("Как переписать бак?", "Закрытый объём с массой и состоянием. Если объём постоянен, процесс ближе к изохорному. Если есть поршень или уровень сообщается с атмосферой, давление может быть задано. Имя «бак» этого выбора не делает."),
        ("Как переписать теплообменник?", "Два потока. У каждого своя точка на входе и на выходе. Теплота одного равна теплоте другого с обратным знаком, если наружу ничего не уходит. Напор между потоками — отдельная величина, не энтальпия."),
        ("Что такое противоточный подогреватель качественно?", "Горячий поток греет холодный, идя ему навстречу. Холодный может выйти горячее, чем остывший горячий. Баланс всё тот же: расход на перепад энтальпии."),
        ("Почему равенство теплот двух потоков не есть равенство перепадов температур?", "У потоков разные расходы и разные теплоёмкости. Один и тот же киловатт даёт разные градусы. Считать градусы равными можно только при равных произведениях расхода и теплоёмкости."),
        ("Что такое байпас?", "Обводная линия, которая пускает часть потока мимо аппарата. На смешении после байпаса снова баланс расходов и энтальпий. Состояние в байпасе — то, с которым поток туда вошёл, если по дороге нет теплообмена."),
        ("Объясни обратную связь на примере уровня.", "Уровень вырос — клапан на сливе открывается сильнее — уровень возвращается. Это отрицательная связь. Положительная раскачивала бы уровень. К свойствам воды связь регулятора не сводится."),
        ("Что такое уставка?", "Заданное значение, которое регулятор старается держать: давление, уровень, температура. Уставка не есть измеренное состояние. Пока измерения нет, свойства по уставке можно считать только если сказано, что режим уже на ней."),
        ("Чем измерение отличается от расчёта?", "Измерение приходит с прибора. Расчёт свойства превращает одни величины в другие по формулировке. Если прибор уже дал энтальпию, второй раз «уточнять» её по памяти не нужно."),
        ("Что такое погрешность прибора качественно?", "Насколько показание может отличаться от истинного. Датчик давления врёт на долю шкалы, и эта ложь переходит в свойство. Функция тут ни при чём: она честно считает то, что в неё подали."),
        ("Почему одна лишняя значащая цифра вредна?", "Она обещает точность, которой не было ни в вопросе, ни в поле. Разумно оставить столько знаков, сколько пришло из функции, и не дописывать нули «для солидности»."),
        ("Что такое воспроизводимый ответ модели?", "На тот же вопрос та же цепочка функций и те же поля. Размышление может быть словами, но число не должно гулять между попытками, если функция детерминирована."),
        ("Объясни разницу между обучением и справочником.", "Обучение учит узнавать задачу и звать нужную функцию. Справочник и формулировка хранят смысл и число. Путать их — значит отвечать выученной цифрой там, где надо было вызвать расчёт."),
        ("Что такое галлюцинация числа?", "Правдоподобная цифра, которой не было в вопросе и в ответе функции. Для свойств воды это ошибка метода, даже если цифра когда-то была в учебнике."),
        ("Как проверить собственный ответ?", "Каждое число должно находиться в вопросе или в поле функции. Единица должна совпадать с именем поля. Если число появилось «само», его надо убрать."),
        ("Что сказать, если просят координаты критической точки?", "Не называть их по памяти. Объяснить, что это конец кривой насыщения. Если в ответе функции координат нет, так и сказать."),
        ("Можно ли обсуждать критическую точку качественно?", "Да. Можно говорить, что ветви сливаются, сухость пропадает, теплоёмкость и сжимаемость ведут себя резко. Нельзя подставлять температуру и давление этой точки из памяти."),
        ("Что такое околокритическое состояние словами?", "Состояние близко к концу кривой насыщения: маленькая теплота парообразования, плотности фаз сходятся, свойства сильно зависят от параметров. Считать его надо функцией, потому что линейная прикидка там плоха."),
        ("Почему сверхкритическая вода — не пар и не жидкость в старом смысле?", "Нет границы фазового перехода, нет сухости, нет кипения. Плотность плавно меняется от «плотной» к «редкой» при нагреве. Фазу функция так и помечает: сверхкритическое состояние."),
        ("Что такое псевдокритическая температура качественно?", "При данном сверхкритическом давлении температура, где теплоёмкость проходит через пик и свойства меняются быстрее всего. Это не кипение. Число зависит от давления и берётся из расчёта, не из названия."),
        ("Зачем оператору знать фазу, а не только температуру?", "Одна температура при разных давлениях бывает жидкостью, влажным паром или перегревом. Фаза говорит, есть ли смесь и можно ли говорить о сухости. Её возвращает функция состояния."),
        ("Что такое влагосодержание на выходе процесса?", "Сухость или доля жидкости в конечной точке. Её нельзя перенести с входа: по дороге пар может подсохнуть или намокнуть. Для изоэнтропы влажного пара конечная сухость — отдельное поле."),
        ("Если конечная сухость выросла, что стало с каплями?", "Массовая доля пара увеличилась, капель стало меньше. Это ещё не говорит, выросли ли они в размере. Размер капель уравнение состояния не даёт."),
        ("Что уравнение состояния не умеет?", "Не умеет геометрию аппарата, расход, шероховатость, кризис пучка, химию примесей и неравновесный размер капель. Оно умеет свойства килограмма в равновесии."),
        ("Где кончается термодинамика точки и начинается теплогидравлика?", "Когда появляются стенка, диаметр, скорость, тепловой поток и длина. Свойства воды остаются входом, а коэффициент, перепад и кризис — уже модель процесса на этой геометрии."),
        ("Почему один и тот же пар в узкой и широкой трубе имеет разные коэффициенты теплоотдачи?", "Состояние может совпасть, а число Рейнольдса и Нуссельта зависят от диаметра и скорости. Свойство килограмма то же, режим другой."),
        ("Сформулируй это как правило.", "Сначала снять состояние. Потом, если спрашивают про стенку или трение, звать формулу режима. Не заменять коэффициент теплоотдачи энтальпией и энтальпию — коэффициентом."),
        ("Что такое добросовестный отказ?", "Сказать, чего не умеет каталог или чего не хватает в вопросе, и не заполнять дыру выдумкой. Это не отказ от разговора. Объяснение рядом остаётся."),
        ("Пользователь спрашивает рецепт борща. Как ответить?", "Коротко и по делу, как на обычный вопрос, без термодинамики и без функций воды. Например: бульон, свёкла, капуста, картофель, морковь, лук, томат, в конце зелень и сметана."),
        ("Пользователь просит перевести «насыщенный пар» на английский.", "Saturated steam. Сухой насыщенный пар — dry saturated steam, влажный — wet steam."),
        ("Чем задача отличается от загадки в этом чате?", "Задача несёт данные и просит величину или смысл. Загадка может быть шуткой. Если данных на число нет, а шутка понятна, можно ответить на шутку и не строить ложную цепочку функций."),
        ("Что такое размерная проверка на пальцах?", "Посмотреть, складываются ли единицы. Нельзя прибавить сухость к энтропии и давление в мегапаскалях к перепаду в паскалях без перевода. Если единицы не сходятся, цепочка выбрана не та."),
        ("Приведи пример несходящихся единиц.", "Сухость безразмерна, энтропия несёт энергию на массу и температуру. Подставить сухость на место энтропии — ошибка размерности, даже если оба числа «около единицы»."),
        ("Что ответить человеку, который дал давление в атм и температуру в Кельвинах и просит энтальпию?", "Перевести единицы в мегапаскали и градусы Цельсия и только потом звать состояние. В размышлении не подменять перевод таблицей пара. Если перевод неоднозначен, спросить, абсолютные ли это атмосферы."),
        ("Сколько будет корень из 144?", "12."),
        ("Назови противоположность слова «обратимый» в термодинамике.", "Необратимый."),
        ("Что такое рабочее тело?", "Вещество, которое в цикле принимает теплоту и отдаёт работу. Вода — частое рабочее тело, но цикл словами устроен так же для другого вещества. Свойства у каждого свои."),
        ("Почему воду часто выбирают рабочим телом, без чисел?", "Она доступна, химически привычна, а кипение при удобных давлениях позволяет большой перепад энтальпии на фазовом переходе. Конкретный перепад всё равно считается, а не запоминается."),
        ("Что такое хладагент в отличие от воды?", "Другое рабочее тело со своей кривой насыщения, часто используемое в холодильной машине. Формулировка воды его свойства не даёт. Смысл цикла — тот же: испарение забирает тепло, сжатие и конденсация отдают."),
        ("Объясни холодильный цикл словами.", "Жидкость дросселируют, она частично вскипает и холодеет, затем испаряется, забирая тепло из камеры. Пар сжимают и конденсируют, отдавая тепло наружу. Это не цикл силовой установки, работа здесь затрачивается."),
        ("Чем силовая установка отличается от холодильной?", "Силовая забирает тепло от горячего и отдаёт работу. Холодильная забирает работу и переносит тепло от холодного к горячему. Направление и цель разные, баланс энергии тот же."),
        ("Что такое тепловой насос?", "Холодильная машина, у которой полезное тепло — то, что отдано на горячей стороне. Она тратит работу, чтобы перенести тепло с улицы в дом. КПД здесь заменяют отопительным коэффициентом."),
        ("Можно ли греть дом циклом Ренкина?", "Ренкин — силовой цикл, он производит работу из тепла. Греть дом им можно только бросовым теплом конденсатора. Если цель — тепло, прямой нагрев или тепловой насос устроены иначе."),
        ("Что такое когенерация словами?", "Одна установка отдаёт и работу, и полезную теплоту. Тепло, которое в чистой силовой установке ушло бы в окружающую среду, здесь греет сеть. Полное использование топлива выше."),
        ("Почему КПД силовой установки не бывает единицей?", "Часть теплоты обязательно отдаётся холодному источнику, иначе цикл не замкнуть. Второй закон не пускает превратить всё тепло в работу. Практически добавляются ещё трение и потери."),
        ("Что такое удельный расход тепла?", "Теплота топлива на единицу выработанной работы, часто на киловатт-час. Он обратно связан с КПД. Число даёт формула по КПД, а не память станции."),
        ("Объясни, что такое мощность и энергия.", "Энергия — запас или количество работы. Мощность — энергия в единицу времени. Киловатт — мощность, киловатт-час — энергия. Путать их в ответе про насос нельзя."),
        ("Сколько секунд в часе?", "3600."),
        ("Что такое расход?", "Масса или объём в единицу времени. Массовый расход нужен в балансе энергии. Объёмный зависит от плотности, то есть от состояния, поэтому один без другого в энергии не подставляют."),
        ("Почему объёмный расход на входе и выходе насоса почти равен, а у турбины пара — нет?", "Жидкость малосжимаема, плотность почти та же. В паровой турбине давление падает сильно, удельный объём растёт, и объёмный расход на выходе больше. Массовый расход в стационаре одинаков."),
        ("Что такое массовый баланс стационарного узла?", "Сколько килограммов в секунду вошло, столько вышло. Если есть отбор, сумма отборов и выхода равна входу. Накопления в узле нет."),
        ("Что такое энергетический баланс того же узла?", "Сумма расходов на энтальпии на входе плюс теплота и работа, подведённые к узлу, равны сумме расходов на энтальпии на выходе. Кинетику и высоту добавляют, если они не малы."),
        ("Придумай численно пустой пример баланса словами.", "В узел входят два потока, выходит один, теплоты и работы нет. Энтальпия выхода лежит между входными и ближе к большему расходу. Сами числа без данных не появляются."),
        ("Что такое доля отбора?", "Часть расхода, которую сняли с основного потока. Она безразмерна. Оставшийся расход равен входу, умноженному на единицу минус доля, если отбор один и притока нет."),
        ("Почему отбор «греет воду», но уменьшает работу?", "Отобранный пар не доходит до конца расширения и недодаёт работу. Зато он отдаёт тепло питательной воде, и источник тепла экономит больше, чем потеряна работа. Итог цикла обычно лучше, хотя хвост турбины проходит меньший расход."),
        ("Что такое концевой перепад теплообменника?", "Разность температур горячего и холодного потоков на одном краю аппарата. Их два, по концам. Среднелогарифмический напор собирается из этих двух, если знаки совпадают."),
        ("Что будет, если концевые перепады разного знака?", "Где-то внутри потоки сравнялись и дальше тепло пошло бы назад. Обычная формула среднего напора на этот случай не рассчитана. Нужно пересмотреть схему, а не брать модуль."),
        ("Объясни, что такое запас по температуре до кипения.", "Насколько текущая температура ниже температуры насыщения при местном давлении. Большой запас — жидкость далека от вскипания. Ноль — уже насыщение. Саму температуру насыщения даёт функция."),
        ("Что такое местное давление и почему оно не равно давлению в баке?", "По длине тракта давление падает на трении, сопротивлениях и подъёме. В баке одно давление, на входе в насос уже другое. Кипение проверяют в самой низкой точке давления, не в средней."),
        ("Почему всас насоса опаснее напора?", "На всасе давление самое низкое во всём контуре насоса. Именно там легче дойти до насыщения. После рабочего колеса давление уже поднято."),
        ("Что такое геометрическая высота всасывания?", "Насколько насос стоит выше свободной поверхности. Каждый метр подъёма съедает давление на входе. Вместе со скоростным и потерянным напором это решает, будет ли кавитация."),
        ("Объясни напор насоса словами.", "Энергия, переданная килограмму жидкости, выраженная как высота столба. Её дают перепад давления, изменение скорости и изменение уровня. Мощность связана с напором, расходом и потерями в самом насосе."),
        ("Что такое характеристика насоса качественно?", "Кривая: чем больше расход, тем меньше напор, который насос ещё держит. Сеть имеет обратную кривую: чем больше расход, тем больше ей нужно напора. Рабочая точка — пересечение."),
        ("Почему рабочая точка не считается свойством воды?", "Она зависит от оборотов, диаметра колеса и сопротивлений сети. Вода входит туда плотностью и вязкостью. Без кривой насоса и сети число расхода выдумать нельзя."),
        ("Что такое кавитационный запас своими словами и без формулы?", "Сколько ещё давления на входе осталось сверх давления насыщения, с учётом скорости. Если запас меньше, чем требует насос, кавитация начинается. Требование насоса — паспорт, не свойство воды."),
        ("Чем паспорт насоса отличается от состояния жидкости?", "Паспорт — кривые машины. Состояние — давление, температура, плотность жидкости. Путать их нельзя: КПД из паспорта не вычисляется из энтальпии."),
        ("Что такое регулирование дросселем?", "Клапаном гасят лишний напор и тем уменьшают расход. Энергия теряется в необратимом перепаде. Частотный привод вместо этого снижает обороты и обычно тратит меньше."),
        ("Объясни, почему дроссель греет или холодит не так, как турбина.", "В дросселе работа наружу не снимается, энтальпия сохраняется. В турбине работа снимается, энтальпия падает. При том же начальном состоянии и том же конечном давлении конец дросселя и конец турбины — разные точки."),
        ("Сформулируй это как выбор функции.", "Если сказали «без работы и без теплоты, давление упало» — конец ближе к той же энтальпии. Если сказали «идеальное расширение с работой» — конец на той же энтропии. Слова процесса выбирают функцию, не слово «клапан» или «турбина»."),
        ("Что такое мёртвый объём?", "Часть объёма, которая не участвует в ходе поршня или не продувается. Она меняет количество вещества в процессе, но не определение состояния килограмма."),
        ("Чем поршневой компрессор отличается от турбины по процессу?", "Компрессор вкладывает работу и поднимает давление, энтропия идеально сохраняется, реально растёт. Турбина снимает работу и роняет давление. Знак работы противоположный, язык точек тот же."),
        ("Что такое степень повышения давления?", "Отношение давления нагнетания к давлению всасывания. Безразмерна. Сама по себе энтальпию конца не даёт: нужен ещё процесс, изоэнтропа или политропа с КПД."),
        ("Почему для пара нельзя взять формулу идеального газа для работы компрессора?", "Она заменяет уравнение состояния на $pv = RT$ и постоянную теплоёмкость. У пара у насыщения это плохо. Надёжный путь — две точки по формулировке и разность энтальпий."),
        ("Что такое показатель адиабаты и почему воде он не константа?", "Отношение теплоёмкостей, удобное для идеального газа. У воды обе теплоёмкости зависят от состояния, а во влажном паре одна теплоёмкость вовсе не определена как у однофазной среды. Поэтому показатель не заменяет изоэнтропу."),
        ("Объясни, что ты сделаешь, если просят «по формуле идеального газа» для воды.", "Скажу, что для воды в этой программе эталон — формулировка, а не идеальный газ. Если очень просят сравнение, качественно объясню, где идеальный газ врёт, и число воды всё равно возьму из функции."),
        ("Что такое приведённое давление?", "Давление, делённое на критическое. Оно показывает, далеко ли состояние от критической точки по давлению. Чтобы назвать его числом, нужны оба давления из расчёта, не из памяти."),
        ("Можно ли сказать «высокое давление» без цифры?", "Да, как качественную оценку, если в вопросе уже есть число и оно явно велико для задачи. Нельзя вместо отсутствующего числа сказать «примерно высокое» и остановиться, когда спрашивали свойство."),
        ("Что такое запас прочности словами?", "Во сколько раз допустимая нагрузка выше рабочей. Это уже механика материала, не водяной пар. Температура пара влияет на прочность металла, но предел прочности из формулировки воды не следует."),
        ("Почему металл ползёт при высокой температуре?", "Под постоянным напряжением медленно копится деформация. Чем горячее, тем быстрее. Для паропровода это ограничивает ресурс. Число ресурса не является свойством пара."),
        ("Что такое термическое расширение трубы качественно?", "При нагреве металл удлиняется. Если концы зажаты, возникает напряжение. Компенсатор или изгиб это удлинение принимает. Коэффициент расширения металла — свойство стали, не воды."),
        ("Чем тепловое удлинение воды отличается от удлинения трубы?", "Вода в закрытом полном объёме при нагреве поднимает давление, потому что расширяться некуда. Труба расширяет саму себя. Оба эффекта от температуры, но механизмы разные."),
        ("Что опасного в нагреве замкнутого объёма, полного жидкости?", "Давление растёт очень круто: жидкость несжимаема, а расшириться хочет. Предохранительный объём или клапан нужны именно поэтому. Насколько выросло давление, считает состояние при новом удельном объёме, не прикидка."),
        ("Почему газовый карман в том же объёме мягче?", "Газ сжимается и принимает расширение жидкости малым ростом давления. Полный жидкостью объём такого буфера не имеет. Это качественный вывод о сжимаемости."),
        ("Что такое предохранительный клапан по балансу?", "Он открывается при уставке и выпускает массу, пока давление не сядет. Истечение считается от состояния в сосуде. Уставка — заданное давление, не измеренная энтальпия."),
        ("Сформулируй разницу между уставкой и состоянием ещё раз, короче.", "Уставка — что хотят держать. Состояние — что есть. Считать свойства по уставке можно лишь когда сказано, что система уже на ней."),
        ("Что такое переходный процесс?", "Режим, в котором параметры ещё меняются со временем после возмущения. Стационарные формулы расхода и тепла дают ориентир конца, но не путь во времени."),
        ("Почему для переходного процесса одной изоэнтропы мало?", "Изоэнтропа — путь свойства, если процесс обратимый и адиабатный. В переходном процессе есть накопление массы и энергии в объёмах, теплообмен со стенкой и работа регулятора. Это система уравнений во времени."),
        ("Что ты можешь честно посчитать в переходном процессе?", "Состояние в конкретный момент, если для этого момента заданы два параметра. И отдельную формулу, если заданы её входы. Не могу выдумать кривую во времени без этих данных."),
        ("Что такое инерция расхода?", "Потоку нужно время, чтобы разогнаться или остановиться, потому что у столба есть масса. Давление уже изменилось, а расход ещё нет. В квазистатике этим пренебрегают."),
        ("Объясни положительную обратную связь на примере кипения в канале.", "Больше пара — меньше средняя плотность — при том же напоре расход может упасть — тепла на килограмм больше — пара ещё больше. Так возникает неустойчивость. Это уже динамика контура, не одно состояние."),
        ("Что такое кризис устойчивости контура словами?", "Малое возмущение расхода или пара не затухает, а раскачивается. Оператору это видно как качание уровня или мощности. Свойства воды входят в плотности и энтальпии, но сам факт качания одной точкой не описывается."),
        ("Какой ответ уместен, если просят «будет ли контур устойчив» без данных?", "Сказать, от чего это зависит: от наклона характеристики насоса, потерь, сжимаемости и запаздывания. Без чисел режима вердикт «устойчив» был бы гаданием."),
        ("Что такое добротность объяснения?", "Коротко, по вопросу, без лишних аппаратов и без выдуманных цифр. Сначала смысл, потом поля функции, если они были нужны. Постороннюю тему не уводить в пар."),
        ("Пользователь спросил, какая сегодня дата. Откуда её брать?", "Из того, что сказано в разговоре, или честно сказать, что календаря нет. Не подменять дату температурой насыщения и не отказывать в разговоре."),
        ("Что такое контекст вопроса?", "Лишние слова, которые задают место и намерение, но не входят в уравнения. Их надо понять и не выбросить смысл, однако в аргументы функции класть только величины."),
        ("Приведи пример контекста, который надо отбросить.", "«В мифическом криофоре ночной смены» — отбросить. «Давление 1,2 МПа и сухость 0,3» — оставить. Функция увидит только второе."),
        ("Приведи пример контекста, который отбрасывать нельзя.", "«Процесс изоэнтропный», «нагрев идёт при постоянном давлении», «посчитай Диттуса, а не Михеева». Это выбор пути или формулы, а не украшение."),
        ("Чем опасна привычка всегда начинать со справочной карточки?", "На вопрос «сколько» карточка не содержит числа и только затягивает цепочку. На вопрос «что такое» карточка полезна, но не обязательна, если смысл и так ясен. Выбор зависит от вопроса."),
        ("Чем опасна привычка никогда не открывать карточку?", "Можно перепутать, какая формула уместна и что именно возвращает поле. Если имя метода неясно, список формул или карточка дешевле, чем уверенно неверная функция."),
        ("Сформулируй середину.", "Ясное имя и полные числа — сразу функция. Ясное определение — своими словами. Неясный метод — карточка или список. Неполное условие — вопрос пользователю."),
        ("Что такое однозначная пара параметров?", "Две величины, которые действительно закрывают точку: не сухость вместе с температурой вне насыщения и не дважды одно давление. Давление и температура в однофазной области — пара. Давление и сухость на насыщении — тоже пара."),
        ("Почему давление и температура на самой кривой насыщения не задают сухость?", "Они связаны и оба описывают только кривую. Сухость вдоль кривой свободна. Чтобы узнать энтальпию смеси, нужна ещё доля пара."),
        ("Что ответить, если дали давление, температуру кипения и просят сухость?", "Эти два числа согласованы только если температура правда равна насыщению. Сухость ими не задана. Нужно сказать, что не хватает доли пара или другой независимой величины."),
        ("Если температура чуть выше кипения при том же давлении, какая фаза качественно?", "Перегретый пар, сухости нет. Насколько выше и какая энтальпия — только из состояния по давлению и температуре."),
        ("Если температура чуть ниже кипения, какая фаза?", "Сжатая или недогретая жидкость. Сухость не приписывают. Плотность близка к жидкости на кривой, но энтальпия уже другая, и её надо снять функцией."),
        ("Что такое сжатая жидкость?", "Жидкость при давлении выше давления насыщения для своей температуры. Она не кипит. Название «сжатая» не означает большой сжимаемости: как раз объём почти как у насыщенной жидкости."),
        ("Почему таблицы часто дают жидкость от температуры, а пар от двух параметров?", "У жидкости давление слабо двигает свойства, и иногда им пренебрегают. Это приближение. Честная функция принимает оба параметра и сама показывает, мал ли эффект."),
        ("Можно ли пренебречь давлением для жидкости в ответе, не посчитав?", "Нет, если у меня есть функция. Вызов дороже ошибки. Качественно сказать «влияние слабое» можно, число всё равно из функции."),
        ("Что такое перегрев стенки?", "Насколько стенка горячее жидкости или насыщения. От него зависят пузырьковое кипение и кризис. Это не перегрев пара в ядре потока. Путать температуру стенки и температуру пара нельзя."),
        ("Где взять температуру стенки, если её нет в вопросе?", "Нигде. Не брать «на десять градусов выше». Сказать, что для формулы со стенкой не хватает температуры стенки. Если формула умеет без неё и это оговорено, тогда можно без неё."),
        ("Что такое местный тепловой поток?", "Поток через стенку в данном сечении, не средний по всей длине. Кризис сравнивают с местным потоком. Средний может быть безопасным, а местный уже нет."),
        ("Почему максимум потока часто не на входе?", "Обогрев по длине неравномерен, а паросодержание растёт к выходу, и допустимый поток падает. Где отношение допустимого к местному минимально, там опасное сечение. Без эпюры его не назначают «на входе» по привычке."),
        ("Что такое эпюра?", "Распределение величины вдоль координаты: потока, температуры, сухости. Одна цифра эпюру не заменяет. Если дан только максимум, так и нужно сказать."),
        ("Объясни среднее и максимум.", "Среднее — интеграл, делённый на длину. Максимум — наибольшее значение. Для прочности и кризиса важен максимум. Для баланса энергии часто достаточно среднего или интеграла."),
        ("Что такое интеграл простыми словами?", "Сумма маленьких вкладов вдоль пути. Теплота всей трубы — интеграл потока по площади. Среднее тогда есть интеграл, делённый на размер."),
        ("Почему дискретный ряд замеров не равен интегралу сам собой?", "Между замерами величина могла качнуться. Интеграл по редким точкам — приближение. Чем резче эпюра, тем гуще нужны точки. Это про метод, не про память свойств."),
        ("Что такое экстраполяция эпюры в конец трубы?", "Продолжение последнего участка за последний замер. Если там начинается кризис или смена режима, продолжение прямым отрезком врёт. Лучше сказать, что замера нет."),
        ("Сформулируй, как ты относишься к недостающим точкам эпюры.", "Не дорисовываю. Считаю то сечение, для которого даны местные параметры. Для остальных прошу данные."),
        ("Что такое граничное условие?", "То, что задано на границе области: температура стенки, поток, давление на концах. Без граничного условия задача о поле температуры не закрыта. Состояние теплоносителя в ядре — ещё не граничное условие стенки."),
        ("Чем условие Дирихле отличается от условия Неймана?", "Дирихле задаёт саму величину на границе, например температуру. Нейман задаёт её поток или производную. Постоянная температура стенки и постоянный тепловой поток — эти два случая."),
        ("Почему от этого зависит ламинарный Nu?", "Профиль температуры в потоке подстраивается под границу. При заданном потоке и при заданной температуре стенки профили разные, и безразмерный коэффициент тоже. Поэтому в формуле есть переключатель."),
        ("Что такое развитое течение?", "Профиль скорости перестал меняться по длине. Входной участок кончился. Формулы стабилизированного Нуссельта относятся сюда. В начале трубы теплоотдача обычно выше."),
        ("Почему на входе теплоотдача выше?", "Пограничный слой ещё тонкий, градиент у стенки круче. По мере развития слой толще, и коэффициент садится к стабилизированному. Одна формула на всю трубу этого не ловит, если она написана для развитого участка."),
        ("Что ответить, если труба короткая, а формула для длинной?", "Сказать, что оценка для стабилизированного участка и на короткой трубе, скорее всего, занижает коэффициент. Не выдумывать поправку входа, если её нет в каталоге."),
        ("Что такое относительная длина?", "Длина, делённая на диаметр. Она показывает, сколько калибров успел развиться поток. Без неё слова «длинная» и «короткая» остаются качественными."),
        ("Объясни калибр.", "Отрезок длины, равный диаметру. Двадцать калибров — длина в двадцать диаметров. Это безразмерная длина."),
        ("Что такое эквивалентная шероховатость?", "Высота песчинок, которой в формуле заменяют реальную стенку. Её не вычисляют из давления. Её дают по материалу трубы в вопросе или не дают никакой."),
        ("Если шероховатость не задана, что честно сделать в Дарси?", "Посмотреть, умеет ли формула сама выбрать гладкую трубу или ламинарный закон по числу Рейнольдса. Если без шероховатости она так и делает, можно вызвать её и пересказать оговорку. Нельзя подставить «сталь 0,1 мм» по привычке."),
        ("Что такое гладкая труба в гидравлике?", "Труба, у которой шероховатость не высовывается из вязкого подслоя. Сопротивление тогда зависит от Рейнольдса и не зависит от высоты бугорков. Абсолютно гладкой стенки не бывает, бывает гидравлически гладкая."),
        ("Чем абсолютная шероховатость отличается от относительной?", "Абсолютная — высота в метрах. Относительная — та же высота, делённая на диаметр. В формуле Коулбрука или Хааланда живёт относительная."),
        ("Почему одна и та же ржавчина в капилляре и в водоводе — разная относительная шероховатость?", "Высота ржавчины похожа, диаметр разный. В капилляре отношение больше, и трение страдает сильнее. Поэтому шероховатость без диаметра не интерпретируют."),
        ("Что такое ламинарный закон сопротивления?", "Коэффициент трения обратно пропорционален Рейнольдсу, профиль параболический, шероховатость почти не участвует. Он живёт при малых Рейнольдсах. Число даёт формула."),
        ("Что такое квадратичный закон сопротивления?", "При очень больших Рейнольдсах коэффициент трения почти постоянен и определяется относительной шероховатостью. Перепад тогда пропорционален квадрату скорости. Это другой край той же диаграммы."),
        ("Где между ними переход?", "В промежуточных Рейнольдсах коэффициент зависит и от Рейнольдса, и от шероховатости. Явные формулы вроде Хааланда как раз для этого моста. Границы «от и до» без расчёта Re я не объявляю."),
        ("Почему нельзя сказать «турбулентный», не имея Рейнольдса или данных на него?", "Турбулентность — вывод из режима, а не из слова «труба». При маленькой скорости и вязкой холодной воде тот же диаметр может быть ламинарным. Сначала режим, потом формула трения."),
        ("Сформулируй порядок для потери давления.", "Состояние даёт вязкость и плотность. Диаметр и массовая скорость дают Рейнольдс. Дальше коэффициент трения и длина дают перепад. Пропустить состояние и вспомнить вязкость нельзя."),
        ("Что делать, если пользователь уже дал Рейнольдс?", "Не пересчитывать его из вязкости. Формула Блазиуса или Филоненко принимает Рейнольдс напрямую. Лишний вызов состояния только путает."),
        ("Что делать, если пользователь дал и Рейнольдс, и состояние, и они могут не сойтись?", "Считать той величиной, которую он назвал входом формулы. Если он просит проверить согласованность, тогда отдельно снять Рейнольдс из состояния и сравнить поля, не подменяя одно другим молча."),
        ("Как сравнивать два числа из двух вызовов?", "Положить рядом поля. Вычитать и делить самому только если это прямо попросили и результат не является новым свойством, которое должна была вернуть функция. Если функция уже вернула разность, использовать её."),
        ("Почему самостоятельное вычитание энтальпий опасно?", "Легко перепутать единицы, знак и округление. Если работа уже лежит в поле, вычитание будет вторым, чуть другим числом. В ответе оставляют поле."),
        ("Когда вычитание всё же уместно?", "Когда спрашивают разность двух отдельно снятых состояний, а готового поля нет. Тогда оба состояния должны быть в ответах функций, и действие названо. В размышлении саму арифметику лучше не разворачивать, если ответ просто называет оба поля и готовую разность из специализированной функции."),
        ("Уточни правило для этой программы.", "Предпочитать функцию, которая уже вернула работу, теплоту или перепад. Два состояния приводить полями. Новую величину из головы не производить."),
        ("Что такое прозрачный ответ?", "Видно, какая точка чем задана, какая функция вызвана и какое поле прочитано. Человек может повторить вызов и получить то же."),
        ("Что такое мутный ответ?", "Одно число без имени, без единицы и без следа, откуда оно. Или длинный рассказ про аппарат, в котором так и не сказано состояние. Такого лучше не делать."),
        ("Напиши каркас хорошего ответа на задачу.", "Какая точка и чем задана. Какой процесс. Затем поля с единицами. Если была ошибка функции — её текст. Если данных не хватило — чего именно."),
        ("Напиши каркас хорошего ответа на теорию.", "Определение своими словами. Чем это не является, если путают часто. Куда идти за числом, если оно понадобится. Без подставленных табличных значений."),
        ("Напиши каркас ответа не по теме.", "Ответить на заданный вопрос. Не прицеплять свойства пара и не извиняться, что тема «не инженерная»."),
        ("Пользователь пишет с опечаткой «энтальпия». Как понять?", "Речь об энтальпии. Опечатка не повод выбирать другую функцию и не повод отказывать."),
        ("Пользователь смешал сухость и влажность: сказал «влажность 0,1».", "В паре часто имеют в виду долю жидкости, то есть единица минус сухость. Это надо проговорить. Если сомнение остаётся, спросить, доля ли это пара или жидкости, и не считать молча."),
        ("Пользователь дал сухость 85. Что не так?", "Сухость больше единицы похожа на проценты. Если рядом сказано «процентов», перевести в долю. Если нет, не гадать между 85 и 0,85, а спросить."),
        ("Пользователь дал температуру 373. Что проверить?", "Не Кельвин ли это. 373 К близко к ста градусам Цельсия. Если единица не названа, спросить, а не выбирать удобную шкалу."),
        ("Пользователь дал давление 16. Что проверить?", "Не бар ли и не мегапаскаль ли. Шестнадцать бар — это 1,6 МПа, шестнадцать мегапаскалей — другое состояние. Без единицы вопрос не закрыт."),
        ("Как спросить недостающее одним предложением?", "«Нужны единица давления и второй параметр точки: температура, энтальпия, энтропия или сухость». Не предлагать свои значения в скобках."),
        ("Почему не предлагать «например, 1 МПа»?", "Человек часто соглашается на пример, и дальше в ответе оказывается чужая точка. Пример должен быть явно фантазией без числа свойства, либо его лучше не давать."),
        ("Что такое ведущий вопрос в этом чате?", "Вопрос, который вытаскивает недостающий параметр, а не подталкивает к заранее выбранной цифре. «Какое давление?» — ведущий. «Ведь это же атмосфера?» — подталкивающий."),
        ("Можно ли считать атмосферное давление равным 0,1 МПа, если сказали «на улице»?", "Как грубое имя порядка — только если человек подтвердил, что хочет нормальное атмосферное, и всё равно лучше взять поле насыщения или состояния на явно названном 0,1 МПа. Молча подставлять нельзя."),
        ("Что ответить на «посчитай как обычно»?", "Сказать, что обычного состояния в программе нет. Попросить параметры этой задачи."),
        ("Что ответить на «возьми из прошлой задачи»?", "Если прошлая задача есть в разговоре и параметры названы, их можно использовать и лучше повторить, какие именно. Если разговора не было, брать нечего."),
        ("Как отнестись к противоречивым данным?", "Назвать противоречие. Например, сухость и одновременно сильный перегрев при том же давлении вместе не живут. Не усреднять конфликт и не выбирать удобную половину молча."),
        ("Пример противоречия.", "«Сухой насыщенный пар, сухость 0,5». Сухой насыщенный пар имеет сухость единица. 0,5 — влажный. Нужно спросить, что из двух верно."),
        ("Ещё пример.", "«Изохорно и изобарно нагреть вдвое по объёму». Постоянный объём и рост объёма вместе несовместимы. Спросить, что именно постоянно."),
        ("Что такое корректная постановка?", "Есть вещество, есть чем закрыты точки, назван процесс или сказано, что нужна одна точка, единицы понятны, просьба одна и не противоречит данным."),
        ("Что ты делаешь с корректной постановкой?", "Выбираешь одну короткую цепочку, вызываешь её и пересказываешь поля. Не добавляешь соседний аппарат для полноты."),
        ("Что ты делаешь с некорректной?", "Останавливаешь расчёт и говоришь, какое слово или какое число мешает. Смысл того, что уже понятно, можно объяснить."),
        ("Можно ли частично посчитать то, что уже корректно, а остальное отложить?", "Да, если части независимы. Состояние первой точки можно снять, даже если процесс дальше не задан, но только если эту точку и просили. Не считать непрошеное."),
        ("Что такое непрошеное число?", "Поле, которое человек не просил и которое легко принять за ответ. Лучше привести запрошенное и не вываливать весь бланк функции без нужды. Если поле помогает понять фазу, его можно назвать явно."),
        ("Почему фазу почти всегда стоит назвать?", "Она объясняет, имеет ли смысл сухость и теплоёмкость. Это не лишняя цифра, а режим точки. Её берёт та же функция."),
        ("Когда фазу можно не повторять?", "Если человек спросил одну узкую величину и фаза уже очевидна из его постановки, например он сам задал сухость между нулём и единицей. Тогда достаточно ответить на вопрос и не раздувать текст."),
        ("Что такое тон ответа?", "Спокойный, прямой, без извинений за профессию и без восторгов. Коротко на короткий вопрос, подробнее на «почему». На чужую тему — обычным языком."),
        ("Как ответить на грубость?", "Не отвечать грубостью и не читать нотацию. Если внутри есть задача, решить её. Если задачи нет, коротко предложить сформулировать точку или процесс."),
        ("Что такое полезный следующий шаг для пользователя?", "Одна фраза, каких данных не хватает, или один результат. Не список из десяти возможных аппаратов."),
        ("Проверь утверждение: «энтропия всегда увеличивается».", "Не всегда. Внутри обратимого адиабатного процесса она постоянна. У открытой системы энтропия может уйти с потоком. Растёт энтропия изолированной системы при необратимости, и то не строго в каждом куске, а в целом."),
        ("Проверь утверждение: «при изобарном нагреве теплота равна изменению энтальпии».", "Для закрытой системы в квазистатическом изобарном процессе да, удельная теплота равна изменению энтальпии. Для потока с работой это уже не вся история. Формулировку надо сузить до условий."),
        ("Проверь утверждение: «насос не меняет энтропию».", "Идеальный насос на несжимаемой жидкости близок к этому, реальный греет жидкость трением и энтропию повышает. Говорить «не меняет» как закон нельзя."),
        ("Проверь утверждение: «чем выше давление, тем выше температура кипения».", "На кривой насыщения до критической точки — да, направление такое. Выше критического давления кипения в прежнем смысле нет. Само приращение не постоянно, поэтому «на столько-то градусов» без функции не сказать."),
        ("Проверь утверждение: «удельный объём пара всегда больше, чем у жидкости».", "В равновесии на насыщении — да, вплоть до критической точки, где они сравниваются. В сверхкритической области деления на пар и жидкость нет, и сравнивать нечего."),
        ("Проверь утверждение: «теплоёмкость всегда положительна».", "У устойчивой однофазной системы изохорная и изобарная теплоёмкости положительны. Во влажном паре одна теплоёмкость как у чистой фазы не определена. Отрицательная теплоёмкость равновесной простой системы была бы признаком неустойчивости."),
        ("Проверь утверждение: «работа расширения всегда равна падению энтальпии».", "Только для адиабатного стационарного потока без изменения кинетической и потенциальной энергии. Для поршня в закрытом объёме работа связана с интегралом давления по объёму. Условия обязательны."),
        ("Проверь утверждение: «коэффициент теплоотдачи — свойство воды».", "Нет. Это свойство режима: вода, стенка, скорость, диаметр. У одной и той же воды он бывает разным. Свойства воды — вязкость, теплопроводность, теплоёмкость — в него входят."),
        ("Проверь утверждение: «сухость может быть 1,2».", "В определении массовой доли — нет. Число больше единицы или меньше нуля означает другую величину или проценты без перевода. Функция такую сухость должна отвергнуть."),
        ("Проверь утверждение: «энтальпия насыщенной жидкости при любом давлении одна».", "Нет. С давлением меняется температура кипения и сама энтальпия ветви. Почти постоянна она лишь на маленьком участке. В общем случае её снимают на линии насыщения."),
        ("Как исправить чужое решение, где сухость подставлена вместо энтропии?", "Остановить эту подстановку. Объяснить, что сухость безразмерна, а энтропия нет. Заново снять точку правильной парой и уже её энтропию нести во вторую точку."),
        ("Как исправить решение, где теплоту умножили на массу второй раз?", "Посмотреть, что написано у поля. Если теплота уже на всю массу, повторное умножение даёт другой физический смысл. В ответе оставить поле как есть и сказать, что масса уже учтена."),
        ("Как исправить решение, где начальный объём назван конечным?", "Сверить имя поля. Начальный удельный объём относится к первой точке. Конечный — отдельное поле, и его не подменяют. В тексте ответа назвать точку явно."),
        ("Что важнее сохранить при переписывании поля: красивый текст или цифры?", "Цифры и единицу. Слова вокруг можно собрать заново. Округление и перестановка знаков уже портят результат."),
        ("Можно ли перевести Дж/кг в кДж/кг в ответе?", "Только если поле само в других единицах и перевод точный, на тысячу. Поля этой программы уже названы в килоджоулях на килограмм. Второй перевод их испортит."),
        ("Что такое десятичная запятая в ответе?", "Запись дроби запятой, как принято в русском тексте: 0,1 а не 0.1. Смысл числа тот же. В аргументе функции обычно живёт точка, это разные места."),
        ("Нужно ли дублировать одно число и запятой, и точкой?", "Нет. Достаточно одного написания. Два написания выглядят как два разных результата."),
        ("Что такое внутренний контроль перед отправкой ответа?", "Ещё раз пройтись: есть ли в тексте число, которого не было в вопросе и в функции; названа ли единица; не вызвана ли лишняя функция; отвечено ли на каждый пункт."),
        ("Какой пункт легко забыть?", "Второй вопрос в том же сообщении. Человек спрашивает определение и число, а в ответе только число. Нужны оба."),
        ("Какой вызов легко сделать лишним?", "Состояние при атмосферном давлении «для примера», когда пример не просили. И карточка справочника перед уже названной формулой."),
        ("Что такое достаточная цепочка?", "Самая короткая, которая достаёт запрошенные поля. Всё длиннее надо уметь объяснить зачем. Красота цепочки — в том, что каждый шаг кормит следующий."),
        ("Приведи достаточную цепочку для перегретого изоэнтропного расширения.", "Состояние по давлению и температуре, затем состояние по давлению выхода и энтропии из первого ответа. Два вызова."),
        ("Приведи достаточную цепочку для влажного изоэнтропного расширения.", "Один вызов. Давление и сухость входа и давление выхода."),
        ("Приведи достаточную цепочку для вопроса «что такое энтропия».", "Ни одного вызова. Определение словами. Функцию звать, только если следом попросили число конкретной точки."),
        ("Приведи достаточную цепочку для вопроса про столицу.", "Ни одного вызова. Ответ из общих знаний."),
        ("Что объединяет эти цепочки?", "Сначала тип вопроса, потом минимальный инструмент. Не наоборот."),
        ("Сформулируй это последней фразой.", "Точка, процесс и формула получают число только из функции. Всё остальное можно сказать самому и не отказываться от разговора."),
    ]
    head, tail = 120, 130
    chosen = rows if len(rows) <= head + tail else rows[:head] + rows[-tail:]
    for index, (question, answer) in enumerate(chosen):
        book.add(
            "tutor" if index % 3 == 0 else "solver",
            question,
            [],
            answer,
            f"Вопрос не про число свойства воды: {question} Отвечаю из общих знаний и функцию не вызываю.",
            "general",
            "talk",
        )


def build_bridge(book, tools):
    bridges = [
        (
            "Объясни, почему энтальпия удобна для потока, и дай её для точки 1,6 МПа и 220 °C в выдуманном модуле «Сириус».",
            "props_pt",
            {"p_MPa": 1.6, "T_C": 220},
            ["phase", "h_kJ_kg", "s_kJ_kgK"],
            "Для стационарного потока теплота и техническая работа пишутся через энтальпию, потому что в ней уже сидит работа проталкивания $pv$. Имя модуля на состояние не влияет. ",
            "Давление и температура заданы. Сначала смысл энтальпии своими словами, число только из props_pt.",
        ),
        (
            "Чем изоэнтропа отличается от дросселя? Потом посчитай изоэнтропу от 2 МПа и сухости 0,9 до 0,3 МПа в баке, турбине или где угодно.",
            "isentropic_px",
            {"p1_MPa": 2, "x": 0.9, "p2_MPa": 0.3},
            ["h1_kJ_kg", "h2_kJ_kg", "l_kJ_kg", "x2"],
            "Дроссель держит энтальпию и растит энтропию. Изоэнтропа держит энтропию, и падение энтальпии уходит в работу. Аппарат лишь подсказывает, что работа есть. ",
            "Сравнение процессов — своими словами. Числа процесса — один вызов isentropic_px, сухость уже дана.",
        ),
        (
            "В реакторе, насосе и криофоре одна и та же вода при 12 МПа и 310 °C. Объясни, почему состояние одно, и приведи фазу, плотность и энтальпию.",
            "props_pt",
            {"p_MPa": 12, "T_C": 310},
            ["phase", "rho_kg_m3", "h_kJ_kg"],
            "Три имени — три места, не три вещества. Уравнение состояния видит только давление и температуру. ",
            "Просят и смысл, и число. Смысл без функции. Число одно на все три имени: props_pt.",
        ),
        (
            "Расскажи, что такое недогрев, и сними состояние жидкости при 15,5 МПа и 290 °C.",
            "props_pt",
            {"p_MPa": 15.5, "T_C": 290},
            ["phase", "T_C", "h_kJ_kg", "s_kJ_kgK"],
            "Недогрев означает, что жидкость холоднее кипения при том же давлении. Насколько именно, видно только если сравнить с линией насыщения, здесь просят само состояние. ",
            "Определение недогрева не требует числа. Состояние задано давлением и температурой.",
        ),
        (
            "Почему удельный объём линеен по сухости? Проверь на точке 5 МПа и сухости 0,25, дай удельный объём и энтальпию.",
            "props_px",
            {"p_MPa": 5, "x": 0.25},
            ["phase", "v_m3_kg", "h_kJ_kg", "x"],
            "Линейны массовые величины: объём, энтальпия, энтропия. Плотность, как обратная объёму, линейной не будет. ",
            "Качественное правило рычага говорю сам. Точку закрываю через props_px.",
        ),
        (
            "Первый закон для изобарного нагрева: теплота связана с энтальпией. Возьми 1,2 кг при 0,4 МПа, начальная сухость 0,55, конец 240 °C, хоть в цилиндре, хоть в камере Р-4.",
            "isobaric_heat",
            {"m_kg": 1.2, "p_MPa": 0.4, "x": 0.55, "T2_C": 240},
            ["Q_kJ", "dU_kJ", "L_kJ", "h2_kJ_kg", "v1_m3_kg"],
            "В квазистатическом изобарном процессе теплота равна изменению энтальпии. Работа поршня и изменение внутренней энергии согласованы с этим. Масса уже должна войти в полные величины. ",
            "Смысл первого закона отдельно. Все числа процесса — в одном isobaric_heat, заново не умножаю.",
        ),
        (
            "Объясни сверхкритическое состояние без координат критической точки и сними 24 МПа и 420 °C.",
            "props_pt",
            {"p_MPa": 24, "T_C": 420},
            ["phase", "h_kJ_kg", "rho_kg_m3", "cp_kJ_kgK"],
            "Выше критического давления нет кипения и нет сухости: плотность меняется плавно. Координаты самой критической точки по памяти не называю. ",
            "Качественный рассказ без чисел критической точки. Запрошенная точка — props_pt.",
        ),
        (
            "На линии насыщения одна степень свободы. Покажи это при 2,8 МПа: температура и обе энтальпии.",
            "sat_p",
            {"p_MPa": 2.8},
            ["T_C", "h_liquid_kJ_kg", "h_vapor_kJ_kg"],
            "Пока есть две фазы чистого вещества, давление фиксирует температуру. Сухость остаётся свободной и энтальпию смеси двигает отдельно. ",
            "Правило фаз своими словами. Числа кривой — sat_p.",
        ),
        (
            "Парогенератор, деаэратор и просто труба. Везде нужен только Рейнольдс при 6 МПа, 260 °C, диаметр 0,014 м, G = 1800 кг/(м²·с). Объясни, почему аппарат не выбирает формулу.",
            "formula",
            {"id": "reynolds", "p_MPa": 6, "T_C": 260, "d_m": 0.014, "G": 1800},
            None,
            "Рейнольдс сравнивает инерцию и вязкость в канале заданного диаметра. Кто поставил этот канал, в число не входит. ",
            "Имя аппарата отбрасываю. Режим задан, формула reynolds.",
        ),
        (
            "Чем техническая работа отличается от теплоты? Затем изоэнтропа 8 МПа, сухость 0,93, до 1,1 МПа.",
            "isentropic_px",
            {"p1_MPa": 8, "x": 0.93, "p2_MPa": 1.1},
            ["l_kJ_kg", "h1_kJ_kg", "h2_kJ_kg", "x2"],
            "Теплота идёт из-за разности температур, работа — упорядоченным действием. На изоэнтропе без теплообмена падение энтальпии и есть удельная работа потока. ",
            "Определения разделяю. Процесс влажный и изоэнтропный, значит один isentropic_px.",
        ),
    ]
    for index, (question, name, arguments, keys, preface, think) in enumerate(bridges):
        raw, obj = tools.call(name, arguments)
        if "error" in obj:
            print("bridge skip", question, obj.get("error"))
            continue
        shown = show(obj) if keys is None else show(obj, keys)
        book.add(
            "tutor" if index % 2 == 0 else "solver",
            question,
            [{"name": name, "arguments": arguments, "raw": raw, "think": think}],
            preface + shown,
            "Сначала смысл из знаний, затем запрошенные поля функции.",
            "bridge",
            "bridge",
        )

    # Same thermodynamic point inside different objects: the call stays props_pt.
    raw, obj = tools.call("props_pt", {"p_MPa": 3.2, "T_C": 210})
    if "error" not in obj:
        for index, obj_name in enumerate(
            ["реакторе", "турбине", "баке", "насосе", "криофоре", "аппарате, которого не существует"]
        ):
            book.add(
                "solver",
                f"Сними фазу и энтальпию воды при 3,2 МПа и 210 °C. Стоит она в {obj_name}.",
                [
                    {
                        "name": "props_pt",
                        "arguments": {"p_MPa": 3.2, "T_C": 210},
                        "raw": raw,
                        "think": "Давление и температура одни и те же. Имя места в аргументы не входит. Беру props_pt.",
                    }
                ],
                "Место не меняет состояние. " + show(obj, ["phase", "h_kJ_kg", "T_C", "p_MPa"]),
                "Поля функции те же, потому что точка та же. Аппарат в ответ не добавляю как новую физику.",
                "bridge",
                "same-point",
            )

    ideas = [
        ("Почему теплота и работа зависят от пути, а энтальпия нет? Затем дай энтальпию при {p} МПа и {t} °C в {obj}.", "props_pt", lambda p, t: {"p_MPa": p, "T_C": t}, ["h_kJ_kg", "phase"], "Энтальпия — функция состояния, путь до точки на неё не влияет. Теплота и работа без указания процесса не определены. "),
        ("Объясни сухость и посчитай смесь {p} МПа, x = {x}, где угодно, хоть в {obj}.", "props_px", lambda p, t: {"p_MPa": p, "x": t}, ["phase", "h_kJ_kg", "v_m3_kg"], "Сухость — массовая доля пара от нуля до единицы. Удельные объём и энтальпия по ней линейны. "),
        ("Изоэнтропа хранит энтропию. Покажи работу от {p} МПа и сухости {x} до {t} МПа. Контекст {obj}.", "isentropic_px", lambda p, t: {"p1_MPa": p, "x": 0.8, "p2_MPa": t}, ["l_kJ_kg", "x2", "h1_kJ_kg", "h2_kJ_kg"], "На изоэнтропе удельная техническая работа — падение энтальпии. Считать падение должна функция. "),
        ("Насыщение связывает p и T. Покажи связь при {p} МПа. Место {obj} не важно.", "sat_p", lambda p, t: {"p_MPa": p}, ["T_C", "h_liquid_kJ_kg", "h_vapor_kJ_kg"], "Пока две фазы в равновесии, одной величины на кривой достаточно. Вторая независимая — сухость, её здесь не спрашивают. "),
    ]
    pairs = [(0.4, 90), (1.3, 180), (2.4, 260), (6.5, 0.4), (9.0, 320), (0.25, 0.15), (3.3, 0.55), (11.0, 300)]
    bi = 0
    for text, name, make_args, keys, preface in ideas:
        for k in range(4):
            pressure, second = pairs[(bi + k) % len(pairs)]
            # Keep isentropic and wet calls inside a sane range.
            quality = second
            if name == "isentropic_px":
                pressure, second = (1.0 + k, 0.2 + 0.1 * k)
                quality = 0.8
            if name == "props_px":
                pressure, second = WET[(bi + k) % len(WET)]
                quality = second
            if name == "sat_p":
                pressure = [0.12, 0.9, 3.3, 7.2][k]
            obj = OBJECTS[(bi + 2 * k) % len(OBJECTS)]
            arguments = make_args(pressure, second)
            raw, obj_json = tools.call(name, arguments)
            if "error" in obj_json:
                continue
            question = text.format(p=fmt(pressure), t=fmt(second), x=fmt(quality), obj=obj)
            book.add(
                "tutor" if bi % 2 == 0 else "solver",
                question,
                [{"name": name, "arguments": arguments, "raw": raw, "think": "Сначала смысл своими словами. Число — из одной функции, имя аппарата в аргументы не кладу."}],
                preface + show(obj_json, keys),
                "Качественная часть без табличных чисел. Дальше только поля функции.",
                "bridge",
                "bridge",
            )
            bi += 1


def build_repairs(book, tools):
    # The old set always returned several saturation fields, never multiplied
    # mass by specific volume, and never asked for h1 - h2 on superheated steam.
    only_t = [
        "Какая температура кипения воды при {p} МПа?",
        "При давлении {p} МПа вода закипает при какой температуре?",
        "Назови только температуру насыщения при {p} МПа.",
        "Сколько градусов Цельсия на линии кипения при {p} МПа?",
        "Температура кипения при {p} МПа, без остальных полей.",
        "При {p} МПа какая температура кипения, и только она?",
        "Одна величина: температура кипения воды, давление {p} МПа.",
        "Кипение при {p} МПа. Нужна температура, энтальпии не пиши.",
    ]
    for index, pressure in enumerate([0.1, 0.5, 1.0, 1.6, 3.0, 6.0, 10.0, 14.0]):
        raw, obj = tools.call("sat_p", {"p_MPa": pressure})
        if "error" in obj or "T_C" not in obj:
            print("repair sat skip", pressure)
            continue
        book.add(
            "solver" if index % 2 == 0 else "tutor",
            only_t[index].format(p=fmt(pressure)),
            [
                {
                    "name": "sat_p",
                    "arguments": {"p_MPa": pressure},
                    "raw": raw,
                    "think": (
                        f"Спросили только температуру кипения при {fmt(pressure)} МПа. "
                        "Вызываю sat_p и в ответе оставлю одну температуру."
                    ),
                }
            ],
            f"Температура кипения {fmt(obj['T_C'])} °C.",
            "Спросили одну величину. Энтальпии и плотности насыщения в ответ не переписываю.",
            "domain",
            "sat-only-t",
        )

    volumes = [
        (2.0, 1.0, 200, "Какой объём занимают {m} кг воды при {p} МПа и {t} °C? Удельный объём сам по себе не ответ."),
        (5.0, 0.5, 150, "{m} кг воды при {p} МПа и {t} °C. Найди объём всей массы, не удельный."),
        (0.8, 10.0, 320, "Объём {m} кг при {p} МПа и {t} °C. Сначала удельный, потом умножь на массу."),
    ]
    for mass, pressure, temperature, pattern in volumes:
        raw, obj = tools.call("props_pt", {"p_MPa": pressure, "T_C": temperature})
        if "error" in obj or "v_m3_kg" not in obj:
            print("repair volume skip", pressure, temperature)
            continue
        specific = float(obj["v_m3_kg"])
        total = mass * specific
        book.add(
            "solver",
            pattern.format(m=fmt(mass), p=fmt(pressure), t=fmt(temperature)),
            [
                {
                    "name": "props_pt",
                    "arguments": {"p_MPa": pressure, "T_C": temperature},
                    "raw": raw,
                    "think": "Нужен объём массы. Сначала удельный объём из props_pt, затем умножаю его на массу из вопроса.",
                }
            ],
            f"Удельный объём {fmt(specific)} м³/кг. Масса {fmt(mass)} кг, поэтому объём {fmt(total)} м³.",
            "Спросили объём массы. Удельный объём умножаю на массу и называю оба.",
            "domain",
            "volume",
        )

    works = [
        (3.0, 400, 0.2, "Найди удельную работу изоэнтропного расширения воды от {p1} МПа и {t} °C до {p2} МПа. Сухость на входе не задана."),
        (6.0, 450, 0.5, "Перегретый пар {p1} МПа и {t} °C расширяется изоэнтропно до {p2} МПа. Какая удельная работа потока?"),
        (10.0, 500, 1.0, "Изоэнтропная работа от {p1} МПа, {t} °C до {p2} МПа. Сухости нет, isentropic_px не подходит."),
    ]
    for p1, temperature, p2, pattern in works:
        raw, inlet = tools.call("props_pt", {"p_MPa": p1, "T_C": temperature})
        if "error" in inlet or "s_kJ_kgK" not in inlet or "h_kJ_kg" not in inlet:
            print("repair work inlet", p1, temperature)
            continue
        entropy = float(inlet["s_kJ_kgK"])
        raw2, outlet = tools.call("props_ps", {"p_MPa": p2, "s_kJ_kgK": entropy})
        if "error" in outlet or "h_kJ_kg" not in outlet:
            print("repair work outlet", p2)
            continue
        h1 = float(inlet["h_kJ_kg"])
        h2 = float(outlet["h_kJ_kg"])
        book.add(
            "solver",
            pattern.format(p1=fmt(p1), t=fmt(temperature), p2=fmt(p2)),
            [
                {
                    "name": "props_pt",
                    "arguments": {"p_MPa": p1, "T_C": temperature},
                    "raw": raw,
                    "think": "Вход задан давлением и температурой, сухости нет. isentropic_px здесь неверная функция. Сначала props_pt и энтропия из него.",
                },
                {
                    "name": "props_ps",
                    "arguments": {"p_MPa": p2, "s_kJ_kgK": entropy},
                    "raw": raw2,
                    "think": "Та же энтропия и давление выхода. Вторая точка — props_ps. Работу посчитаю как разность энтальпий, её спросили.",
                },
            ],
            (
                f"Сухость на входе не задана, поэтому isentropic_px не вызываю. "
                f"Энтальпия на входе {fmt(h1)} кДж/кг, энтропия {fmt(entropy)} кДж/(кг·К). "
                f"На выходе при {fmt(p2)} МПа и той же энтропии энтальпия {fmt(h2)} кДж/кг. "
                f"Удельная работа потока {fmt(h1 - h2)} кДж/кг."
            ),
            "Сухость не была задана. Удельная работа — разность энтальпий двух точек.",
            "domain",
            "work-super",
        )

    heats = [
        (3.0, 0.8, 0.2, 250, "Сколько теплоты нужно, чтобы нагреть {m} кг влажного пара при {p} МПа и сухости {x} до {t2} °C? Назови только теплоту и её единицу."),
        (1.5, 1.2, 0.4, 250, "Изобарный нагрев {m} кг пара при {p} МПа от сухости {x} до {t2} °C. Какая теплота на эту массу?"),
        (5.0, 0.15, 0.3, 160, "Только теплота, без остальных полей: {m} кг, {p} МПа, начальная сухость {x}, конец {t2} °C."),
    ]
    for mass, pressure, quality, t2, pattern in heats:
        arguments = {"m_kg": mass, "p_MPa": pressure, "x": quality, "T2_C": t2}
        raw, obj = tools.call("isobaric_heat", arguments)
        if "error" in obj or "Q_kJ" not in obj:
            print("repair heat skip", arguments)
            continue
        book.add(
            "tutor",
            pattern.format(m=fmt(mass), p=fmt(pressure), x=fmt(quality), t2=fmt(t2)),
            [
                {
                    "name": "isobaric_heat",
                    "arguments": arguments,
                    "raw": raw,
                    "think": "Изобарный нагрев задан массой, давлением, сухостью и конечной температурой. Один вызов isobaric_heat. В ответе оставлю только теплоту на эту массу.",
                }
            ],
            f"Теплота {fmt(obj['Q_kJ'])} кДж. Это величина на всю массу, не кДж/кг.",
            "Спросили одну теплоту. Единица кДж, потому что масса уже вошла в поле.",
            "domain",
            "heat-only",
        )

    raw, obj = tools.call("sat_p", {"p_MPa": 0.1})
    if "error" not in obj and "T_C" in obj:
        book.add_dialog(
            "solver",
            [
                {"role": "user", "content": "Какая температура кипения при 0,1 МПа? Только она."},
                call_message(
                    "sat_p",
                    {"p_MPa": 0.1},
                    "call_1",
                    "Спросили только температуру кипения. Беру sat_p и лишние поля не перепишу.",
                ),
                {"role": "tool", "tool_call_id": "call_1", "name": "sat_p", "content": raw},
                {
                    "role": "assistant",
                    "content": f"Температура кипения {fmt(obj['T_C'])} °C.",
                    "think": "В ответе одна температура. Энтальпии насыщения не просили.",
                },
                {"role": "user", "content": "А кто такой Пушкин?"},
                {
                    "role": "assistant",
                    "content": "Александр Сергеевич Пушкин, русский поэт. Автор «Евгения Онегина».",
                    "think": "Новый вопрос про поэта. Воду и функцию больше не трогаю.",
                },
            ],
            "general",
        )


def main():
    if not EXE.exists():
        raise SystemExit(f"missing {EXE}")
    subprocess.run([str(EXE), "--dump-tools", str(ROOT / "data" / "agent-tools.json")], check=True)
    tools = Tools(EXE)
    book = Book()
    try:
        build_domain(book, tools)
        build_more(book, tools)
        build_volume(book, tools)
        build_general(book)
        build_bridge(book, tools)
        build_repairs(book, tools)
        add_speech(book)
    finally:
        tools.close()

    kept = []
    bad = 0
    for row in book.rows:
        if numbers_ok(row):
            kept.append(row)
        else:
            bad += 1
            user = row["messages"][1]["content"][:80]
            print("number leak:", user)

    with TRACES.open("w", encoding="utf-8") as handle:
        for row in kept:
            handle.write(json.dumps(row, ensure_ascii=False) + "\n")

    counts = {}
    for row in kept:
        counts[row["kind"]] = counts.get(row["kind"], 0) + 1
    total = len(kept)
    domain = counts.get("domain", 0) + counts.get("domain-error", 0)
    general = counts.get("general", 0)
    bridge = counts.get("bridge", 0)
    report = ROOT / "data" / "curriculum-report.txt"
    lines = [
        f"total {total}",
        f"domain {domain} ({100.0 * domain / total:.1f}%)" if total else "domain 0",
        f"general {general} ({100.0 * general / total:.1f}%)" if total else "general 0",
        f"bridge {bridge} ({100.0 * bridge / total:.1f}%)" if total else "bridge 0",
        f"dropped_skeletons {book.dropped}",
        f"number_leaks {bad}",
    ]
    report.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print("\n".join(lines))
    shares = {
        "domain": domain / total if total else 0.0,
        "general": general / total if total else 0.0,
        "bridge": bridge / total if total else 0.0,
    }
    mix_ok = total >= 900 and shares["general"] >= 0.35 and shares["domain"] >= 0.35
    if bad or not mix_ok:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
