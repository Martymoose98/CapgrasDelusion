"""agent_hours.py - how long the AI's agents have worked on this, and how much they get done in an hour.

    python agent_hours.py <folder with the agents' logs>

Most of the code is written by agents of Claude Code. Each leaves a log, a .jsonl file with a time in every line, and beside it a
.meta.json with its name. An agent's hours are the time between its lines, without breaks of more than ten minutes. What was done in
them is taken from the curve in docs/work_orders.json: all of it over all hours, and what came last over the hours in which it did.
Work that was done without an agent is in the first number too, so that one flatters.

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


def get_hours(times, since=0.0):
    """How long somebody worked after a moment, breaks left out."""
    steps = (after - max(before, since) for before, after in zip(times, times[1:]) if after > since)

    return sum(min(step, LONGEST_BREAK_S) for step in steps) / SECONDS_PER_HOUR


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("folder", type=pathlib.Path)
    options = parser.parse_args()

    agents = []

    for log in options.folder.glob("*.jsonl"):
        times = read_times(log)
        about = log.with_suffix(".meta.json")

        if times and about.exists():
            agents.append((json.loads(about.read_text(encoding="utf-8")).get("description", "without a name"), times))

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
        "median": round(statistics.median(length for length, _ in by_agent), 1),
        "bytes_per_hour": round(last["bytes"] / hours),
        "recent": {"since": point["at"], "hours": round(recent, 1), "bytes_per_hour": round((last["bytes"] - point["bytes"]) / recent)},
        "longest": [{"name": name, "hours": round(length, 1)} for length, name in by_agent[:SHOWN_AGENTS]],
    }
    (DOCS / "agent_hours.json").write_text(json.dumps(facts, indent=1, ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")
    print(json.dumps(facts, indent=1))


if __name__ == "__main__":
    main()
