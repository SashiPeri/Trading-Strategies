# Phase 2: Opening Range validation

## Scope

This phase validates only the Opening Range strategy. It does not implement WDVA traversal, TPO/PVA trading rules, ML, or modify any existing Sierra Chart study. Existing OR, cumulative-delta, swing, and developing-value studies are inputs only.

## Required Sierra study inputs

| Input | Contract |
| --- | --- |
| Existing Sierra OR High / Low / Ready | The user's existing 09:30–09:31 ET OR. Ready must be `1` after it completes. |
| ETH 1500V Cumulative Delta | Existing non-rolling, start-of-day-reset CD study. It is timestamp-aligned to the execution chart. |
| 3-Minute Swing High SG1 | Confirmed swing-high price or zero. |
| 3-Minute Swing Low SG2 | Confirmed swing-low price or zero. It must be from the same source chart/study as SG1. |
| PVAH/PVAL/WDVAH/WDVAL | Retained configurable inputs only. They are deliberately not read or used for this validation. |

The built-in Sierra Swing High and Low study stores a value only at a confirmed swing. Its standard visual SG values can include the study's configured arrow offset. Configure the selected SG1/SG2 values to represent the actual pivot price (for example, zero arrow offset), or provide a study/subgraph whose values are actual pivots. The strategy deliberately does not guess or remove an unknown visual offset.

## Cross-chart alignment

Every OR/CD value is retrieved by timestamp through `GetContainingIndexForSCDateTime`, never by using the execution bar's index in the source chart. For the 1500-volume CD chart, this reads the source bar containing the current execution timestamp; its immediately prior source bar provides CD slope. Missing alignment fails closed.

Swing data is processed only through the most recently completed 3-minute source bar: at a given execution timestamp, the containing 3-minute source bar is treated as incomplete and the immediately preceding source bar is the newest eligible one. Replay every source chart with the execution chart in Accurate Trading System Back Test Mode.

## Pullback and attempts

For a long, price must first depart above OR High by `Required Departure Beyond OR`, then a bar's low must return within `Pullback Tolerance` of OR High. Shorts are symmetric around OR Low. Default tolerance is 5 ticks; use 10 ticks as a separate test.

An approach into the pullback zone is counted once until price leaves the zone. `Maximum Pullback Attempts per OR Side` accepts 1, 2, or 3. An approach beyond that limit invalidates that side's OR setup. The strategy submits at most one long and one short trade per trading day; each is the first qualifying pullback on its side.

## CD and structure

Full long requires CD >= configured threshold (default +4000); full short requires CD <= negative threshold. Scalp long requires CD > 0 and not declining from the immediately preceding valid 1500V CD observation; scalp short is symmetric.

The internal structure engine compares each new confirmed SG1/SG2 value to the prior same-type swing and logs HH, LH, HL, LL, or Equal. A new highest confirmed swing high promotes the most recent preceding swing low to the protected HL. A new lowest confirmed swing low promotes the most recent preceding swing high to the protected LH. Minor swings do not replace those protected levels.

The current trend state is bullish after a qualifying new-high/protected-HL event and bearish after a qualifying new-low/protected-LH event. It is used as the 3-minute entry confirmation. A long exits only when a completed 3-minute close is below the protected HL; a short exits only when a completed 3-minute close is above the protected LH.

This makes one necessary operational interpretation explicit: “the swing low/high that led to the highest/lowest confirmed expansion” means the latest opposite swing already confirmed before the new extreme. If your swing-study contract gives different ordering semantics, stop and provide an example swing sequence before changing this definition.

## Risk and diagnostics

Orders are exactly one MES contract. Stop is 20 ticks by default (1R); target is 2R by default. The native Sierra `DailyProfitLoss` gate stops new entries once realized P/L is <= -3R, excluding unrealized P/L. The study refuses to trade if the trade symbol does not begin with `MES`.

Debug is off by default. When enabled it logs OR decisions, departures/pullback attempts, current/previous CD and slope, swing classifications, protected levels, entry/exit reasons, and closed trade P/L expressed in R. CSV export is intentionally not included.

## Remaining ambiguities

1. Exact provider/mapping for OR Ready and the actual-pivot SG1/SG2 values.
2. Whether the first qualifying pullback should be allowed if a prior nonqualifying approach used one attempt; current code counts every approach as requested.
3. Whether the per-side one-trade cap should become a single OR trade cap across both sides.
4. Whether the Sierra daily P/L statistic includes commissions in the configured environment and whether it should aggregate trades outside this study.
5. An external global trade manager is still required to enforce a future maximum of three trades across all strategies.

## Configuration and replay test

Set every chart to US Eastern/New York, configure the OR study for 09:30–09:31 ET, use the stated ETH 1500V CD settings, set the two swing references to SG1 and SG2 on the 3-minute chart, and keep live order routing disabled initially. Test 5 vs 10 tick tolerance, 3000/4000/5000 CD thresholds, 1/2/3 attempts, and Full vs Scalp separately. Test that a minor swing break does not exit while a completed 3-minute close through the protected level does. Compile with Sierra Chart's Build Custom Studies DLL command before replay.
