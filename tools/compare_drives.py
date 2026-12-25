#!/usr/bin/env python3
"""Compares drives from AutoDriveDrives.csv: the player's with Speed 4's, and the game's own Speeds 1 to 3 with this plugin's.

usage: compare_drives.py AutoDriveDrives.csv [more.csv ...]

Lists the drives, then says for the player (you), the plugin (speed1 to speed4) and the game's own auto-drive (game1 to game3) how fast
bends are taken, how hard the car is braked and sped up and how vehicles ahead are passed. Where two of them drove the same road the
same way, it compares their speeds place by place. For Speeds 1 to 3 it says how fast each goes by the road's speed limit when nothing
is in the way, and for Speed 4 what kept the speed down that it was asked for, and for how much of the time. It also reads the files of older
versions.
"""
import math
import sys
from collections import defaultdict

SAME_PLACE = 12.0  # m
SAME_WAY = math.radians(40)
SHORTEST = 200.0  # m, for a drive to count
BENDS = ((0, 25), (25, 50), (50, 100), (100, 200), (200, 400))  # m of radius
TEXTS = ("who", "state", "cars", "why")  # the other columns are numbers, or empty
ON_THE_ROAD = ("drive", "pass", "drift", "nitrous")  # up to 3.1 Speed 4 had more to say than "drive"


def read(paths):
    drives = []
    for path in paths:
        names = None
        with open(path, encoding="ascii", errors="replace") as f:
            for text in f:
                text = text.rstrip("\r\n")
                if text.startswith("#drive"):
                    drives.append({"about": text[7:], "rows": []})
                elif text.startswith("time,"):
                    names = text.split(",")
                elif text and not text.startswith("#") and names and drives:
                    cells = text.split(",")
                    if len(cells) != len(names):
                        continue  # cut off when the game was closed
                    row = dict(zip(names, cells))
                    try:
                        for key in names:
                            if key not in TEXTS:
                                row[key] = float(row[key] or "nan")
                        row["cars"] = [tuple(map(float, c.split("/"))) for c in row["cars"].split(";") if c]
                    except ValueError:
                        continue
                    drives[-1]["rows"].append(row)
    return drives


def percentile(values, p):
    values = sorted(values)
    return values[min(len(values) - 1, int(p / 100 * len(values)))] if values else float("nan")


def add_pulls(rows):
    """Works out m/s2 along and across from half a second around each row."""
    for i, row in enumerate(rows):
        row["along"] = row["across"] = None
        a, b = rows[max(0, i - 3)], rows[min(len(rows) - 1, i + 3)]
        dt = b["time"] - a["time"]
        if not 0.3 < dt < 1.5 or row["state"] not in ON_THE_ROAD or a["who"] != b["who"]:
            continue
        row["along"] = (b["kmh"] - a["kmh"]) / 3.6 / dt
        moved = math.hypot(b["x"] - a["x"], b["y"] - a["y"])
        if moved > 60 * 3 or row["kmh"] < 15:
            continue
        way = [r["heading"] - r["slip"] for r in (a, b)]
        row["across"] = abs(math.remainder(way[1] - way[0], 2 * math.pi)) / dt * row["kmh"] / 3.6


def style(rows):
    out = {}
    along = [r["along"] for r in rows if r["along"] is not None and abs(r["along"]) < 25]  # more is a crash
    across = [r["across"] for r in rows if r["across"] is not None and r["across"] < 25]
    out["top speed, km/h"] = max(r["kmh"] for r in rows)
    out["average speed, km/h"] = sum(r["kmh"] for r in rows) / len(rows)
    out["speeding up hard, m/s2"] = percentile([a for a in along if a > 0.5], 90)
    out["usual braking, m/s2"] = percentile([-a for a in along if a < -1.5], 50)
    out["hardest braking, m/s2"] = percentile([-a for a in along if a < -1.5], 95)
    out["cornering, m/s2"] = percentile(across, 97)
    out["brakes begun a minute"] = 0
    minutes = len(rows) / 600
    braking = [r["along"] is not None and r["along"] < -3 for r in rows]
    out["brakes begun a minute"] = sum(b and not a for a, b in zip(braking, braking[1:])) / max(minutes, 0.1)
    for low, high in BENDS:
        speeds = [r["kmh"] for r in rows if low < abs(r["bend_radius"]) <= high and r["state"] in ON_THE_ROAD]
        if len(speeds) >= 10:
            out["km/h in bends of %d-%d m" % (low, high)] = percentile(speeds, 50)
    out["sliding, % of the time"] = 100 * sum(abs(r["slip"]) > 0.15 and r["kmh"] > 25 for r in rows) / len(rows)
    out["handbrake, % of the time"] = 100 * sum(r["handbrake"] for r in rows) / len(rows)
    out["nitrous, % of the time"] = 100 * sum(r["nitrous"] for r in rows) / len(rows)
    beside = [abs(c[1]) for r in rows for c in r["cars"] if -7 < c[0] < 2 and r["kmh"] - c[2] > 15 and abs(c[1]) < 6]
    out["m beside a car it passes"] = percentile(beside, 25)
    follow = []
    for r in rows:
        ahead = [c for c in r["cars"] if 1 < c[0] < 150 and abs(c[1]) < 1.8 and c[2] > -5 and r["kmh"] - c[2] > 10]
        if ahead:
            c = min(ahead)
            follow.append(c[0] / ((r["kmh"] - c[2]) / 3.6))
    out["s from a slower car ahead at the closest"] = percentile(follow, 5)
    free = [r["gas"] for r in rows if r.get("clear") and r["asked_kmh"] > r["kmh"] + 30 and abs(r["steer"]) < 0.15 and r["state"] == "drive"]
    if len(free) >= 50:
        out["gas on a clear road, %"] = 100 * sum(free) / len(free)
    return out


def settled(rows):
    """Speeds by road limit (0 where there is none) while nothing changed: neither the limit nor the speed, and no bend or car in the way."""
    speeds = defaultdict(list)
    changed = held = -1e9
    for i, r in enumerate(rows):
        last = rows[i - 1] if i else None
        limit = r.get("limit_kmh", float("nan"))
        if last is None or not 0 < r["time"] - last["time"] < 0.5 or limit != last.get("limit_kmh") or r["state"] != "drive":
            changed = r["time"]
        ahead = any(0 < gap < max(20, 3 * r["kmh"] / 3.6) and abs(side) < 2 for gap, side, _ in r["cars"])
        if ahead or r["kmh"] < 11 or (r["across"] or 0) > 1:
            held = r["time"]
        if limit != limit or r["time"] - changed < 4 or r["time"] - held < 2.5 or i < 20:
            continue
        window = [w["kmh"] for w in rows[i - 20:i + 1]]
        if max(window) - min(window) < 3.6:
            speeds[limit].append(r["kmh"])
    return speeds


def by_limit(groups):
    """The game's own Speeds 1 to 3 beside this plugin's, for each speed limit."""
    for speed in "123":
        game, ours = settled(groups.get("game" + speed, [])), settled(groups.get("speed" + speed, []))
        limits = sorted(limit for limit in set(game) | set(ours) if max(len(game[limit]), len(ours[limit])) >= 20)
        if limits:
            print("\nSpeed %s when nothing is in the way, km/h (seconds seen)" % speed)
            print("  %-16s%16s%16s%14s" % ("the road's limit", "the game's own", "this plugin's", "difference"))
        for limit in limits:
            usual = [percentile(s[limit], 50) if len(s[limit]) >= 20 else None for s in (game, ours)]
            cells = ["-" if u is None else "%.1f (%.0f)" % (u, len(s[limit]) / 10) for u, s in zip(usual, (game, ours))]
            print("  %-16s%16s%16s%14s" % ("%.0f" % limit if limit > 0 else "none", *cells, "" if None in usual else "%+.1f" % (usual[1] - usual[0])))
        gas = [[r["gas"] for r in groups.get(who + speed, []) if r["along"] and r["along"] > 0.4 and 11 < r["kmh"] < 47 and r["gas"] > 0.05
                and r["brake"] < 0.02 and abs(r["steer"]) < 0.2] for who in ("game", "speed")]
        if all(len(g) >= 10 for g in gas):
            print("  gas when speeding up in town: the game's own %.0f%%, this plugin's %.0f%%" % tuple(100 * percentile(g, 50) for g in gas))


def held_back(rows):
    """What kept the speed down that Speed 4 was asked for, how much of the time, and how fast it was then."""
    speeds = defaultdict(list)
    for r in rows:
        if r.get("why") is not None and r["state"] in ON_THE_ROAD:
            speeds[r["why"] or "nothing: all the car has"].append(r["kmh"])
    total = sum(map(len, speeds.values()))
    for why, them in sorted(speeds.items(), key=lambda x: -len(x[1])):
        print("  %-32s%5.1f%% of the time, at %.0f km/h on average" % (why, 100 * len(them) / total, sum(them) / len(them)))


def same_road(mine, theirs):
    """Pairs of looks, one of each, where both passed the same place the same way."""
    grid = defaultdict(list)
    for r in mine:
        grid[int(r["x"] // SAME_PLACE), int(r["y"] // SAME_PLACE)].append(r)
    pairs, last = [], None
    for r in theirs:
        if last and math.hypot(r["x"] - last["x"], r["y"] - last["y"]) < 10:
            continue  # one a 10 m, so that slow stretches don't count for more
        last = r
        cx, cy = int(r["x"] // SAME_PLACE), int(r["y"] // SAME_PLACE)
        best = None
        for gx in (cx - 1, cx, cx + 1):
            for gy in (cy - 1, cy, cy + 1):
                for m in grid.get((gx, gy), ()):
                    if abs(math.remainder(m["heading"] - r["heading"], 2 * math.pi)) > SAME_WAY or abs(m["z"] - r["z"]) > 5:
                        continue
                    d = math.hypot(m["x"] - r["x"], m["y"] - r["y"])
                    if d <= SAME_PLACE and (best is None or d < best[0]):
                        best = (d, m)
        if best:
            pairs.append((best[1], r))
    return pairs


def place_by_place(groups, a, b):
    """The speeds of two drivers where both drove the same road."""
    pairs = same_road(groups[a], groups[b])
    print("\n%s and %s on the same road: %.1f km" % (a, b, len(pairs) / 100))
    if len(pairs) < 20:
        return
    gaps = [r["kmh"] - m["kmh"] for m, r in pairs]
    print("  %s is %+.0f km/h from %s on average; within 15 km/h for %.0f%% of it" % (b, sum(gaps) / len(gaps), a, 100 * sum(abs(g) < 15 for g in gaps) / len(gaps)))
    print("  the largest differences (speeds are averages of 100 m):")
    chunks = [pairs[i:i + 10] for i in range(0, len(pairs) - 9, 10)]
    chunks.sort(key=lambda c: -abs(sum(r["kmh"] - m["kmh"] for m, r in c)))
    for c in chunks[:12]:
        m, r = c[5]
        print("    at %.0f, %.0f: %s %.0f, %s %.0f km/h; bend %.0f m, bends allow %.0f, asked for %.0f, %d cars near" % (
            r["x"], r["y"], a, sum(p[0]["kmh"] for p in c) / len(c), b, sum(p[1]["kmh"] for p in c) / len(c), r["bend_radius"], r["bends_allow"],
            r["asked_kmh"], len(r["cars"])))


def main(paths):
    drives = read(paths)
    groups = defaultdict(list)
    for number, drive in enumerate(drives, 1):
        rows = drive["rows"]
        metres = sum(math.hypot(b["x"] - a["x"], b["y"] - a["y"]) for a, b in zip(rows, rows[1:]))
        print("drive %d: %s, %.1f km, %d looks" % (number, drive["about"], metres / 1000, len(rows)))
        if metres < SHORTEST:
            continue
        add_pulls(rows)
        for r in rows:
            groups["you" if r["who"] == "you0" else r["who"]].append(r)
    if not groups:
        return print("nothing long enough to compare")
    names = sorted(groups, key=lambda n: (n != "you", n))
    styles = {n: style(groups[n]) for n in names}
    keys = list(dict.fromkeys(k for n in names for k in styles[n]))
    print("\n%-42s" % "" + "".join("%10s" % n for n in names))
    for k in keys:
        print("%-42s" % k + "".join("%10s" % ("%.1f" % styles[n][k] if k in styles[n] and styles[n][k] == styles[n][k] else "-") for n in names))
    if any(r.get("why") is not None for r in groups.get("speed4", ())):
        print("\nwhat kept down the speed that speed4 was asked for:")
        held_back(groups["speed4"])
    by_limit(groups)
    if "you" in groups and "speed4" in groups:
        place_by_place(groups, "you", "speed4")
    for speed in "123":
        if "game" + speed in groups and "speed" + speed in groups:
            place_by_place(groups, "game" + speed, "speed" + speed)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    main(sys.argv[1:])
