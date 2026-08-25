# Trading-Strategies — Agent Context

Single-file ACSIL (Sierra Chart Advanced Custom Study Interface) development for
the user's Sierra-based strategies. One study, research-stage, no live order execution.

## Repository layout

- `SashiTradingSystems.cpp` — the V2 Research study (namespace `SashiV2`).
  DLL name: `Sashi Trading Systems V2 Research`,
  exported entry point: `scsf_SashiV2Research`.
- `PHASE1_IMPLEMENTATION.md` — original OR (Opening Range) framework report.
- `PHASE2_IMPLEMENTATION.md` — OR validation report.
- `AGENTS.md` — this file.

## Build / verify constraints (important)

- There is **no build mechanism in this repo** and **no `sierrachart.h`**.
  Compilation happens only on the user's Sierra Chart installation
  (`Analysis → Build Custom Studies DLL`).
- For offline syntax checks here, agents generate a minimal `sierrachart.h`
  stub, run `g++ -fsyntax-only -I <stubdir> SashiTradingSystems.cpp`,
  and **delete the stub afterward** — it is never committed.

## Study architecture (SashiV2 namespace)

Per-bar pipeline inside `EvaluateBar`:

1. `ResetDailyState` — once per new trading day; clears OR, structure, and the
   WDVA lock persistent state.
2. `LoadSnapshot` — look-ahead-safe reads of CD, OR, PVA (prior-day TPO value
   area), and the live WDVA source.
3. `RunWdvaLockEngine` — copies WDVAH/WDVAL into persistent floats once per day
   (first bar at/after 09:25, currently hard-coded) and sets `PK_WDVA_LOCKED`.
4. Area detection — `IsNear(price, level, toleranceTicks, TickSize)` band,
   gated on lock for WDVA; PVA on snapshot validity.
5. 3-minute structure break — against the *previously confirmed*
   `PFK_LAST_SWING_HIGH/LOW`, deliberately evaluated before
   `RunMarketStructureEngine` updates them.
6. `pva*/wdva* StructureBreak` = area proximity AND break (research signals,
   log-only).
7. `RunMarketStructureEngine` → `RunMarketStateEngine` (UNRESOLVED placeholder)
   → `RunOpenRangeEngine` (OR candidates, log-only).

## Persistent key conventions — follow them

- `PK_*` (enum `PersistentKey`) → `GetPersistentInt` flags/indices/trading day.
- `PFK_*` (enum `FloatPersistentKey`) → `GetPersistentFloat` levels:
  swings, protected HL/LH, AND the locked WDVA (`PFK_LOCKED_WDVAH/L`).
- Never put float levels in the int enum — a prior bug moved those accidentally.

## Input indices (InputIndex enum)

0 Enabled · 1 StopTicks · 2 TargetR · 3 DailyLossR · 4 CDRef · 5 CDThreshold ·
6 CDMode · 7 ORHighRef · 8 ORLowRef · 9 PullbackTol · 10 DepartureTol ·
11 MaxAttempts · 12 SwingHighRef · 13 SwingLowRef · 14 PVAHRef · 15 PVALRef ·
16 WDVAHRef · 17 WDVALRef · 18 PVA_AREA_TOLERANCE · 19 WDVA_AREA_TOLERANCE ·
20 Debug.

Changing enum order shifts stored Settings on the user's chart — flag it when
it changes.

## Key conventions

- `SCStudyInterfaceRef` is a **reference** — use `sc.`, never `sc->`.
- Trading is restricted to symbols beginning with `MES`.
- No orders: `MaximumPositionAllowed = 0`, entries are log-only
  research candidates.
- PVA/WDVA areas are **tolerance bands**; never hard-code tick counts —
  read the inputs. Default 12 ticks (≈$3 on MES).
- Structure: builtin Swing High/Low (SG1/SG2) confirmed pivots on a 3-minute
  source chart; protected HL/LH promotion logic is ported from V1.

## Known open items (not bugs)

- `RunMarketStateEngine` — still the UNRESOLVED placeholder; gates nothing.
- `PK_LONG_SETUP_LOCKED` / `PK_SHORT_SETUP_LOCKED` persist the qualified
  setup after a 3-minute structure break near a PVA/WDVA area; reset daily,
  never flip intraday. Same-bar long+short qualification logs a CONFLICT and
  locks neither. OR engine gates on these via `setupGateLong/Short`.
- Acceptance Engine (`RunAcceptanceEngine`) implemented: BALANCED/IMBALANCED
  persistent state, fresh-shift markers (diamonds), rhythm/duration tracking,
  configurable 60%/60%/2.0 thresholds, price/time/pullback acceptance,
  HUNTING state, conflict diagnostics, 8 research subgraphs. MDVA/QDVA/YDVA
  inputs exist as placeholders (unwired). Real sierrachart.h required for
  subgraphs; stub-compile only verifies syntax.
- 09:25 WDVA lock time is hard-coded — candidate for an input.

## Edit etiquette for this repo

- Keep changes minimal and preserve the modular `EvaluateBar` pipeline.
- Do not "fix" the UNRESOLVED MarketState / OR gate markers unless the user
  explicitly asks.
- The study must never silently place live orders; research→live promotion is
  a deliberate, explicitly-requested change.
