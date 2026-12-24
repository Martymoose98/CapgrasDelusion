"""work_orders.py - brings the page of the work orders up to date.

    python work_orders.py                                   checks the orders, and writes progress and the two cards
    python work_orders.py --count <functions> <bytes> <time>   the same, with a new point for the curve (2026-12-22T11:30)

The orders are written by hand, in docs/work_orders.json. This tool adds what can be looked up: the date of every order that is
done, from its commit, and how much of each part of the game is rebuilt, from the tables in docs/atlas.md. It writes them to
docs/work_orders_facts.json, with the agent hours that are left (docs/agent_hours.json, by tools/agent_hours.py), and draws
docs/work_orders_light.svg and docs/work_orders_dark.svg, the cards in the README.

Run it from the repository's folder. Needs git, and nothing else.
"""
import argparse
import datetime
import html
import json
import pathlib
import subprocess

DOCS = pathlib.Path(__file__).resolve().parent.parent / "docs"
ORDERS = DOCS / "work_orders.json"
FACTS = DOCS / "work_orders_facts.json"
AGENTS = DOCS / "agent_hours.json"

STATES = ("doing", "todo", "done")
PERCENT = 100.0
PLAYED_PRIORITIES = ("1", "2", "3")  # of the atlas: what a player sees and does; the engine below it grows along with that

CARD_WIDTH = 840
CARD_HEIGHT = 236
MARGIN = 28
GAUGE_TOP = 104
GAUGE_HEIGHT = 22
OVERSHOOT = 9  # so far the lines of a frame run past its corners, as those round the game's small map do
LINE_STEP = 24
SHOWN_ORDERS = 3

THEMES = {
    "light": {"ground": "#e9ebe9", "ink": "#17191b", "muted": "#5a6063", "track": "#d3d7d4", "fill": "#2c7d5b"},
    "dark": {"ground": "#15181a", "ink": "#e4e7e4", "muted": "#9aa2a0", "track": "#2a2f31", "fill": "#4fae86"},
}


def read_tables(text):
    """The rows of the two tables in the atlas: (layer, part or None, functions, bytes, built functions, built share in percent)."""
    rows = []

    for line in text.splitlines():
        cells = [cell.strip().strip("*") for cell in line.strip().strip("|").split("|")]

        if len(cells) != 7 or not cells[-1].endswith(("%", "-")) or cells[0].startswith("-"):
            continue

        has_part = not cells[1].replace(",", "").isdigit()
        counts = cells[2:4] if has_part else cells[1:3]
        functions, size = (int(count.replace(",", "")) for count in counts)
        built = 0 if cells[5] == "-" else int(cells[5].replace(",", ""))
        share = 0.0 if cells[6] == "-" else float(cells[6].rstrip(" %"))
        rows.append((cells[0], cells[1] if has_part else None, functions, size, built, share))

    return rows


def get_commit_date(commit):
    """The day of a commit; an error if there is none."""
    return subprocess.run(["git", "-C", str(DOCS), "show", "-s", "--format=%cs", commit], check=True, capture_output=True,
                          text=True).stdout.strip()


def check_orders(data):
    for order in data["orders"]:
        name = order["title"]

        if order["status"] not in STATES or order["group"] not in data["groups"]:
            raise SystemExit(f"{name}: no such status or group")

        if (order["status"] == "done") != ("commit" in order):
            raise SystemExit(f"{name}: what is done has a commit, and nothing else has")


def get_effort(rows):
    """How many agent hours are left: the bytes that are, over what an hour of an agent has brought, by the better and the worse rate.
    And what they would cost, if an hour goes on taking as much as it did."""
    agents = json.loads(AGENTS.read_text(encoding="utf-8"))
    left = sum(size * (1 - share / PERCENT) for layer, part, _, size, _, share in rows if part and layer in PLAYED_PRIORITIES)
    rates = sorted((agents["bytes_per_hour"], agents["recent"]["bytes_per_hour"]))

    hours_left = [left / rate for rate in reversed(rates)]
    price = agents["dollars"] / agents["hours"]

    return {"bytes_left": round(left), "hours_left": [round(hours) for hours in hours_left],
            "dollars_left": [round(hours * price) for hours in hours_left], **agents}


def draw_card(theme, share, built, total, orders):
    colours = THEMES[theme]
    width = CARD_WIDTH - 2 * MARGIN
    right = CARD_WIDTH - MARGIN
    bottom = GAUGE_TOP + GAUGE_HEIGHT
    counts = {state: sum(order["status"] == state for order in orders) for state in STATES}
    doing = [order["title"] for order in orders if order["status"] == "doing"]
    said = f"{share:.0f} % of the game's code is rebuilt: {built:,} of {total:,} functions"

    lines = [
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {CARD_WIDTH} {CARD_HEIGHT}" width="{CARD_WIDTH}" '
        f'height="{CARD_HEIGHT}" role="img" aria-label="{said}" font-family="Palatino Linotype, Book Antiqua, Palatino, Georgia, serif">',
        f'<rect width="{CARD_WIDTH}" height="{CARD_HEIGHT}" fill="{colours["ground"]}"/>',
        f'<text x="{MARGIN}" y="42" font-size="24" fill="{colours["ink"]}">Work orders</text>',
        f'<text x="{MARGIN}" y="84" font-size="17" fill="{colours["muted"]}"><tspan font-size="34" fill="{colours["ink"]}">'
        f'{share:.0f} %</tspan>  of the game\'s code is rebuilt</text>',
        f'<text x="{right}" y="84" font-size="16" text-anchor="end" fill="{colours["muted"]}">{built:,} of {total:,} functions</text>',
        f'<rect x="{MARGIN}" y="{GAUGE_TOP}" width="{width}" height="{GAUGE_HEIGHT}" fill="{colours["track"]}"/>',
        f'<rect x="{MARGIN}" y="{GAUGE_TOP}" width="{width * share / PERCENT:.1f}" height="{GAUGE_HEIGHT}" fill="{colours["fill"]}"/>',
        f'<path d="M{MARGIN - OVERSHOOT} {GAUGE_TOP}H{right + OVERSHOOT}M{MARGIN - OVERSHOOT} {bottom}H{right + OVERSHOOT}'
        f'M{MARGIN} {GAUGE_TOP - OVERSHOOT}V{bottom + OVERSHOOT}M{right} {GAUGE_TOP - OVERSHOOT}V{bottom + OVERSHOOT}" '
        f'stroke="{colours["ink"]}" stroke-width="2" fill="none"/>',
    ]
    top = bottom + OVERSHOOT + LINE_STEP

    for index, title in enumerate(doing[:SHOWN_ORDERS]):
        lines.append(f'<text x="{MARGIN}" y="{top + index * LINE_STEP}" font-size="16" fill="{colours["ink"]}">'
                     f'<tspan fill="{colours["muted"]}">In work  </tspan>{html.escape(title)}</text>')

    for index, (state, label) in enumerate((("doing", "in work"), ("todo", "open"), ("done", "done"))):
        lines.append(f'<text x="{right}" y="{top + index * LINE_STEP}" font-size="16" text-anchor="end" fill="{colours["muted"]}">'
                     f'<tspan fill="{colours["ink"]}">{counts[state]}</tspan> {label}</text>')

    return "\n".join(lines + ["</svg>", ""])


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--count", nargs=3, metavar=("FUNCTIONS", "BYTES", "TIME"))
    options = parser.parse_args()

    data = json.loads(ORDERS.read_text(encoding="utf-8"))
    check_orders(data)
    rows = read_tables((DOCS / "atlas.md").read_text(encoding="utf-8"))
    whole = next(row for row in rows if row[0] == "all")

    history = data["history"]

    if options.count:
        functions, size, time = options.count
        datetime.datetime.fromisoformat(time)
        history.append({"at": time, "functions": int(functions), "bytes": int(size)})
        text = ORDERS.read_text(encoding="utf-8")
        last = json.dumps(history[-2]).replace("{", "{ ").replace("}", " }")
        new = json.dumps(history[-1]).replace("{", "{ ").replace("}", " }")
        assert text.count(last) == 1
        ORDERS.write_text(text.replace(last, f"{last},\n    {new}"), encoding="utf-8", newline="\n")

    if history[-1]["functions"] != whole[4]:
        raise SystemExit("the last point of the curve is not the count in docs/atlas.md")

    facts = {
        "functions": whole[2],
        "bytes": whole[3],
        "parts": [{"layer": layer, "part": part, "bytes": size, "built": built, "share": share}
                  for layer, part, functions, size, built, share in rows if part],
        "effort": get_effort(rows),
        "dates": {order["commit"]: get_commit_date(order["commit"]) for order in data["orders"] if "commit" in order},
    }
    FACTS.write_text(json.dumps(facts, indent=1) + "\n", encoding="utf-8", newline="\n")
    share = PERCENT * history[-1]["bytes"] / whole[3]

    for theme in THEMES:
        card = draw_card(theme, share, whole[4], whole[2], data["orders"])
        (DOCS / f"work_orders_{theme}.svg").write_text(card, encoding="utf-8", newline="\n")

    print(f"{share:.1f} %, {len(data['orders'])} orders")


if __name__ == "__main__":
    main()
