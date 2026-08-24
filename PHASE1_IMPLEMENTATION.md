# Phase 1 implementation report: Opening Range framework

## Repository assessment

The repository was empty at implementation time: it contained only a newly initialized `.git` directory, no source, build system, Sierra Chart installation, ACSIL header, study instances, or existing backtesting framework. Consequently there was no project-specific interface to preserve or compile against.

`SashiTradingSystems.cpp` is a self-contained ACSIL study intended to be copied into Sierra Chart's `ACS_Source` directory (or compiled with its Remote Build service). It uses Sierra's managed trading functions with attached stop/target orders, which makes it compatible with Sierra Chart Replay Backtesting. It does not use a separate execution bridge: Sierra Chart owns simulated fill processing and its Trade Activity Log owns the authoritative fills/statistics.

## What Phase 1 implements

- A manual-loop, replay-first ACSIL study restricted to one MES position.
- A configurable daily session and 1-to-120 minute opening range (default 15 minutes).
- Configurable 1R stop, 2R default target, OR retest tolerance, cumulative-delta threshold, debug diagnostics, and simulation/live-routing opt-in.
- Market entries with Sierra-managed attached stop and target orders.
- A single-position gate, so no second engine can enter while a position exists.
- Exit on a configured 3-minute structure study changing against an open position.
- Fail-closed external-data validation: unavailable inputs result in a PASS, never a trade.

## Required study contracts (configure in Study Settings)

All references must be studies **overlaid onto the same 1-minute MES execution chart**. This prevents a timestamp/index alignment assumption and avoids look-ahead bias. The provider study must itself be calculated only from data available at each 1-minute bar.

| Input | Required subgraph contract |
| --- | --- |
| Cumulative Delta | Running, non-finalized cumulative delta in the direction of the current session. Positive supports longs; negative supports shorts. |
| OR Imbalance Direction | `+1` bullish, `-1` bearish, `0` no imbalance. The discretionary definition of imbalance was not supplied. |
| OR Context Gate | `1` only when the OR is eligible; `0` otherwise. It must deny an open in the middle of PVA/WDVA and deny three-or-more repeated $10 ranges outside value. |
| 3-Minute Structure | `+1` bullish, `-1` bearish, `0` neutral. Calculate it on a genuine 3-minute source chart and overlay it to the 1-minute chart. |

Sierra's documented `sc.Input[].SetChartStudySubgraphValues` / `GetChartStudySubgraphValues` and `sc.GetStudyArrayFromChartUsingID` interfaces are used to read these arrays. The study calculates at `LOW_PREC_LEVEL` so upstream study arrays have calculated first.

## Explicit Phase 1 assumptions

- “Prefer a pullback/retest” is a configurable requirement, defaulting to required. A long retest is `Low <= OR high + tolerance` and close above OR high; a short retest is the symmetric condition.
- “Favorable cumulative delta” is configured as `delta >= threshold` for long and `delta <= -threshold` for short.
- “Exit sooner if 3-minute structure breaks” is represented by the 3-minute structure contract changing against the current position.
- “Immediately obvious” for a 1-minute OR is not objectively defined. Select an OR duration of `1` only after defining that criterion; the default is 15 minutes.

## Rules that remain too ambiguous to code

1. Objective definition of a clearly defined OR and the “immediately obvious” 1-minute OR selection.
2. Exact order-flow imbalance calculation and its threshold/window.
3. Exact cumulative-delta reset/session, source (bid/ask or up/down tick), and whether it is absolute or rolling.
4. Exact 3-minute and 15-minute structure definitions (swing method, confirmation bar, invalidation rules).
5. Objective PVA/WDVA “middle” tolerance and the source-study subgraph identities.
6. Objective definition of three repeated `$10` ranges outside value (range bounds, time window, and reset condition).
7. Daily loss accounting policy for partial fills, slippage, commissions, discretionary exits, and whether the limit includes unrealized loss. This is intentionally not faked from chart closes in Phase 1.
8. Exit priority if the stop, target, and 3-minute structure change occur within the same replay update.

## Not included before clarification

PVAH/PVAL imbalance, WDVA traversal, weekly/monthly VWAP, standard-deviation scalp mode, 15-minute structure, trade journal/export, per-year/regime analytics, and a complete daily -3R enforcement mechanism belong to the requested later phases or require the objective definitions above.

## Compile and replay verification

Compilation could not be performed in this workspace because no Sierra Chart installation or `sierrachart.h` is present. In Sierra Chart, compile the source, add the study after the four supplier studies, configure the subgraphs, keep **Send Orders to Trade Service = No**, enable Trade Simulation Mode and both Auto Trading options, and run **Trade > Auto Trade System Replay Back Test** in Accurate Trading System Back Test Mode. Inspect `Trade > Trade Activity Log` and enable Debug Diagnostics only for short inspection windows.
