"""Текст сравнения для README.md и README.ru.md: прозa и таблица считаются из json, чисел руками нет.

Блок между маркерами <!-- comparison:begin --> и <!-- comparison:end --> перезаписывается целиком.
"""
from __future__ import annotations

import re
from pathlib import Path

BEGIN = "<!-- comparison:begin -->"
END = "<!-- comparison:end -->"
NOR5 = ["R1", "R2", "R3", "VVER", "NODE"]  # однофазные наборы без области 5: у freesteam её нет
TABLE_ROWS = [
    ("(p,T)", "liquid", "pT", "R1"),
    ("(p,T)", "region 3", "pT", "R3"),
    ("(p,h)", "liquid", "ph", "R1"),
    ("(p,h)", "VVER", "ph", "VVER"),
    ("(p,h)", "mixture", "ph", "MIX"),
    ("(p,s)", "liquid", "ps", "R1"),
    ("T_s(p)", "", "tsat", "SATP"),
    ("sat", "", "sat", "SATP"),
]
TABLE_LIBS = ["undine-if97", "undine-cache", "undine-spline", "coolprop-if97h", "coolprop-svdsbtl", "freesteam"]
MONTHS_RU = ["января", "февраля", "марта", "апреля", "мая", "июня", "июля", "августа", "сентября", "октября", "ноября",
             "декабря"]
MONTHS_EN = ["January", "February", "March", "April", "May", "June", "July", "August", "September", "October",
             "November", "December"]
ROW_NAMES_RU = {"liquid": "жидкость", "region 3": "обл. 3", "VVER": "ВВЭР", "mixture": "смесь", "": ""}


class Facts:
    """Числа из summary-json с форматами под язык."""

    def __init__(self, summary: dict, ru: bool):
        self.s, self.ru = summary, ru

    def t(self, lib: str, func: str, name: str) -> float:
        return self.s["time"][f"{lib}|{func}|{name}"]["median"]

    def ns(self, x: float) -> str:
        text = f"{x:,.0f}".replace(",", " ") if x >= 100 else (f"{x:.0f}" if x >= 10 else f"{x:.1f}")
        return text.replace(".", ",") if self.ru else text

    def num(self, x: float, digits: int = 1) -> str:
        text = f"{x:.{digits}f}"
        return text.replace(".", ",") if self.ru else text

    def span(self, values: list[float], fmt) -> str:
        lo, hi = fmt(min(values)), fmt(max(values))
        return lo if lo == hi else f"{lo}–{hi}"

    def ratio_text(self, x: float) -> str:
        return f"{x:.0f}" if x >= 9.5 else self.num(x)

    def ratios(self, better: str, worse: str, funcs: list[str], sets: list[str] = NOR5) -> str:
        vals = [self.t(worse, f, n) / self.t(better, f, n) for f in funcs for n in sets]
        return self.span(vals, self.ratio_text)

    def times(self, lib: str, funcs: list[str], sets: list[str] = NOR5) -> str:
        return self.span([self.t(lib, f, n) for f in funcs for n in sets], self.ns)

    def err(self, lib: str, func: str, col: str, stat: str) -> str:
        x = self.s["acc"][f"{lib}|{func}|POOL"][col][stat]
        mant, exp = f"{x:.1e}".split("e")
        mant = mant[:-2] if mant.endswith(".0") else mant
        mant = mant.replace(".", "{,}") if self.ru else mant
        return f"${mant}\\cdot10^{{{int(exp)}}}$"

    def count(self, lib: str, func: str, col: str) -> int:
        return self.s["acc"][f"{lib}|{func}|POOL"][col]["n"]

    def big(self, lib: str, func: str, col: str, key: str) -> int:
        return self.s["acc"][f"{lib}|{func}|POOL"][col][key]


def check_claims(f: Facts) -> None:
    """Прозаические утверждения должны следовать из данных; иначе текст пересмотреть, а не подгонять."""
    for n in NOR5:
        assert f.t("undine-if97", "pT", n) < f.t("coolprop-if97h", "pT", n)
        assert f.t("undine-if97", "pT", n) < f.t("freesteam", "pT", n)
        for lib in ("coolprop-svdsbtl", "coolprop-if97h", "freesteam", "undine-if97", "undine-cache"):
            for func in ("ph", "ps"):
                assert f.t("undine-spline", func, n) < f.t(lib, func, n), (lib, func, n)
    assert f.t("undine-if97", "ph", "R1") < f.t("freesteam", "ph", "R1")
    # область 3 на (p,h): в 1.1.0 медианы undine и freesteam близки (разница в пределах разброса раундов)
    assert abs(f.t("undine-if97", "ph", "R3") / f.t("freesteam", "ph", "R3") - 1.0) < 0.10
    for n in NOR5:
        assert f.t("undine-if97", "ps", n) < f.t("freesteam", "ps", n)
        assert f.t("undine-if97", "ph", n) < f.t("coolprop-if97h", "ph", n)
    assert f.t("undine-spline", "mixpx", "MIX") > f.t("undine-cache", "mixpx", "MIX")
    assert f.t("undine-spline", "sat", "SATP") > f.t("undine-cache", "sat", "SATP")
    assert f.t("undine-if97", "tsat", "SATP") > f.t("coolprop-if97h", "tsat", "SATP")


def table(f: Facts) -> str:
    head = ["Query" if not f.ru else "Запрос", "undine IF97", "undine cache" if not f.ru else "undine кэш",
            "undine spline" if not f.ru else "undine сплайн", "CoolProp IF97.h", "CoolProp SVDSBTL", "freesteam"]
    lines = ["| " + " | ".join(head) + " |", "|" + "|".join(["---"] + ["---:"] * (len(head) - 1)) + "|"]
    for label, name, func, st in TABLE_ROWS:
        shown = ROW_NAMES_RU[name] if f.ru else name
        if label == "sat":
            title = "насыщение: $T_s, h', h'', \\rho'$" if f.ru else "saturation: $T_s, h', h'', \\rho'$"
        else:
            title = f"${label}$ {shown}".strip() if label != "T_s(p)" else "$T_s(p)$"
        cells = [f.ns(f.t(lib, func, st)) for lib in TABLE_LIBS]
        lines.append("| " + " | ".join([title, *cells]) + " |")
    assert all(line.count("|") == lines[0].count("|") for line in lines), "число столбцов таблицы расходится"
    return "\n".join(lines)


def intro(f: Facts) -> str:
    m = f.s["meta"]
    load = f"{f.num(m['load_min'])}–{f.num(m['load_max'])}"
    points = f.ns(m["points_per_set"])
    y, mo, d = m["date_msk"].split("-")
    date_ru = f"{int(d)} {MONTHS_RU[int(mo) - 1]} {y}"
    date_en = f"{int(d)} {MONTHS_EN[int(mo) - 1]} {y}"
    if f.ru:
        return (f"Сравнение undine **{m['undine_version']}** (релиз, код коммита `{m['undine_commit'][:7]}` на основе 1.0.0) с "
                f"CoolProp 8.1.0 и freesteam (`fff3a7d`) сделано {date_ru} (МСК). Все библиотеки собраны одинаково "
                f"({m['compiler']}; флаги {m['flags']}); время — медиана {m['rounds']} раундов, раунды чередуют библиотеки, "
                f"{points} точек на набор, виртуальная машина с фоновой нагрузкой (loadavg {load}). Абсолютные наносекунды "
                f"зависят от железа; отношения устойчивее. Точность считается против независимого эталона: IF97 (R7-97) в "
                f"четверной точности, написанного отдельно от undine и сверенного с таблицами R7-97. Цифры — для версии "
                f"{m['undine_version']}, где смесь на сплайне, обратные $(p,h)$, $(p,s)$ чистого IF97 и $T_s(p)$ без пары (`saturationTemperature`) ускорены, а полная пара насыщения на сплайне — нет.")
    return (f"A side-by-side measurement of undine **{m['undine_version']}** (release; code of commit "
            f"`{m['undine_commit'][:7]}`, based on 1.0.0) against CoolProp 8.1.0 and freesteam (`fff3a7d`) was taken on {date_en} (MSK). "
            f"Every library is built the same way ({m['compiler']}; flags {m['flags']}); time is the median of {m['rounds']} "
            f"rounds that interleave the libraries, {points} points per set, on a virtual machine with background load "
            f"(loadavg {load}). Absolute nanoseconds depend on the hardware; ratios travel better. Accuracy is measured "
            f"against an independent reference: IF97 (R7-97) in quadruple precision, written separately from undine and "
            f"checked against the R7-97 verification tables. The figures are for version {m['undine_version']}, where the "
            f"spline on the mixture, the pure-IF97 inverses $(p,h)$, $(p,s)$ and $T_s(p)$ alone (`saturationTemperature`) are sped up and the spline on the full saturation pair is not.")


def bullets(f: Facts) -> list[str]:
    a = f.ratios("undine-if97", "coolprop-if97h", ["pT"])
    b = f.ratios("undine-if97", "freesteam", ["pT"])
    c = f.ratios("undine-if97", "coolprop-if97h", ["ph", "ps"])
    d = f.ratios("undine-if97", "freesteam", ["ps"])
    fs = (f"{f.ns(f.t('undine-if97', 'ph', 'R1'))} vs {f.ns(f.t('freesteam', 'ph', 'R1'))}",
          f"{f.ns(f.t('undine-if97', 'ph', 'R3'))} vs {f.ns(f.t('freesteam', 'ph', 'R3'))}")
    phsp = [f.times("undine-spline", ["ph"]), f.times("undine-spline", ["ps"])]
    sv = [f.ratios("undine-spline", "coolprop-svdsbtl", ["ph"]), f.ratios("undine-spline", "coolprop-svdsbtl", ["ps"])]
    t_ph = f.err("undine-if97", "ph", "T", "max")
    t_med = f.err("undine-if97", "ph", "T", "median")
    t_bad = f.err("coolprop-if97h", "ph", "T", "max")
    sp_max = f.err("undine-spline", "ph", "T", "max")
    n_rho, n_half = f.big("coolprop-bicubic", "pT", "rho", "gt1e-3"), f.big("coolprop-bicubic", "pT", "rho", "gt50pct")
    n_ps = f.big("coolprop-bicubic", "ps", "T", "gt50pct")
    n_all = f.ns(f.count("coolprop-bicubic", "pT", "rho"))
    mix = [f.ns(f.t("undine-spline", "mixpx", "MIX")), f.ns(f.t("undine-cache", "mixpx", "MIX")),
           f.ns(f.t("undine-spline", "sat", "SATP")), f.ns(f.t("undine-cache", "sat", "SATP"))]
    ts = [f.ns(f.t("undine-if97", "tsat", "SATP")), f.ns(f.t("coolprop-if97h", "tsat", "SATP")),
          f.ns(f.t("undine-spline", "tsat", "SATP")), f.ns(f.t("undine-cache", "tsat", "SATP")),
          f.ns(f.t("freesteam", "tsat", "SATP"))]
    if f.ru:
        return [
            f"- Чистый IF97 $(p,T)$ в undine в {a} раза быстрее CoolProp IF97.h и в {b} раза быстрее freesteam.",
            f"- Обратные $(p,h)$ и $(p,s)$ чистого IF97 undine в {c} раза быстрее IF97.h (самый дешёвый вызов публичного "
            f"API: одно обратное решение). На $(p,h)$ в области 3 медианы undine и freesteam близки: {fs[1]} нс; в жидкости undine быстрее: "
            f"{fs[0]} нс; на $(p,s)$ undine в {d} раза быстрее freesteam.",
            f"- Сплайн undine — самый быстрый путь $(p,h)$ и $(p,s)$ из измеренных: {phsp[0]} и {phsp[1]} нс, в {sv[0]} и "
            f"{sv[1]} раза быстрее CoolProp `SVDSBTL&IF97`.",
            f"- Точность $T(p,h)$ против эталона: чистый IF97 undine — медиана {t_med}, максимум {t_ph}; CoolProp IF97.h и "
            f"freesteam — до {t_bad} (обратные уравнения IAPWS без доводки Ньютоном); сплайн — до {sp_max}.",
            f"- CoolProp `BICUBIC&HEOS` с таблицами по умолчанию молча даёт грубые ошибки: плотность $(p,T)$ отличается от "
            f"эталона больше чем на $10^{{-3}}$ у {n_rho} из {n_all} точек (больше 50 % — у {n_half}); $T(p,s)$ в жидкости "
            f"отличается больше чем на 50 % у {n_ps} точек.",
            f"- Слабое место 1.1.0 — полная пара насыщения на сплайне: {mix[2]} нс против {mix[3]} нс у кэша; смесь по $(p,x)$ на "
            f"сплайне — {mix[0]} нс против {mix[1]} нс у кэша. $T_s(p)$ без пары (`saturationTemperature`): чистый IF97 — {ts[0]} нс, "
            f"сплайн — {ts[2]} нс, кэш — {ts[3]} нс; IF97.h — {ts[1]} нс, freesteam — {ts[4]} нс.",
        ]
    return [
        f"- Pure IF97 $(p,T)$ in undine is {a}× faster than CoolProp IF97.h and {b}× faster than freesteam.",
        f"- Pure IF97 inverse $(p,h)$ and $(p,s)$ in undine are {c}× faster than IF97.h (its cheapest public-API call: one "
        f"inverse solve). On $(p,h)$ in region 3 the medians of undine and freesteam are close: {fs[1]} ns; in the liquid undine is faster: "
        f"{fs[0]} ns; on $(p,s)$ undine is {d}× faster than freesteam.",
        f"- The undine spline is the fastest $(p,h)$ and $(p,s)$ path measured: {phsp[0]} and {phsp[1]} ns, {sv[0]}× and "
        f"{sv[1]}× faster than CoolProp `SVDSBTL&IF97`.",
        f"- Accuracy of $T(p,h)$ against the reference: pure IF97 in undine has median {t_med}, maximum {t_ph}; CoolProp "
        f"IF97.h and freesteam reach {t_bad} (IAPWS backward equations without a Newton finish); the spline reaches {sp_max}.",
        f"- CoolProp `BICUBIC&HEOS` with default tables silently returns gross errors: $(p,T)$ density differs from the "
        f"reference by more than $10^{{-3}}$ at {n_rho} of {n_all} points (more than 50 % at {n_half}); liquid $T(p,s)$ is "
        f"off by more than 50 % at {n_ps} points.",
        f"- The weak spot in 1.1.0 is the spline on the full saturation pair: {mix[2]} ns against {mix[3]} ns for the cache; the "
        f"$(p,x)$ mixture on the spline takes {mix[0]} ns against {mix[1]} ns for the cache. $T_s(p)$ alone "
        f"(`saturationTemperature`): pure IF97 {ts[0]} ns, spline {ts[2]} ns, cache {ts[3]} ns; IF97.h {ts[1]} ns, freesteam {ts[4]} ns.",
    ]


def block(summary: dict, ru: bool) -> str:
    f = Facts(summary, ru)
    check_claims(f)
    unit = ("Время в таблице — нс на вызов. CoolProp IF97.h вызван самым дешёвым способом публичного API."
            if ru else "Times below are ns per call. CoolProp IF97.h is called through the cheapest public-API path.")
    return "\n".join([BEGIN, intro(f), "", *bullets(f), "", unit, "", table(f), END])


def update_readme(path: Path, summary: dict, ru: bool, check: bool) -> bool:
    text = path.read_text(encoding="utf-8")
    pattern = re.compile(re.escape(BEGIN) + ".*?" + re.escape(END), re.S)
    new = pattern.sub(lambda _: block(summary, ru), text)
    if new == text:
        return True
    if not check:
        path.write_text(new, encoding="utf-8")
    return False
