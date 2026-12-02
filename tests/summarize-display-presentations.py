"""Judge the displayed-present gates for bounded, PID-scoped wheel runs."""
import collections
import csv
import json
import math
import sys
from pathlib import Path

directory = Path(sys.argv[1])
windows = json.loads((directory / "timing-windows.json").read_text(encoding="utf-8-sig"))
chromium_only = "--chromium-only" in sys.argv[2:]
rows = ()
if not chromium_only:
    with (directory / "presents.csv").open(newline="", encoding="utf-8-sig") as trace:
        rows = tuple(csv.DictReader(trace))

def number(row, key):
    text = row.get(key, "")
    return float(text) if text and text != "NA" else 0

def content_diagnostic(path, start, stop, frequency, period, displayed):
    if not path.exists():
        return None
    with path.open(newline="", encoding="utf-8-sig") as capture:
        frames = sorted((int(row["qpc100ns"]) * frequency / 10_000_000, row["hash"])
                        for row in csv.DictReader(capture))
    changes = []
    previous_hash = None
    captured = 0
    for time, content_hash in frames:
        if start <= time < stop:
            captured += 1
            if previous_hash is not None and content_hash != previous_hash:
                changes.append(time)
        previous_hash = content_hash
    # Compare on the common QPC clock. One image may match at most one present.
    # This does not identify the scanout pixels of an individual swapchain present.
    tolerance = frequency * period / 2000
    present_times = sorted(time for time, _, _ in displayed)
    index = 0
    matched = 0
    for change in changes:
        while index < len(present_times) and present_times[index] < change - tolerance:
            index += 1
        if index < len(present_times) and present_times[index] <= change + tolerance:
            matched += 1
            index += 1
    span = (stop - start) / frequency
    intervals = sorted((b - a) * 1000 / frequency for a, b in zip(changes, changes[1:]))
    return {
        "CapturedWindowFrames": captured,
        "ChangedWindowFrames": len(changes),
        "ChangedWindowFramesPerSecond": round(len(changes) / span, 4),
        "P99ChangedWindowIntervalMs": round(intervals[math.ceil(.99 * len(intervals)) - 1], 4) if intervals else None,
        "ChangedWindowFramesNearADisplayedPresent": matched,
        "MatchToleranceMs": round(period / 2, 4),
    }

def scroll_feedback(path, renderer_pids):
    if not path.exists() or path.stat().st_size >= 64 * 1024 * 1024:
        return None
    events = []
    with path.open(encoding="utf-8") as capture:
        for line in capture:
            events.extend(event for event in json.loads(line)["value"]
                          if event.get("pid") in renderer_pids and
                          (event["name"], event.get("ph")) in {
                              ("ScrollJankV4", "b"), ("Presentation", "n")})
    active = {}
    feedback = []
    for event in sorted(events, key=lambda item: item["ts"]):
        key = event["pid"], event["tid"], event.get("id2", {}).get("local")
        if key[-1] is None:
            continue
        if event["name"] == "ScrollJankV4":
            active[key] = event["args"]["scroll_jank_v4"]
        else:
            frame = active.pop(key, {})
            updates = frame.get("updates", {})
            delta = updates.get("real", {}).get("total_raw_delta_pixels", 0)
            if frame.get("damage_type") == "DAMAGING" and delta:
                feedback.append((event["ts"], event["pid"], delta))
    return feedback

def matched_scroll_feedback(path, renderer_pids, start, stop, frequency, period, displayed):
    feedback = scroll_feedback(path, renderer_pids)
    if feedback is None:
        return None
    times = [(stamp * frequency / 1_000_000, pid, delta) for stamp, pid, delta in feedback]
    active = [(time, pid, delta) for time, pid, delta in times if start <= time < stop]
    present_times = sorted(time for time, _, _ in displayed)
    half_refresh = frequency * period / 2000
    index = 0
    matches = []
    seen = set()
    for stamp, pid, delta in active:
        if stamp in seen:
            continue
        seen.add(stamp)
        while index < len(present_times) and present_times[index] < stamp - half_refresh:
            index += 1
        if index < len(present_times) and present_times[index] <= stamp + half_refresh:
            matches.append((stamp, present_times[index], pid, delta))
            index += 1
    with path.with_suffix(".matched.csv").open("w", newline="", encoding="utf-8") as destination:
        writer = csv.writer(destination)
        writer.writerow(("ChromiumPresentationQpc", "PresentMonDisplayQpc", "RendererPid", "ScrollDelta"))
        writer.writerows(matches)
    intervals = sorted((right[1] - left[1]) * 1000 / frequency for left, right in zip(matches, matches[1:]))
    fps = len(matches) * frequency / (stop - start)
    p99 = intervals[math.ceil(.99 * len(intervals)) - 1] if intervals else None
    stalls = sum(value > 2 * period + .5 for value in intervals)
    return {
        "DamagingScrollFeedbackFrames": len(seen),
        "MatchedDisplayedScrollFrames": len(matches),
        "MatchedDisplayedScrollFramesPerSecond": round(fps, 4),
        "MatchedDisplayP99Ms": round(p99, 4) if p99 is not None else None,
        "MatchedDisplayWorstMs": round(intervals[-1], 4) if intervals else None,
        "MatchedDisplayLongStalls": stalls,
        "MaxTimestampDifferenceMs": round(max(abs(row[0] - row[1]) for row in matches) * 1000 / frequency, 4) if matches else None,
        "MatchedRefreshPercent": round(100 * fps * period / 1000, 4),
        "RendererPids": sorted({pid for _, _, pid, _ in matches}),
        "MatchedScrollTimingPass": (len({pid for _, _, pid, _ in matches}) == 1 and
                                    fps >= .99 * 1000 / period and p99 is not None and
                                    p99 <= 1.1 * period and stalls <= 1),
    }

process_list = directory / "webview2-processes.csv"
renderer_pids = set()
if process_list.exists():
    with process_list.open(newline="", encoding="utf-8-sig") as processes:
        renderer_pids = {int(row["pid"]) for row in csv.DictReader(processes) if row["kind"] == "1"}

def chromium_diagnostics():
    findings = []
    for workload in windows:
        source = directory / f"{workload['Surface']}-{workload['Run']}-chromium.jsonl"
        reported = scroll_feedback(source, set(workload.get("RendererPids", renderer_pids)))
        frequency = workload["QpcHz"]
        start = workload["BeginQpc"] * 1_000_000 / frequency
        stop = workload["EndQpc"] * 1_000_000 / frequency
        if reported is not None:
            timestamps = sorted({stamp for stamp, _, _ in reported if start <= stamp < stop})
            intervals = sorted((second-first)/1000 for first, second in zip(timestamps, timestamps[1:]))
        else:
            timestamps, intervals = [], []
        findings.append({
            "Surface": workload["Surface"], "Run": workload["Run"],
            "RefreshHz": workload["RefreshHz"], "DamageFeedbackFrames": len(timestamps),
            "FeedbackFramesPerSecond": round(1_000_000 * len(timestamps) / (stop-start), 4),
            "P99FeedbackIntervalMs": round(intervals[math.ceil(.99 * len(intervals)) - 1], 4) if intervals else None,
            "WorstFeedbackIntervalMs": round(intervals[-1], 4) if intervals else None,
            "ScrollRange": workload["Range"], "MinOffset": workload["Min"], "MaxOffset": workload["Max"],
            "WindowsDisplayCorrelated": False,
        })
    (directory / "chromium-results.json").write_text(json.dumps(findings, indent=2)+"\n", encoding="utf-8")
    print(f"Chromium scroll feedback recorded on {sum(row['DamageFeedbackFrames'] > 0 for row in findings)} of {len(findings)} tested surfaces.")

if chromium_only:
    chromium_diagnostics()
    raise SystemExit(0)

results = []
for workload in windows:
    frequency = workload["QpcHz"]
    start, stop = workload["BeginQpc"], workload["EndQpc"]
    seconds = (stop-start)/frequency
    hz = workload["RefreshHz"]
    period = 1000/hz
    groups = collections.defaultdict(list)
    for row in rows:
        if int(row["ProcessID"]) != workload["GpuPid"]:
            continue
        delay = number(row, "msUntilDisplayed")
        time = int(row["QPCTime"]) + delay*frequency/1000
        if start <= time < stop:
            groups[row["SwapChainAddress"]].append((time, delay, row))
    displays = {
        address: [(t, number(row, "msBetweenDisplayChange"), row)
                  for t, delay, row in all_rows if delay > 0 and row["Dropped"] == "0"]
        for address, all_rows in groups.items()
    }
    ordered = sorted(displays, key=lambda address: len(displays[address]), reverse=True)
    chain = ordered[0] if ordered else None
    attributable = bool(chain and displays[chain] and
                        not any(len(displays[other]) > .05*len(displays[chain]) for other in ordered[1:]))
    selected = displays.get(chain, [])
    intervals = sorted(ms for t, ms, _ in selected if ms>0 and t-ms*frequency/1000 >= start)
    def percentile(q):
        return round(intervals[math.ceil(q*len(intervals))-1], 4) if intervals else None
    rate = len(selected)/seconds
    p99 = percentile(.99)
    stalls = sum(ms > 2*period+.5 for ms in intervals)
    valid_motion = workload["ScrollEvents"] > seconds*20 and workload["Min"] > 0 and workload["Max"] < workload["Range"]
    scroll_feedback_result = matched_scroll_feedback(
        directory / f"{workload['Surface']}-{workload['Run']}-chromium.jsonl",
        set(workload.get("RendererPids", renderer_pids)), start, stop, frequency, period, selected,
    )
    results.append({
        **workload, "SwapChain": chain, "AttributionUnambiguous": attributable,
        "PresentedPerSecond": round(rate, 4), "P50Ms": percentile(.5), "P95Ms": percentile(.95),
        "P99Ms": p99, "WorstActiveMs": percentile(1),
        "MissedOpportunityLowerBoundPercent": round(max(0, 100*(1-rate/hz)), 4),
        "DroppedPresents": sum(row["Dropped"] == "1" for _, _, row in groups.get(chain, [])),
        "LongActiveStalls": stalls,
        "TearingAllowedPresents": sum(row["AllowsTearing"] == "1" for _, _, row in groups.get(chain, [])),
        "FirstDisplayAfterStartMs": round((min(t for t, _, _ in selected)-start)*1000/frequency, 4) if selected else None,
        "PresentTimingPass": bool(valid_motion and attributable and rate >= .99*hz and
                                  p99 is not None and p99 <= 1.1*period and stalls <= 1),
        "WindowContentDiagnostic": content_diagnostic(
            directory / f"{workload['Surface']}-{workload['Run']}-content.csv",
            start, stop, frequency, period, selected
        ),
        "ScrollFeedbackMatch": scroll_feedback_result,
        "DistinctContentVerified": bool(attributable and valid_motion and scroll_feedback_result and
                                        scroll_feedback_result["MatchedScrollTimingPass"]),
    })
(directory / "presentation-results.json").write_text(json.dumps(results, indent=2)+"\n", encoding="utf-8")
print(f"{sum(r['PresentTimingPass'] for r in results)}/{len(results)} presented-frame checks passed.")
if any(r["ScrollFeedbackMatch"] is not None for r in results):
    print(f"{sum(r['DistinctContentVerified'] for r in results)}/{len(results)} matched displayed-scroll checks passed.")
feedback_expected = any(directory.glob("*-chromium.jsonl"))
passed = results and all(
    row["PresentTimingPass"] and (not feedback_expected or row["DistinctContentVerified"])
    for row in results
)
raise SystemExit(0 if passed else 1)
