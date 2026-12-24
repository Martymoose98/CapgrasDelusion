"""agent_hours.py - how long the AI's agents have worked on this, how much they get done in an hour, and what it would have cost.

    python agent_hours.py <folder with the agents' logs> [--without <word> ...]

Most of the code is written by agents of Claude Code. Each leaves a log, a .jsonl file with a time in every line, and beside it a
.meta.json with its name. An agent's hours are the time between its lines, without breaks of more than ten minutes. What was done in
them is taken from the curve in docs/work_orders.json: all of it over all hours, and what came last over the hours in which it did.
Work that was done without an agent is in the first number too, so that one flatters.

The logs also say how many tokens each answer took. They are priced as Claude's API lists them, with those of the session that the agents
belong to, whose log lies beside the folder. Nobody paid that sum: it says how much computing it was.

Writes docs/agent_hours.json, which tools/work_orders.py and the page of the work orders read. Run it before work_orders.py. Needs
nothing but Python.
"""
import argparse
import datetime
import json
import pathlib
import statistics

DOCS = pathlib.Path(__file__).resolve().parent.parent / "docs"
LONGEST_BREAK_S = 600
SECONDS_PER_HOUR = 3600
RECENT_HOURS = 12  # so much work at least stands behind the later of the two rates
SHOWN_AGENTS = 8

TOKENS_PER_PRICE = 1_000_000

# Dollars for a million tokens, from platform.claude.com/docs/en/about-claude/pricing on 2026-12-23. The keys are the paths in a log's "usage".
PRICES = {
    "claude-opus-5-6": {
        ("input_tokens",): 4.0,
        ("output_tokens",): 20.0,
        ("cache_read_input_tokens",): 0.2,
        ("cache_creation", "ephemeral_5m_input_tokens"): 5.0,
        ("cache_creation", "ephemeral_1h_input_tokens"): 8.0,
    },
}
NO_MODEL = "<synthetic>"  # stands in answers that the program wrote itself


def read_times(path):
    """The seconds at which something stands in a log, in order."""
    times = []

    with open(path, encoding="utf-8", errors="replace") as log:
        for line in log:
            try:
                stamp = json.loads(line).get("timestamp")
            except (ValueError, AttributeError):
                continue

            if stamp:
                times.append(datetime.datetime.fromisoformat(stamp.replace("Z", "+00:00")).timestamp())

    return sorted(times)


def get_price(model, usage):
    """What an answer costs, in dollars."""
    if model not in PRICES:
        raise SystemExit(f"no price for {model}")

    dollars = 0.0

    for path, price in PRICES[model].items():
        count = usage

        for key in path:
            count = (count or {}).get(key)

        dollars += (count or 0) * price / TOKENS_PER_PRICE

    return dollars


def add_answers(path, answers):
    """Adds the price of every answer in a log. An answer stands there once for each of its parts, so the dearest of them counts."""
    with open(path, encoding="utf-8", errors="replace") as log:
        for line in log:
            if '"usage"' not in line:
                continue

            try:
                entry = json.loads(line)
            except ValueError:
                continue

            message = entry.get("message")

            if entry.get("type") != "assistant" or not isinstance(message, dict) or message.get("model") == NO_MODEL:
                continue

            key = (message.get("id"), entry.get("requestId"))
            answers[key] = max(answers.get(key, 0.0), get_price(message.get("model"), message.get("usage") or {}))


def get_hours(times, since=0.0):
    """How long somebody worked after a moment, breaks left out."""
    steps = (after - max(before, since) for before, after in zip(times, times[1:]) if after > since)

    return sum(min(step, LONGEST_BREAK_S) for step in steps) / SECONDS_PER_HOUR


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("folder", type=pathlib.Path)
    parser.add_argument("--without", nargs="*", default=[], help="words in the names of agents that worked on something else")
    options = parser.parse_args()

    agents = []
    answers = {}
    session = options.folder.resolve().parent.with_suffix(".jsonl")

    if not session.exists():
        raise SystemExit("the log of the session is not beside the folder")

    add_answers(session, answers)

    for log in options.folder.glob("*.jsonl"):
        about = log.with_suffix(".meta.json")
        name = json.loads(about.read_text(encoding="utf-8")).get("description", "without a name") if about.exists() else None

        if name and any(word.lower() in name.lower() for word in options.without):
            continue

        add_answers(log, answers)
        times = read_times(log)

        if times and name:
            agents.append((name, times))

    if not agents:
        raise SystemExit("no agent's log in that folder")

    history = json.loads((DOCS / "work_orders.json").read_text(encoding="utf-8"))["history"]
    last = history[-1]
    until = datetime.datetime.fromisoformat(last["at"]).timestamp()
    counted = [(name, [time for time in times if time <= until]) for name, times in agents]
    hours = sum(get_hours(times) for _, times in counted)
    point = history[0]

    for point in reversed(history[:-1]):
        since = datetime.datetime.fromisoformat(point["at"]).timestamp()
        recent = sum(get_hours(times, since) for _, times in counted)

        if recent >= RECENT_HOURS:
            break

    by_agent = sorted(((get_hours(times), name) for name, times in agents), reverse=True)
    facts = {
        "at": last["at"],
        "agents": len(agents),
        "hours": round(sum(length for length, _ in by_agent), 1),
        "dollars": round(sum(answers.values())),
        "median": round(statistics.median(length for length, _ in by_agent), 1),
        "bytes_per_hour": round(last["bytes"] / hours),
        "recent": {"since": point["at"], "hours": round(recent, 1), "bytes_per_hour": round((last["bytes"] - point["bytes"]) / recent)},
        "longest": [{"name": name, "hours": round(length, 1)} for length, name in by_agent[:SHOWN_AGENTS]],
    }
    (DOCS / "agent_hours.json").write_text(json.dumps(facts, indent=1, ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")
    print(json.dumps(facts, indent=1))


if __name__ == "__main__":
    main()
