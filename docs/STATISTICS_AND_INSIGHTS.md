# Statistics and Insights

The History tab shows Today, This week, This month, All time and an inclusive Custom date range. The dashboard, chart and exported rows use the same selected local dates. Current periods run through today. All time covers the earliest retained event date through today. All totals describe the records kept on this device.

## What the records support

| Evidence | Display and calculation |
| --- | --- |
| Recorded completed outcome | Count one per completed record in the period. An elapsed countdown or the user's early acknowledgement can record a completion. |
| Recorded skipped or interrupted outcome | Count one per non-completed terminal record in the period. The historical outcome includes Skip, closing the break, Escape, Reset and qualifying expiry during sleep or lock. The format does not distinguish these reasons. |
| Completion rate | Divide completed records by all recorded completed and skipped/interrupted outcomes, multiply by 100 and round to the nearest whole percentage point. With no outcomes, show N/A. |
| Time on completed breaks | Sum the stored elapsed countdown seconds for completed records, then round for display. CSV keeps the recorded duration of each outcome. This measures the countdown, with manual pauses excluded. |
| No records | Show a no-records message. The counts describe retained outcomes, including when the app was closed or recording was disabled. An unreadable history file is shown as unavailable. |

Manual and automatic breaks share the same outcome format. Snoozing, scheduled cancellation, an outstanding reminder, idle pauses, and full-screen deferrals do not contribute to these metrics. Restarting after an interrupted break does not create a new outcome. The file has no work-session durations, reason codes, pause analytics, or deferral timing. Those metrics would require new collection. Actual screen time, time spent looking away and eye health cannot be measured from these records.

## Dates, charts and calendar

An outcome belongs to the local date and time of its recorded UTC timestamp, including when a break crosses midnight. Conversion uses the current Windows time zone and its historical daylight-saving rules. Changing the time zone can move a historical outcome to another local day. Both instances of a repeated fall-back hour share one chart bucket, and their UTC timestamps remain distinct. Spring-forward hours may have no records. A date range is evaluated by local civil dates with both endpoints included.

The chart starts at zero and counts outcomes by hour for Today, by day for week and month, and by month or year for longer time spans. Very long ranges group consecutive years so all retained outcomes in the selected range contribute to the chart. Monday starts the week. Future calendar dates are unavailable for selection. Calendar counts and daily details use the same recorded outcomes as the dashboard.

## Storage and export

The existing history.dat format is unchanged. Each line contains UTC Unix seconds, a completed flag (0 or 1) and elapsed countdown seconds. The existing reader retains up to 10,000 rows and accepts finite durations in its established range. A file that cannot be read or validated remains in place and history recording pauses until the file is recovered and the app reopened, or you confirm Clear history. Statistics reads the in-memory history and never migrates the file. If a write fails during a session, the dashboard identifies the unsaved activity until the next successful write. Clear history updates the current dashboard and calendar after the replacement succeeds.

Export CSV saves raw events for the selected period via the Windows save dialog. Choose All time for all retained events through today's local date. The CSV uses UTF-8 with a BOM, ISO-formatted UTC and local timestamps, fixed outcome labels and elapsed seconds with a decimal point. Each qualifying entry produces one row. Identical stored entries can represent separate genuine outcomes. A date range without outcomes produces column headers only. Windows prompts before replacing an existing destination. History and exports are local files.
