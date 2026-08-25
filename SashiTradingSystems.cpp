// SashiTradingSystemsV2Research.cpp
// V2 Research Study — modular architecture, no live order execution.
// Uses V1 (SashiTradingSystems.cpp) implementation patterns as source of truth.
// Ollama SPEC used as architecture intent only.

#include "sierrachart.h"
#include <cmath>
#include <cfloat>
#include <cstring>

SCDLLName("Sashi Trading Systems V2 Research")

// =============================================================================
// NAMESPACE: SashiV2
// All V2 identifiers placed in their own namespace to avoid collision with
// the V1 study (namespace Sashi in SashiTradingSystems.cpp).
// =============================================================================
namespace SashiV2
{

// =============================================================================
// INPUT INDEX ENUMERATION
// =============================================================================
enum InputIndex
{
    IN_ENABLED,                     // 0
    IN_STOP_TICKS,                  // 1  (reference only — no orders)
    IN_TARGET_R,                    // 2  (reference only — no orders)
    IN_DAILY_LOSS_R,                // 3  (reference only — no orders)
    IN_CD_REFERENCE,                // 4
    IN_CD_FULL_THRESHOLD,           // 5
    IN_CD_MODE,                     // 6
    IN_OR_HIGH_REFERENCE,           // 7
    IN_OR_LOW_REFERENCE,            // 8
    IN_PULLBACK_TOLERANCE_TICKS,    // 9
    IN_DEPARTURE_TOLERANCE_TICKS,   // 10
    IN_MAXIMUM_ATTEMPTS,            // 11
    IN_SWING_HIGH_REFERENCE,        // 12
    IN_SWING_LOW_REFERENCE,         // 13
    IN_PVAH_REFERENCE,              // 14
    IN_PVAL_REFERENCE,              // 15
    IN_WDVAH_REFERENCE,             // 16
    IN_WDVAL_REFERENCE,             // 17
    IN_PVA_AREA_TOLERANCE_TICKS,    // 18
    IN_WDVA_AREA_TOLERANCE_TICKS,   // 19
    IN_DEBUG,                       // 20
    IN_MDVAH_REFERENCE,             // 21 placeholder
    IN_MDVAL_REFERENCE,             // 22 placeholder
    IN_QDVAH_REFERENCE,             // 23 placeholder
    IN_QDVAL_REFERENCE,             // 24 placeholder
    IN_YDVAH_REFERENCE,             // 25 placeholder
    IN_YDVAL_REFERENCE,             // 26 placeholder
    IN_IMBALANCE_RHYTHM_THRESHOLD,  // 27 price acceptance threshold (%)
    IN_IMBALANCE_PULLBACK_THRESHOLD,// 28 pullback acceptance threshold (%)
    IN_IMBALANCE_TIME_MULTIPLIER    // 29 time acceptance multiplier
};

// =============================================================================
// PERSISTENT KEY ENUMERATIONS
// Each study instance has its own persistent store so V1/V2 keys cannot
// collide at runtime, but using distinct values is safer practice.
// =============================================================================
enum PersistentKey
{
    PK_TRADING_DAY = 1,
    PK_LONG_DEPARTED,
    PK_SHORT_DEPARTED,
    PK_LONG_APPROACH_ACTIVE,
    PK_SHORT_APPROACH_ACTIVE,
    PK_LONG_ATTEMPTS,
    PK_SHORT_ATTEMPTS,
    PK_LONG_INVALID,
    PK_SHORT_INVALID,
    PK_LONG_CANDIDATE_LOGGED,
    PK_SHORT_CANDIDATE_LOGGED,
    PK_LAST_STRUCTURE_INDEX,
    PK_LAST_SWING_HIGH_CLASS,
    PK_LAST_SWING_LOW_CLASS,
    PK_TREND_DIRECTION,
    PK_OR_READY_LOGGED,
    PK_WDVA_SIGNAL_LOGGED,
    PK_WDVA_LOCKED,
    PK_LONG_SETUP_LOCKED,
    PK_SHORT_SETUP_LOCKED,
    PK_SETUP_CONFLICT_LOGGED,
    // Acceptance Engine state
    PK_ACCEPT_MARKET_STATE,
    PK_ACCEPT_HUNT_STATE,
    PK_ACCEPT_SHIFT_INDEX,
    PK_ACCEPT_SWING_START_INDEX,
    PK_ACCEPT_CONFLICT_LOGGED,
    PK_ACCEPT_AREA_CODE
};

// Deterministic drawing LineNumber bases (Shift Audit layer).
// Shift bar index + base keeps every marker unique and recalculation-safe.
#define ACCEPT_DRAWING_BASE_SHIFT_IMBAL  100000
#define ACCEPT_DRAWING_BASE_SHIFT_BAL    200000
#define ACCEPT_DRAWING_BASE_STATUS       300000

// =============================================================================
// SUBGRAPH INDEX ENUMERATION (Acceptance Engine research markers)
// =============================================================================
enum SubgraphIndex
{
    SG_SHIFT_BAL_TO_IMBAL,   // fresh BALANCED -> IMBALANCED marker
    SG_SHIFT_IMBAL_TO_BAL,   // fresh IMBALANCED -> BALANCED marker
    SG_PRICE_ACCEPT,         // price acceptance marker
    SG_TIME_ACCEPT,          // time acceptance marker
    SG_MARKET_STATE,         // 1=BALANCED 2=IMBALANCED
    SG_HUNT_STATE,           // 0=NOT_HUNTING 1=HUNTING_IMBALANCE 2=HUNTING_BALANCE
    SG_STATE_BAL_TO_IMBAL,   // persistent state line, shifted side
    SG_STATE_IMBAL_TO_BAL    // persistent state line, rebalance side
};

enum FloatPersistentKey
{
    PFK_LAST_SWING_HIGH = 101,
    PFK_LAST_SWING_LOW,
    PFK_HIGHEST_CONFIRMED_HIGH,
    PFK_LOWEST_CONFIRMED_LOW,
    PFK_PROTECTED_HL,
    PFK_PROTECTED_LH,
    PFK_LOCKED_WDVAH,
    PFK_LOCKED_WDVAL,
    // Acceptance Engine floats
    PFK_ACCEPT_BAL_SWING_HIGH,
    PFK_ACCEPT_BAL_SWING_LOW,
    PFK_ACCEPT_BAL_RHYTHM,
    PFK_ACCEPT_BAL_DURATION,
    PFK_ACCEPT_IMB_SWING_REF,
    PFK_ACCEPT_IMB_SWING_REF_TS,
    PFK_ACCEPT_REQ_IMB_SWING,
    PFK_ACCEPT_REQ_PULLBACK,
    PFK_ACCEPT_REQ_IMB_TIME,
    // Hysteresis: previous balanced swing high/low (for 12-tick gate)
    PFK_ACCEPT_PREV_SWING_HIGH,
    PFK_ACCEPT_PREV_SWING_LOW
};

// =============================================================================
// SWING CLASSIFICATION (identical to V1)
// =============================================================================
enum SwingClass
{
    SWING_NONE  =  0,
    SWING_HH    =  1,
    SWING_LH    = -1,
    SWING_HL    =  2,
    SWING_LL    = -2,
    SWING_EQUAL =  3
};

// =============================================================================
// DATA STRUCTURES
// =============================================================================

// =============================================================================
// ACCEPTANCE ENGINE STATE ENUMS
// =============================================================================
enum AcceptMarketState
{
    ACCEPT_STATE_NONE      = 0,
    ACCEPT_STATE_BALANCED  = 1,
    ACCEPT_STATE_IMBALANCED = 2
};

enum AcceptHuntState
{
    ACCEPT_NOT_HUNTING       = 0,
    ACCEPT_HUNTING_IMBALANCE = 1,
    ACCEPT_HUNTING_BALANCE   = 2
};

// MarketState classification by area excursion (research definition):
// BALANCED — close is inside one contextual area (or no area data yet).
// IMBALANCED — close is outside every configured contextual area.
// Excursion direction: below all areas = -1, above all areas = +1.
// Areas: PVA/WDVA (existing) + MDVA/QDVA/YDVA (placeholder inputs, unwired).

struct TimedValue
{
    bool  Valid;
    float Value;
    int   SourceIndex;
    TimedValue() : Valid(false), Value(0.0f), SourceIndex(-1) {}
};

struct Snapshot
{
    TimedValue CD;
    TimedValue PreviousCD;
    TimedValue ORHigh;
    TimedValue ORLow;
    // V2 additions: prior-day PVA and lockable WDVA value areas
    TimedValue WDVAH;
    TimedValue WDVAL;
    TimedValue PVAH;
    TimedValue PVAL;
    // Placeholder contextual areas (inputs exist; wiring deferred)
    TimedValue MDVAH;
    TimedValue MDVAL;
    TimedValue QDVAH;
    TimedValue QDVAL;
    TimedValue YDVAH;
    TimedValue YDVAL;
};

struct MarketStructureContext
{
    int   TrendDirection;
    float LastSwingHigh;
    float LastSwingLow;
    float ProtectedHL;
    float ProtectedLH;
    int   LastSwingHighClass;
    int   LastSwingLowClass;
    bool  Valid;
    MarketStructureContext()
        : TrendDirection(0), LastSwingHigh(0.0f), LastSwingLow(0.0f)
        , ProtectedHL(0.0f), ProtectedLH(0.0f)
        , LastSwingHighClass(SWING_NONE), LastSwingLowClass(SWING_NONE)
        , Valid(false) {}
};

struct AcceptanceMetrics
{
    bool     Accepted;
    SCString AcceptanceStatus;
    AcceptanceMetrics() : Accepted(false)
    {
        AcceptanceStatus = "NO STATE";
    }
};

enum ReferenceState
{
    REF_MISCONFIGURED = 0,
    REF_NO_SOURCE_DATA,
    REF_ALIGNMENT_FAILED,
    REF_OK
};

struct ReferenceDiagnostic
{
    ReferenceState State;
    int   ChartNumber;
    int   StudyID;
    int   SubgraphIndex;
    int   SourceIndex;
    float Value;
    ReferenceDiagnostic()
        : State(REF_MISCONFIGURED), ChartNumber(0), StudyID(0)
        , SubgraphIndex(-1), SourceIndex(-1), Value(0.0f) {}
};

// =============================================================================
// UTILITY FUNCTIONS (ported from V1 verbatim)
// =============================================================================

static void Debug(SCStudyInterfaceRef sc, bool enabled, const SCString& message)
{
    if (enabled)
        sc.AddMessageToLog(message, 0);
}

// Look-ahead-safe cross-chart read.
static TimedValue ReadAtExecutionTime(SCStudyInterfaceRef sc, SCInputRef reference,
    const SCDateTime& executionTime)
{
    const s_ChartStudySubgraphValues source = reference.GetChartStudySubgraphValues();
    if (source.ChartNumber <= 0 || source.StudyID <= 0 || source.SubgraphIndex < 0)
        return TimedValue();

    SCFloatArray    values;
    SCDateTimeArray times;
    sc.GetStudyArrayFromChartUsingID(source, values);
    sc.GetChartDateTimeArray(source.ChartNumber, times);
    if (values.GetArraySize() == 0 || times.GetArraySize() == 0)
        return TimedValue();

    const int sourceIndex =
        sc.GetContainingIndexForSCDateTime(source.ChartNumber, executionTime);
    if (sourceIndex < 0 || sourceIndex >= values.GetArraySize()
        || sourceIndex >= times.GetArraySize() || times[sourceIndex] > executionTime)
        return TimedValue();

    TimedValue result;
    result.Valid       = true;
    result.Value       = values[sourceIndex];
    result.SourceIndex = sourceIndex;
    return result;
}

// Previous-bar CD read (mirrors V1 ReadPreviousCD).
static TimedValue ReadPreviousCD(SCStudyInterfaceRef sc, const TimedValue& current)
{
    if (!current.Valid || current.SourceIndex <= 0)
        return TimedValue();

    SCFloatArray values;
    sc.GetStudyArrayFromChartUsingID(
        sc.Input[IN_CD_REFERENCE].GetChartStudySubgraphValues(), values);
    if (current.SourceIndex - 1 >= values.GetArraySize())
        return TimedValue();

    TimedValue result;
    result.Valid       = true;
    result.Value       = values[current.SourceIndex - 1];
    result.SourceIndex = current.SourceIndex - 1;
    return result;
}

// Reference diagnostic (mirrors V1 DiagnoseReference).
static ReferenceDiagnostic DiagnoseReference(SCStudyInterfaceRef sc, SCInputRef reference,
    const SCDateTime& executionTime)
{
    ReferenceDiagnostic diag;
    const s_ChartStudySubgraphValues source = reference.GetChartStudySubgraphValues();
    diag.ChartNumber   = source.ChartNumber;
    diag.StudyID       = source.StudyID;
    diag.SubgraphIndex = source.SubgraphIndex;
    if (source.ChartNumber <= 0 || source.StudyID <= 0 || source.SubgraphIndex < 0)
    { diag.State = REF_MISCONFIGURED; return diag; }

    SCFloatArray    values;
    SCDateTimeArray times;
    sc.GetStudyArrayFromChartUsingID(source, values);
    sc.GetChartDateTimeArray(source.ChartNumber, times);
    if (values.GetArraySize() == 0 || times.GetArraySize() == 0)
    { diag.State = REF_NO_SOURCE_DATA; return diag; }

    const int sourceIndex =
        sc.GetContainingIndexForSCDateTime(source.ChartNumber, executionTime);
    if (sourceIndex < 0 || sourceIndex >= values.GetArraySize()
        || sourceIndex >= times.GetArraySize() || times[sourceIndex] > executionTime)
    { diag.State = REF_ALIGNMENT_FAILED; diag.SourceIndex = sourceIndex; return diag; }

    diag.State = REF_OK; diag.SourceIndex = sourceIndex; diag.Value = values[sourceIndex];
    return diag;
}

// Previous-CD diagnostic (mirrors V1 DiagnosePreviousCD).
static ReferenceDiagnostic DiagnosePreviousCD(SCStudyInterfaceRef sc,
    const ReferenceDiagnostic& currentCD)
{
    ReferenceDiagnostic diag;
    diag.ChartNumber   = currentCD.ChartNumber;
    diag.StudyID       = currentCD.StudyID;
    diag.SubgraphIndex = currentCD.SubgraphIndex;
    if (currentCD.State != REF_OK) { diag.State = currentCD.State; return diag; }
    if (currentCD.SourceIndex <= 0) { diag.State = REF_ALIGNMENT_FAILED; return diag; }

    SCFloatArray values;
    sc.GetStudyArrayFromChartUsingID(
        sc.Input[IN_CD_REFERENCE].GetChartStudySubgraphValues(), values);
    if (currentCD.SourceIndex - 1 >= values.GetArraySize())
    { diag.State = REF_NO_SOURCE_DATA; return diag; }

    diag.State = REF_OK;
    diag.SourceIndex = currentCD.SourceIndex - 1;
    diag.Value = values[currentCD.SourceIndex - 1];
    return diag;
}

// Diagnostic formatter (mirrors V1 FormatReferenceDiagnostic).
static SCString FormatReferenceDiagnostic(const char* label,
    const ReferenceDiagnostic& diag)
{
    SCString result;
    switch (diag.State)
    {
    case REF_MISCONFIGURED:
        result.Format("%s=MISCONFIGURED(chart=%d,study=%d,sg=%d)",
            label, diag.ChartNumber, diag.StudyID, diag.SubgraphIndex); break;
    case REF_NO_SOURCE_DATA:
        result.Format("%s=NO_SOURCE_DATA(chart=%d,study=%d,sg=%d)",
            label, diag.ChartNumber, diag.StudyID, diag.SubgraphIndex); break;
    case REF_ALIGNMENT_FAILED:
        result.Format("%s=ALIGNMENT_FAILED(chart=%d,study=%d,sg=%d,idx=%d)",
            label, diag.ChartNumber, diag.StudyID, diag.SubgraphIndex,
            diag.SourceIndex); break;
    case REF_OK:
        result.Format("%s=OK(chart=%d,study=%d,sg=%d,idx=%d,value=%f%s)",
            label, diag.ChartNumber, diag.StudyID, diag.SubgraphIndex,
            diag.SourceIndex, diag.Value,
            diag.Value == 0.0f ? ",value_is_zero" : ""); break;
    }
    return result;
}

static const char* SwingClassName(int swingClass)
{
    switch (swingClass)
    {
    case SWING_HH:    return "HH";
    case SWING_LH:    return "LH";
    case SWING_HL:    return "HL";
    case SWING_LL:    return "LL";
    case SWING_EQUAL: return "Equal";
    default:          return "None";
    }
}

// =============================================================================
// DAILY STATE RESET
// =============================================================================
static void ResetDailyState(SCStudyInterfaceRef sc, int tradingDay)
{
    sc.GetPersistentInt(PK_TRADING_DAY)            = tradingDay;
    sc.GetPersistentInt(PK_LONG_DEPARTED)          = 0;
    sc.GetPersistentInt(PK_SHORT_DEPARTED)         = 0;
    sc.GetPersistentInt(PK_LONG_APPROACH_ACTIVE)   = 0;
    sc.GetPersistentInt(PK_SHORT_APPROACH_ACTIVE)  = 0;
    sc.GetPersistentInt(PK_LONG_ATTEMPTS)          = 0;
    sc.GetPersistentInt(PK_SHORT_ATTEMPTS)         = 0;
    sc.GetPersistentInt(PK_LONG_INVALID)           = 0;
    sc.GetPersistentInt(PK_SHORT_INVALID)          = 0;
    sc.GetPersistentInt(PK_LONG_CANDIDATE_LOGGED)  = 0;
    sc.GetPersistentInt(PK_SHORT_CANDIDATE_LOGGED) = 0;
    sc.GetPersistentInt(PK_LAST_STRUCTURE_INDEX)   = -1;
    sc.GetPersistentInt(PK_LAST_SWING_HIGH_CLASS)  = SWING_NONE;
    sc.GetPersistentInt(PK_LAST_SWING_LOW_CLASS)   = SWING_NONE;
    sc.GetPersistentInt(PK_TREND_DIRECTION)        = 0;
    sc.GetPersistentInt(PK_OR_READY_LOGGED)        = 0;
    sc.GetPersistentInt(PK_WDVA_SIGNAL_LOGGED)     = 0;
    sc.GetPersistentInt(PK_WDVA_LOCKED)            = 0;
    sc.GetPersistentInt(PK_LONG_SETUP_LOCKED)      = 0;
    sc.GetPersistentInt(PK_SHORT_SETUP_LOCKED)     = 0;
    sc.GetPersistentInt(PK_SETUP_CONFLICT_LOGGED)  = 0;
    sc.GetPersistentInt(PK_ACCEPT_MARKET_STATE)         = ACCEPT_STATE_NONE;
    sc.GetPersistentInt(PK_ACCEPT_HUNT_STATE)           = ACCEPT_NOT_HUNTING;
    sc.GetPersistentInt(PK_ACCEPT_SHIFT_INDEX)          = -1;
    sc.GetPersistentInt(PK_ACCEPT_SWING_START_INDEX)    = -1;
    sc.GetPersistentInt(PK_ACCEPT_CONFLICT_LOGGED)      = 0;
    sc.GetPersistentInt(PK_ACCEPT_AREA_CODE)            = 0;
    sc.GetPersistentFloat(PFK_ACCEPT_BAL_SWING_HIGH)    = 0.0f;
    sc.GetPersistentFloat(PFK_ACCEPT_BAL_SWING_LOW)     = 0.0f;
    sc.GetPersistentFloat(PFK_ACCEPT_BAL_RHYTHM)        = 0.0f;
    sc.GetPersistentFloat(PFK_ACCEPT_BAL_DURATION)      = 0.0f;
    sc.GetPersistentFloat(PFK_ACCEPT_IMB_SWING_REF)     = 0.0f;
    sc.GetPersistentFloat(PFK_ACCEPT_IMB_SWING_REF_TS)  = 0.0f;
    sc.GetPersistentFloat(PFK_ACCEPT_REQ_IMB_SWING)     = 0.0f;
    sc.GetPersistentFloat(PFK_ACCEPT_REQ_PULLBACK)      = 0.0f;
    sc.GetPersistentFloat(PFK_ACCEPT_REQ_IMB_TIME)      = 0.0f;
    sc.GetPersistentFloat(PFK_ACCEPT_PREV_SWING_HIGH)   = 0.0f;
    sc.GetPersistentFloat(PFK_ACCEPT_PREV_SWING_LOW)    = 0.0f;
    sc.GetPersistentFloat(PFK_LOCKED_WDVAH)           = 0.0f;
    sc.GetPersistentFloat(PFK_LOCKED_WDVAL)           = 0.0f;
    sc.GetPersistentFloat(PFK_LAST_SWING_HIGH)        = 0.0f;
    sc.GetPersistentFloat(PFK_LAST_SWING_LOW)         = 0.0f;
    sc.GetPersistentFloat(PFK_HIGHEST_CONFIRMED_HIGH) = -FLT_MAX;
    sc.GetPersistentFloat(PFK_LOWEST_CONFIRMED_LOW)   =  FLT_MAX;
    sc.GetPersistentFloat(PFK_PROTECTED_HL)           = 0.0f;
    sc.GetPersistentFloat(PFK_PROTECTED_LH)           = 0.0f;
}

// OR time gate: ready after 09:31:01 ET
static bool IsORReadyByTime(const SCDateTime& timestamp)
{
    SCDateTime readyTime = timestamp.GetDate();
    readyTime.SetTimeHMS(9, 31, 1);
    return timestamp >= readyTime;
}
// =============================================================================
// AREA PROXIMITY HELPER
// =============================================================================
//
// Treats a reference level as an AREA rather than an exact price.
//
// Example:
// PVAH = 6025.00
// tolerance = 3 ticks
//
// With ES tick size = 0.25:
//
// Area = 6024.25 through 6025.75
//
// This is intentionally symmetric around the reference level.

static bool IsNear(
    const double price,
    const double level,
    const int toleranceTicks,
    const double tickSize)
{
    if (level == 0.0 || tickSize <= 0.0)
        return false;

    const double tolerance = toleranceTicks * tickSize;

    return std::fabs(price - level) <= tolerance;
}   
// Symbol guard
static bool IsMESSymbol(SCStudyInterfaceRef sc)
{
    const char* symbol = sc.GetTradeSymbol().GetChars();
    return symbol != 0 && std::strncmp(symbol, "MES", 3) == 0;
}

// Snapshot builder — look-ahead-safe
static Snapshot LoadSnapshot(SCStudyInterfaceRef sc, const SCDateTime& timestamp)
{
    Snapshot snap;
    snap.CD         = ReadAtExecutionTime(sc, sc.Input[IN_CD_REFERENCE],     timestamp);
    snap.PreviousCD = ReadPreviousCD(sc, snap.CD);
    snap.ORHigh     = ReadAtExecutionTime(sc, sc.Input[IN_OR_HIGH_REFERENCE], timestamp);
    snap.ORLow      = ReadAtExecutionTime(sc, sc.Input[IN_OR_LOW_REFERENCE],  timestamp);
    snap.WDVAH      = ReadAtExecutionTime(sc, sc.Input[IN_WDVAH_REFERENCE],   timestamp);
    snap.WDVAL      = ReadAtExecutionTime(sc, sc.Input[IN_WDVAL_REFERENCE],   timestamp);
    snap.PVAH       = ReadAtExecutionTime(sc, sc.Input[IN_PVAH_REFERENCE],    timestamp);
    snap.PVAL       = ReadAtExecutionTime(sc, sc.Input[IN_PVAL_REFERENCE],    timestamp);
    return snap;
}

// =============================================================================
// MODULE: MARKET STRUCTURE ENGINE (ported from V1 UpdateStructure)
// =============================================================================
static void FillContextFromPersistent(SCStudyInterfaceRef sc,
    MarketStructureContext& context)
{
    context.TrendDirection     = sc.GetPersistentInt(PK_TREND_DIRECTION);
    context.LastSwingHigh      = sc.GetPersistentFloat(PFK_LAST_SWING_HIGH);
    context.LastSwingLow       = sc.GetPersistentFloat(PFK_LAST_SWING_LOW);
    context.ProtectedHL        = sc.GetPersistentFloat(PFK_PROTECTED_HL);
    context.ProtectedLH        = sc.GetPersistentFloat(PFK_PROTECTED_LH);
    context.LastSwingHighClass = sc.GetPersistentInt(PK_LAST_SWING_HIGH_CLASS);
    context.LastSwingLowClass  = sc.GetPersistentInt(PK_LAST_SWING_LOW_CLASS);
    context.Valid = (context.LastSwingHigh != 0.0f || context.LastSwingLow != 0.0f);
}

static MarketStructureContext RunMarketStructureEngine(SCStudyInterfaceRef sc,
    const SCDateTime& timestamp, bool debug)
{
    MarketStructureContext context;

    const s_ChartStudySubgraphValues highRef =
        sc.Input[IN_SWING_HIGH_REFERENCE].GetChartStudySubgraphValues();
    const s_ChartStudySubgraphValues lowRef =
        sc.Input[IN_SWING_LOW_REFERENCE].GetChartStudySubgraphValues();

    if (highRef.ChartNumber <= 0 || highRef.StudyID <= 0
        || lowRef.ChartNumber != highRef.ChartNumber
        || lowRef.StudyID != highRef.StudyID)
    {
        Debug(sc, debug, "V2 STRUCTURE: swing references misconfigured.");
        FillContextFromPersistent(sc, context);
        return context;
    }

    SCFloatArray    swingHighs;
    SCFloatArray    swingLows;
    SCDateTimeArray sourceTimes;
    sc.GetStudyArrayFromChartUsingID(highRef, swingHighs);
    sc.GetStudyArrayFromChartUsingID(lowRef,  swingLows);
    sc.GetChartDateTimeArray(highRef.ChartNumber, sourceTimes);

    const int containingIndex =
        sc.GetContainingIndexForSCDateTime(highRef.ChartNumber, timestamp);
    const int completedIndex = containingIndex - 1;

    if (completedIndex < 0
        || completedIndex >= swingHighs.GetArraySize()
        || completedIndex >= swingLows.GetArraySize()
        || completedIndex >= sourceTimes.GetArraySize())
    {
        FillContextFromPersistent(sc, context);
        return context;
    }

    int& lastProcessed = sc.GetPersistentInt(PK_LAST_STRUCTURE_INDEX);

    for (int si = lastProcessed + 1; si <= completedIndex; ++si)
    {
        if (sc.GetTradingDayDate(sourceTimes[si]) != sc.GetPersistentInt(PK_TRADING_DAY))
        { lastProcessed = si; continue; }

        const float prevHigh = sc.GetPersistentFloat(PFK_LAST_SWING_HIGH);
        const float prevLow  = sc.GetPersistentFloat(PFK_LAST_SWING_LOW);
        const float high = swingHighs[si];
        const float low  = swingLows[si];

        if (high != 0.0f)
        {
            const int cls = prevHigh == 0.0f ? SWING_NONE
                : (high > prevHigh ? SWING_HH : (high < prevHigh ? SWING_LH : SWING_EQUAL));
            sc.GetPersistentInt(PK_LAST_SWING_HIGH_CLASS)    = cls;
            sc.GetPersistentFloat(PFK_LAST_SWING_HIGH)       = high;
            if (high > sc.GetPersistentFloat(PFK_HIGHEST_CONFIRMED_HIGH) && prevLow != 0.0f)
            {
                sc.GetPersistentFloat(PFK_HIGHEST_CONFIRMED_HIGH) = high;
                sc.GetPersistentFloat(PFK_PROTECTED_HL)           = prevLow;
                sc.GetPersistentInt(PK_TREND_DIRECTION)           = 1;
            }
            SCString msg;
            msg.Format("V2 3M SWING: %s high=%f protectedHL=%f",
                SwingClassName(cls), high, sc.GetPersistentFloat(PFK_PROTECTED_HL));
            Debug(sc, debug, msg);
        }
        if (low != 0.0f)
        {
            const int cls = prevLow == 0.0f ? SWING_NONE
                : (low > prevLow ? SWING_HL : (low < prevLow ? SWING_LL : SWING_EQUAL));
            sc.GetPersistentInt(PK_LAST_SWING_LOW_CLASS)    = cls;
            sc.GetPersistentFloat(PFK_LAST_SWING_LOW)       = low;
            if (low < sc.GetPersistentFloat(PFK_LOWEST_CONFIRMED_LOW) && prevHigh != 0.0f)
            {
                sc.GetPersistentFloat(PFK_LOWEST_CONFIRMED_LOW) = low;
                sc.GetPersistentFloat(PFK_PROTECTED_LH)        = prevHigh;
                sc.GetPersistentInt(PK_TREND_DIRECTION)        = -1;
            }
            SCString msg;
            msg.Format("V2 3M SWING: %s low=%f protectedLH=%f",
                SwingClassName(cls), low, sc.GetPersistentFloat(PFK_PROTECTED_LH));
            Debug(sc, debug, msg);
        }
        lastProcessed = si;
    }

    FillContextFromPersistent(sc, context);
    return context;
}

// Area code mapping for the chart-top status display. insideNames stores
// the static label literals passed to ConsiderAcceptArea.
static int AreaCodeFromName(const char* name)
{
    if (std::strcmp(name, "PVAH")  == 0) return 1;
    if (std::strcmp(name, "PVAL")  == 0) return 2;
    if (std::strcmp(name, "WDVAH") == 0) return 3;
    if (std::strcmp(name, "WDVAL") == 0) return 4;
    return 0;
}

static const char* AreaCodeName(int code)
{
    switch (code)
    {
        case 1: return "PVAH";
        case 2: return "PVAL";
        case 3: return "WDVAH";
        case 4: return "WDVAL";
        default: return "";
    }
}

// =============================================================================
// MODULE: MARKET STATE ENGINE
// Reads the Acceptance Engine's persistent state and drives the chart-top
// status display ("BALANCED — WDVAH" / "IMBALANCED" / "NO STATE").
// =============================================================================
static AcceptanceMetrics RunMarketStateEngine(SCStudyInterfaceRef sc,
    int index, bool debug)
{
    const int state    = sc.GetPersistentInt(PK_ACCEPT_MARKET_STATE);
    const int areaCode = sc.GetPersistentInt(PK_ACCEPT_AREA_CODE);

    AcceptanceMetrics metrics;
    metrics.Accepted = (state == ACCEPT_STATE_BALANCED);

    SCString label;
    if (state == ACCEPT_STATE_BALANCED && areaCode > 0)
        label.Format("BALANCED - %s", AreaCodeName(areaCode));
    else if (state == ACCEPT_STATE_BALANCED)
        label.Format("BALANCED");
    else if (state == ACCEPT_STATE_IMBALANCED)
        label.Format("IMBALANCED");
    else
        label.Format("NO STATE");

    metrics.AcceptanceStatus = label;

    // Anchor the status text to the recent high so it sits at the top of
    // the visible chart. Single fixed LineNumber keeps one drawing.
    float top = sc.High[index];
    for (int back = 1; back <= index && back <= 50; ++back)
    {
        if (sc.High[index - back] > top)
            top = sc.High[index - back];
    }

    s_UseTool tool;
    tool.DrawingType = DRAWING_TEXT;
    tool.BeginIndex  = index;
    tool.BeginValue  = top + 8.0f * sc.TickSize;
    tool.Region      = sc.GraphRegion;
    tool.LineNumber  = ACCEPT_DRAWING_BASE_STATUS;
    tool.AddMethod   = UTAM_ADD_OR_ADJUST;
    tool.Color       = (state == ACCEPT_STATE_BALANCED)
                       ? RGB(0, 170, 0) : RGB(220, 60, 60);
    tool.FontSize    = 12;
    tool.FontBold    = 1;
    tool.Text        = label;
    sc.UseTool(tool);

    if (debug)
    {
        SCString msg;
        msg.Format("V2 STATE: %s (accepted=%d)",
            label.GetChars(), metrics.Accepted ? 1 : 0);
        sc.AddMessageToLog(msg, 0);
    }
    return metrics;
}

// =============================================================================
// MODULE: OR ATTEMPT STATE TRACKING (ported from V1 UpdateAttemptState)
// =============================================================================
static void UpdateORAttemptState(SCStudyInterfaceRef sc, bool isLong,
    bool inPullbackZone, bool debug)
{
    const int activeKey   = isLong ? PK_LONG_APPROACH_ACTIVE  : PK_SHORT_APPROACH_ACTIVE;
    const int attemptsKey = isLong ? PK_LONG_ATTEMPTS         : PK_SHORT_ATTEMPTS;
    const int invalidKey  = isLong ? PK_LONG_INVALID          : PK_SHORT_INVALID;

    if (inPullbackZone && sc.GetPersistentInt(activeKey) == 0)
    {
        const int attempts = ++sc.GetPersistentInt(attemptsKey);
        if (attempts > sc.Input[IN_MAXIMUM_ATTEMPTS].GetInt())
            sc.GetPersistentInt(invalidKey) = 1;
        SCString msg;
        msg.Format("V2 OR PULLBACK ATTEMPT: side=%s count=%d max=%d invalid=%d",
            isLong ? "long" : "short",
            attempts, sc.Input[IN_MAXIMUM_ATTEMPTS].GetInt(),
            sc.GetPersistentInt(invalidKey));
        Debug(sc, debug, msg);
    }
    sc.GetPersistentInt(activeKey) = inPullbackZone ? 1 : 0;
}

// =============================================================================
// MODULE: OPEN RANGE ENGINE
// Evaluates OR departure and pullback. Logs research candidates. No orders.
// =============================================================================
static void RunOpenRangeEngine(SCStudyInterfaceRef sc, int index,
    const SCDateTime& timestamp, const Snapshot& snapshot,
    const MarketStructureContext& structure, bool debug)
{
    if (!snapshot.ORHigh.Valid || !snapshot.ORLow.Valid)
    { Debug(sc, debug, "V2 OR ENGINE: OR High/Low not available."); return; }

    if (!IsORReadyByTime(timestamp))
    { Debug(sc, debug, "V2 OR ENGINE: before 09:31:01 ET."); return; }

    if (sc.GetPersistentInt(PK_OR_READY_LOGGED) == 0)
    {
        sc.GetPersistentInt(PK_OR_READY_LOGGED) = 1;
        SCString msg;
        msg.Format("V2 OR READY: ORH=%f ORL=%f",
            snapshot.ORHigh.Value, snapshot.ORLow.Value);
        sc.AddMessageToLog(msg, 0);
    }

    const float tickSize   = sc.TickSize;
    const float pullbackT  = sc.Input[IN_PULLBACK_TOLERANCE_TICKS].GetInt()  * tickSize;
    const float departureT = sc.Input[IN_DEPARTURE_TOLERANCE_TICKS].GetInt() * tickSize;
    const float price      = sc.Close[index];

    const bool longJustDep  = sc.High[index] >= snapshot.ORHigh.Value + departureT;
    const bool shortJustDep = sc.Low[index]  <= snapshot.ORLow.Value  - departureT;

    if (longJustDep && sc.GetPersistentInt(PK_LONG_DEPARTED) == 0)
    {
        sc.GetPersistentInt(PK_LONG_DEPARTED) = 1;
        SCString msg;
        msg.Format("V2 OR DEPARTED LONG: price=%f ORH=%f tol=%d ticks",
            price, snapshot.ORHigh.Value,
            sc.Input[IN_DEPARTURE_TOLERANCE_TICKS].GetInt());
        sc.AddMessageToLog(msg, 0);
    }
    if (shortJustDep && sc.GetPersistentInt(PK_SHORT_DEPARTED) == 0)
    {
        sc.GetPersistentInt(PK_SHORT_DEPARTED) = 1;
        SCString msg;
        msg.Format("V2 OR DEPARTED SHORT: price=%f ORL=%f tol=%d ticks",
            price, snapshot.ORLow.Value,
            sc.Input[IN_DEPARTURE_TOLERANCE_TICKS].GetInt());
        sc.AddMessageToLog(msg, 0);
    }

    const bool longPullback  = !longJustDep
        && sc.GetPersistentInt(PK_LONG_DEPARTED)  != 0
        && sc.Low[index]  <= snapshot.ORHigh.Value + pullbackT;
    const bool shortPullback = !shortJustDep
        && sc.GetPersistentInt(PK_SHORT_DEPARTED) != 0
        && sc.High[index] >= snapshot.ORLow.Value  - pullbackT;

    UpdateORAttemptState(sc, true,  longPullback,  debug);
    UpdateORAttemptState(sc, false, shortPullback, debug);

    if (!snapshot.CD.Valid || !snapshot.PreviousCD.Valid)
    { Debug(sc, debug, "V2 OR ENGINE: CD not available."); return; }

    const float slope     = snapshot.CD.Value - snapshot.PreviousCD.Value;
    const bool  fullTrade = sc.Input[IN_CD_MODE].GetIndex() == 0;
    const float threshold = sc.Input[IN_CD_FULL_THRESHOLD].GetFloat();
    const bool  longCD    = fullTrade ? snapshot.CD.Value >= threshold
                                      : snapshot.CD.Value > 0.0f && slope >= 0.0f;
    const bool  shortCD   = fullTrade ? snapshot.CD.Value <= -threshold
                                      : snapshot.CD.Value < 0.0f && slope <= 0.0f;

    const bool longValid  = sc.GetPersistentInt(PK_LONG_INVALID)          == 0
                         && sc.GetPersistentInt(PK_LONG_CANDIDATE_LOGGED)  == 0;
    const bool shortValid = sc.GetPersistentInt(PK_SHORT_INVALID)          == 0
                         && sc.GetPersistentInt(PK_SHORT_CANDIDATE_LOGGED) == 0;

    // Setup qualification gate: persistent structure-break locks.
    // The lock is a QUALIFICATION GATE, not an entry trigger.
    const int longSetupLocked  = sc.GetPersistentInt(PK_LONG_SETUP_LOCKED);
    const int shortSetupLocked = sc.GetPersistentInt(PK_SHORT_SETUP_LOCKED);

    // Defensive: both locks set is impossible by construction — if it ever
    // happens, qualify neither direction and log once per day.
    const bool setupConflict =
        longSetupLocked != 0 && shortSetupLocked != 0;
    if (setupConflict && sc.GetPersistentInt(PK_SETUP_CONFLICT_LOGGED) == 0)
    {
        sc.GetPersistentInt(PK_SETUP_CONFLICT_LOGGED) = 1;
        SCString msg;
        msg.Format("V2 OR SETUP CONFLICT: time=%s price=%f — "
            "long and short setup locks both set; neither direction qualifies.",
            sc.FormatDateTimeMS(timestamp).GetChars(), price);
        sc.AddMessageToLog(msg, 0);
    }

    const bool setupGateLong  = !setupConflict && longSetupLocked  != 0;
    const bool setupGateShort = !setupConflict && shortSetupLocked != 0;

    const bool longCand  = longPullback  && longCD  && structure.TrendDirection > 0
        && longValid  && setupGateLong;
    const bool shortCand = shortPullback && shortCD && structure.TrendDirection < 0
        && shortValid && setupGateShort;

    SCString evalMsg;
    evalMsg.Format(
        "V2 OR EVAL: time=%s ORH=%f ORL=%f px=%f CD=%f pCD=%f slope=%f "
        "mode=%s lCD=%d sCD=%d trend=%d hCls=%s lCls=%s "
        "lAttempts=%d sAttempts=%d lCand=%d sCand=%d "
        "lSetup=%d sSetup=%d setupGate=%s",
        sc.FormatDateTimeMS(timestamp).GetChars(),
        snapshot.ORHigh.Value, snapshot.ORLow.Value, price,
        snapshot.CD.Value, snapshot.PreviousCD.Value, slope,
        fullTrade ? "Full" : "Scalp",
        longCD ? 1 : 0, shortCD ? 1 : 0, structure.TrendDirection,
        SwingClassName(structure.LastSwingHighClass),
        SwingClassName(structure.LastSwingLowClass),
        sc.GetPersistentInt(PK_LONG_ATTEMPTS),
        sc.GetPersistentInt(PK_SHORT_ATTEMPTS),
        longCand ? 1 : 0, shortCand ? 1 : 0,
        longSetupLocked, shortSetupLocked,
        setupConflict ? "CONFLICT"
            : (setupGateLong ? "LONG" : (setupGateShort ? "SHORT" : "NONE")));
    Debug(sc, debug, evalMsg);

    if (longCand)
    {
        sc.GetPersistentInt(PK_LONG_CANDIDATE_LOGGED) = 1;
        SCString msg;
        msg.Format("V2 OR CANDIDATE LONG [setupGate=LONG]: "
            "price=%f ORH=%f CD=%f trend=%d",
            price, snapshot.ORHigh.Value, snapshot.CD.Value, structure.TrendDirection);
        sc.AddMessageToLog(msg, 0);
    }
    else if (shortCand)
    {
        sc.GetPersistentInt(PK_SHORT_CANDIDATE_LOGGED) = 1;
        SCString msg;
        msg.Format("V2 OR CANDIDATE SHORT [setupGate=SHORT]: "
            "price=%f ORL=%f CD=%f trend=%d",
            price, snapshot.ORLow.Value, snapshot.CD.Value, structure.TrendDirection);
        sc.AddMessageToLog(msg, 0);
    }
}

// =============================================================================
// DATA CHECK DIAGNOSTIC (debug only)
// =============================================================================
static void LogDataCheck(SCStudyInterfaceRef sc, int index, bool debug)
{
    if (!debug) return;
    const SCDateTime t = sc.BaseDateTimeIn[index];
    const ReferenceDiagnostic cdD    = DiagnoseReference(sc, sc.Input[IN_CD_REFERENCE],         t);
    const ReferenceDiagnostic prevD  = DiagnosePreviousCD(sc, cdD);
    const ReferenceDiagnostic orhD   = DiagnoseReference(sc, sc.Input[IN_OR_HIGH_REFERENCE],     t);
    const ReferenceDiagnostic orlD   = DiagnoseReference(sc, sc.Input[IN_OR_LOW_REFERENCE],      t);
    const ReferenceDiagnostic sg1D   = DiagnoseReference(sc, sc.Input[IN_SWING_HIGH_REFERENCE],  t);
    const ReferenceDiagnostic sg2D   = DiagnoseReference(sc, sc.Input[IN_SWING_LOW_REFERENCE],   t);
    const ReferenceDiagnostic wdvahD = DiagnoseReference(sc, sc.Input[IN_WDVAH_REFERENCE],       t);
    const ReferenceDiagnostic wdvalD = DiagnoseReference(sc, sc.Input[IN_WDVAL_REFERENCE],       t);
    const ReferenceDiagnostic pvahD  = DiagnoseReference(sc, sc.Input[IN_PVAH_REFERENCE],        t);
    const ReferenceDiagnostic pvalD  = DiagnoseReference(sc, sc.Input[IN_PVAL_REFERENCE],        t);
    SCString msg;
    msg.Format("V2 DATA CHECK: time=%s %s %s %s %s %s %s %s %s %s %s",
        sc.FormatDateTimeMS(t).GetChars(),
        FormatReferenceDiagnostic("CD",      cdD).GetChars(),
        FormatReferenceDiagnostic("CD_PREV", prevD).GetChars(),
        FormatReferenceDiagnostic("ORH",     orhD).GetChars(),
        FormatReferenceDiagnostic("ORL",     orlD).GetChars(),
        FormatReferenceDiagnostic("3M_SG1",  sg1D).GetChars(),
        FormatReferenceDiagnostic("3M_SG2",  sg2D).GetChars(),
        FormatReferenceDiagnostic("WDVAH",   wdvahD).GetChars(),
        FormatReferenceDiagnostic("WDVAL",   wdvalD).GetChars(),
        FormatReferenceDiagnostic("PVAH",    pvahD).GetChars(),
        FormatReferenceDiagnostic("PVAL",    pvalD).GetChars());
    sc.AddMessageToLog(msg, 0);
}

// =============================================================================
// MODULE: WDVA LOCK ENGINE
// =============================================================================

static void RunWdvaLockEngine(
    SCStudyInterfaceRef sc,
    const SCDateTime& timestamp,
    const Snapshot& snapshot,
    bool debug)
{
    if (sc.GetPersistentInt(PK_WDVA_LOCKED) != 0)
        return;

    const int hour = timestamp.GetHour();
    const int minute = timestamp.GetMinute();

    // Lock WDVA at 09:25.
    if (hour < 9 || (hour == 9 && minute < 25))
        return;

    if (!snapshot.WDVAH.Valid || !snapshot.WDVAL.Valid)
        return;

    sc.GetPersistentFloat(PFK_LOCKED_WDVAH) =
        static_cast<float>(snapshot.WDVAH.Value);

    sc.GetPersistentFloat(PFK_LOCKED_WDVAL) =
        static_cast<float>(snapshot.WDVAL.Value);

    sc.GetPersistentInt(PK_WDVA_LOCKED) = 1;

    if (debug)
    {
        SCString msg;
        msg.Format(
            "V2 WDVA LOCKED: time=%s WDVAH=%f WDVAL=%f",
            sc.FormatDateTimeMS(timestamp).GetChars(),
            snapshot.WDVAH.Value,
            snapshot.WDVAL.Value);

        sc.AddMessageToLog(msg, 0);
    }
}
// =============================================================================
// MODULE: ACCEPTANCE / MARKET CONDITION ENGINE (research only)
// =============================================================================
//
// State classification (research definition, §2):
//   BALANCED   — close is inside one contextual area (PVA / locked WDVA),
//                or no area data exists yet.
//   IMBALANCED — close is outside every configured contextual area.
//   Direction  — below all areas = -1, above all areas = +1.
//   MDVA/QDVA/YDVA inputs exist as placeholders but are not yet wired.
//
// Fresh shifts are persistent, non-repainting events (§3, §19). Swing
// tracking uses confirmed 3-minute pivots only (§18): the persistent
// PFK_LAST_SWING_* values are read before RunMarketStructureEngine updates
// them, so nothing about the current bar's swing confirmation is used.
//
// Reference-level reporting preserves all involved areas (§5).

struct AcceptAreaInfo
{
    bool        anyConfigured;
    bool        insideAny;
    const char* insideNames;
    float       nearestAbove;
    const char* aboveNames;
    float       nearestBelow;
    const char* belowNames;
    AcceptAreaInfo()
        : anyConfigured(false), insideAny(false), insideNames("")
        , nearestAbove(0.0f), aboveNames("")
        , nearestBelow(0.0f), belowNames("") {}
};

static void ConsiderAcceptArea(AcceptAreaInfo& info, const char* name,
    bool valid, float level, float price, float tolerance)
{
    if (!valid || level == 0.0f)
        return;
    info.anyConfigured = true;
    if (std::fabs(price - level) <= tolerance)
    {
        info.insideAny = true;
        info.insideNames = name;  // last area containing price (closest wins)
    }
    else if (price > level)
    {
        if (info.nearestBelow == 0.0f || level > info.nearestBelow)
        { info.nearestBelow = level; info.belowNames = name; }
        else if (level == info.nearestBelow && *info.belowNames)
        {
            static char buf[64];
            std::snprintf(buf, sizeof(buf), "%s+%s", info.belowNames, name);
            info.belowNames = buf;
        }
    }
    else
    {
        if (info.nearestAbove == 0.0f || level < info.nearestAbove)
        { info.nearestAbove = level; info.aboveNames = name; }
        else if (level == info.nearestAbove && *info.aboveNames)
        {
            static char buf[64];
            std::snprintf(buf, sizeof(buf), "%s+%s", info.aboveNames, name);
            info.aboveNames = buf;
        }
    }
}

static void RunAcceptanceEngine(SCStudyInterfaceRef sc, int index,
    const SCDateTime& timestamp, const Snapshot& snapshot, bool debug)
{
    const float price = sc.Close[index];

    // ---- Area interaction (existing IsNear semantics, existing tolerances)
    const float pvaTol  = sc.Input[IN_PVA_AREA_TOLERANCE_TICKS].GetInt()  * sc.TickSize;
    const float wdvaTol = sc.Input[IN_WDVA_AREA_TOLERANCE_TICKS].GetInt() * sc.TickSize;

    const bool wdvaLocked   = sc.GetPersistentInt(PK_WDVA_LOCKED) != 0;
    const float lockedWDVAH = sc.GetPersistentFloat(PFK_LOCKED_WDVAH);
    const float lockedWDVAL = sc.GetPersistentFloat(PFK_LOCKED_WDVAL);

    AcceptAreaInfo info;
    ConsiderAcceptArea(info, "PVAH", snapshot.PVAH.Valid, snapshot.PVAH.Value, price, pvaTol);
    ConsiderAcceptArea(info, "PVAL", snapshot.PVAL.Valid, snapshot.PVAL.Value, price, pvaTol);
    ConsiderAcceptArea(info, "WDVAH", wdvaLocked, lockedWDVAH, price, wdvaTol);
    ConsiderAcceptArea(info, "WDVAL", wdvaLocked, lockedWDVAL, price, wdvaTol);
    // MDVA/QDVA/YDVA: placeholder inputs; ConsiderAcceptArea calls deferred
    // until the user wires the study references.

    // ---- Classify current bar
    int observedState = ACCEPT_STATE_IMBALANCED;
    int direction     = 0;
    if (!info.anyConfigured || info.insideAny)
        observedState = ACCEPT_STATE_BALANCED;
    else
        direction = (info.nearestBelow != 0.0f) ? 1 : -1;

    // ---- Persistent state
    int& marketState     = sc.GetPersistentInt(PK_ACCEPT_MARKET_STATE);
    int& huntState       = sc.GetPersistentInt(PK_ACCEPT_HUNT_STATE);
    int& shiftIndex      = sc.GetPersistentInt(PK_ACCEPT_SHIFT_INDEX);
    int& swingStartIndex = sc.GetPersistentInt(PK_ACCEPT_SWING_START_INDEX);
    int& areaCode        = sc.GetPersistentInt(PK_ACCEPT_AREA_CODE);

    if (observedState == ACCEPT_STATE_BALANCED && info.insideAny)
        areaCode = AreaCodeFromName(info.insideNames);
    else if (observedState == ACCEPT_STATE_IMBALANCED)
        areaCode = 0;

    float& balSwingHigh  = sc.GetPersistentFloat(PFK_ACCEPT_BAL_SWING_HIGH);
    float& balSwingLow   = sc.GetPersistentFloat(PFK_ACCEPT_BAL_SWING_LOW);
    float& balRhythm     = sc.GetPersistentFloat(PFK_ACCEPT_BAL_RHYTHM);
    float& balDuration   = sc.GetPersistentFloat(PFK_ACCEPT_BAL_DURATION);
    float& imbSwingRef   = sc.GetPersistentFloat(PFK_ACCEPT_IMB_SWING_REF);
    float& imbSwingRefTs = sc.GetPersistentFloat(PFK_ACCEPT_IMB_SWING_REF_TS);
    float& reqImbSwing   = sc.GetPersistentFloat(PFK_ACCEPT_REQ_IMB_SWING);
    float& reqPullback   = sc.GetPersistentFloat(PFK_ACCEPT_REQ_PULLBACK);
    float& reqImbTime    = sc.GetPersistentFloat(PFK_ACCEPT_REQ_IMB_TIME);

    // Confirmed 3-minute swings (pre-update persistent values — no lookahead)
    const float swingHigh = sc.GetPersistentFloat(PFK_LAST_SWING_HIGH);
    const float swingLow  = sc.GetPersistentFloat(PFK_LAST_SWING_LOW);

    // Previous balanced swing high/low (for hysteresis / 12-tick gate)
    float& prevSwingHigh = sc.GetPersistentFloat(PFK_ACCEPT_PREV_SWING_HIGH);
    float& prevSwingLow  = sc.GetPersistentFloat(PFK_ACCEPT_PREV_SWING_LOW);

    // ---- Balanced-state rhythm tracking (§6, §7)
    if (observedState == ACCEPT_STATE_BALANCED)
    {
        if (swingHigh != 0.0f && swingHigh != balSwingHigh)
        {
            if (balSwingLow != 0.0f)
            {
                balRhythm   = swingHigh - balSwingLow;
                balDuration = balRhythm;  // placeholder; duration set below
            }
            prevSwingHigh = balSwingHigh;  // archive prior
            balSwingHigh  = swingHigh;
        }
        if (swingLow != 0.0f && swingLow != balSwingLow)
        {
            if (balSwingHigh != 0.0f)
            {
                balRhythm   = balSwingHigh - swingLow;
            }
            prevSwingLow = balSwingLow;  // archive prior
            balSwingLow  = swingLow;
        }
    }

    // ---- Transition detection
    const bool freshShift = marketState != ACCEPT_STATE_NONE
        && marketState != observedState;

    if (marketState == ACCEPT_STATE_NONE)
    {
        // Seed initial state without generating a shift event.
        marketState = observedState;
        shiftIndex  = index;
    }
    else if (freshShift)
    {
        const bool balToImbal =
            marketState == ACCEPT_STATE_BALANCED
            && observedState == ACCEPT_STATE_IMBALANCED;
        const bool imbalToBal =
            marketState == ACCEPT_STATE_IMBALANCED
            && observedState == ACCEPT_STATE_BALANCED;

        // Conflict: ambiguous direction evidence on the same bar (§21).
        const bool directionalConflict =
            balToImbal && info.nearestAbove != 0.0f && info.nearestBelow != 0.0f;

        if (directionalConflict
            && sc.GetPersistentInt(PK_ACCEPT_CONFLICT_LOGGED) == 0)
        {
            sc.GetPersistentInt(PK_ACCEPT_CONFLICT_LOGGED) = 1;
            SCString msg;
            msg.Format("V2 CONDITION CONFLICT: time=%s price=%f — "
                "areas both above and below on BALANCED->IMBALANCED bar; "
                "no directional hunting state set.",
                sc.FormatDateTimeMS(timestamp).GetChars(), price);
            sc.AddMessageToLog(msg, 0);
        }

        // Rhythm / duration metadata at the shift
        const float tickSize      = sc.TickSize > 0.0f ? sc.TickSize : 1.0f;
        const float rhythmTicks   = balRhythm / tickSize;
        const float rhythmThresh  = sc.Input[IN_IMBALANCE_RHYTHM_THRESHOLD].GetFloat()  / 100.0f;
        const float pullbackThresh= sc.Input[IN_IMBALANCE_PULLBACK_THRESHOLD].GetFloat()/ 100.0f;
        const float timeMult      = sc.Input[IN_IMBALANCE_TIME_MULTIPLIER].GetFloat();
        const int   barSeconds    = sc.SecondsPerBar;

        // Hysteresis: suppress small-swing noise (less than 12 ticks ≈ $3).
        // If the balanced rhythm is below 12 ticks, require the excursion
        // itself to exceed 12 ticks before classifying as IMBALANCED.
        const float minExcursion = 12.0f * tickSize;
        const float prevSwingRange =
            (prevSwingHigh != 0.0f && prevSwingLow != 0.0f)
                ? prevSwingHigh - prevSwingLow : 0.0f;
        const bool smallSwing = prevSwingRange < minExcursion;
        if (smallSwing && balToImbal)
        {
            const float excursion = direction > 0
                ? price - prevSwingHigh : prevSwingLow - price;
            if (excursion < minExcursion)
            {
                SCString msg;
                msg.Format("V2 HYSTERESIS: time=%s price=%f — "
                    "swing %f < 12 ticks; excursion %f < 12 ticks; "
                    "state not flipped.",
                    sc.FormatDateTimeMS(timestamp).GetChars(), price,
                    prevSwingRange, excursion);
                sc.AddMessageToLog(msg, 0);
                shiftIndex  = index;
                return;  // suppress the shift; hold current market state
            }
        }


        // Duration in seconds from the balanced swing anchor.
        // swingStartIndex anchors the first pivot bar of the current rhythm.
        if (swingStartIndex < 0)
            swingStartIndex = index;
        const float durationSec =
            (float)(index - swingStartIndex) * (float)barSeconds;
        balDuration = durationSec > 0.0f ? durationSec : (float)barSeconds;

        reqImbSwing = balRhythm * rhythmThresh;
        reqPullback = balRhythm * pullbackThresh;
        reqImbTime  = balDuration * timeMult;

        // Reference level: all involved areas (§5)
        const char* refNames = info.insideAny ? info.insideNames
            : (direction > 0 ? info.belowNames : info.aboveNames);

        // Marker placement (documented): diamond above bar high for a fresh
        // BALANCED->IMBALANCED shift, below bar low for IMBALANCED->BALANCED.
        // Offset = 4 ticks so markers never touch the bar.
        const float offset = 4.0f * tickSize;

        if (balToImbal)
        {
            sc.Subgraph[SG_SHIFT_BAL_TO_IMBAL][index]  = sc.High[index] + offset;
            sc.Subgraph[SG_STATE_BAL_TO_IMBAL][index]  = (float)ACCEPT_STATE_IMBALANCED;
            sc.Subgraph[SG_STATE_IMBAL_TO_BAL][index]  = 0.0f;

            if (!directionalConflict)
                huntState = ACCEPT_HUNTING_IMBALANCE;

            imbSwingRef   = price;
            imbSwingRefTs = (float)timestamp.GetAsDouble();

            // Persistent audit text drawing (unique LineNumber per bar).
            s_UseTool tool;
            tool.DrawingType  = DRAWING_TEXT;
            tool.BeginIndex   = index;
            tool.BeginValue   = sc.High[index] + offset;
            tool.Region       = sc.GraphRegion;
            tool.LineNumber   = ACCEPT_DRAWING_BASE_SHIFT_IMBAL + index;
            tool.AddMethod    = UTAM_ADD_OR_ADJUST;
            SCString label;
            label.Format("FRESH SHIFT -> IMBALANCED\n%s | Rhythm $%.2f | "
                "Req $%.2f | Bal %.1fm",
                refNames && *refNames ? refNames : "NONE",
                balRhythm, reqImbSwing, balDuration / 60.0f);
            tool.Text = label;
            sc.UseTool(tool);

            SCString msg;
            msg.Format("V2 FRESH CONDITION SHIFT: BALANCED -> IMBALANCED "
                "time=%s price=%f dir=%d reference=%s "
                "rhythm=%f (%f ticks) rhythmDuration=%f sec "
                "priceThreshold=%d%% requiredSwing=%f "
                "pullbackThreshold=%d%% requiredPullback=%f "
                "timeMultiplier=%f requiredTime=%f sec",
                sc.FormatDateTimeMS(timestamp).GetChars(), price, direction,
                refNames && *refNames ? refNames : "NONE",
                balRhythm, rhythmTicks, balDuration,
                sc.Input[IN_IMBALANCE_RHYTHM_THRESHOLD].GetInt(),
                reqImbSwing,
                sc.Input[IN_IMBALANCE_PULLBACK_THRESHOLD].GetInt(),
                reqPullback,
                timeMult, reqImbTime);
            sc.AddMessageToLog(msg, 0);
        }
        else if (imbalToBal)
        {
            sc.Subgraph[SG_SHIFT_IMBAL_TO_BAL][index] = sc.Low[index] - offset;
            sc.Subgraph[SG_STATE_IMBAL_TO_BAL][index] = (float)ACCEPT_STATE_BALANCED;
            sc.Subgraph[SG_STATE_BAL_TO_IMBAL][index] = 0.0f;

            if (!directionalConflict)
                huntState = ACCEPT_HUNTING_BALANCE;

            // Persistent audit text drawing (unique LineNumber per bar).
            s_UseTool tool;
            tool.DrawingType  = DRAWING_TEXT;
            tool.BeginIndex   = index;
            tool.BeginValue   = sc.Low[index] - offset;
            tool.Region       = sc.GraphRegion;
            tool.LineNumber   = ACCEPT_DRAWING_BASE_SHIFT_BAL + index;
            tool.AddMethod    = UTAM_ADD_OR_ADJUST;
            SCString label;
            label.Format("FRESH SHIFT -> BALANCED\n%s | Imbalance %.1fm",
                refNames && *refNames ? refNames : "NONE",
                balDuration / 60.0f);
            tool.Text = label;
            sc.UseTool(tool);

            SCString msg;
            msg.Format("V2 FRESH CONDITION SHIFT: IMBALANCED -> BALANCED "
                "time=%s price=%f reference=%s rhythm=%f rhythmDuration=%f sec",
                sc.FormatDateTimeMS(timestamp).GetChars(), price,
                refNames && *refNames ? refNames : "NONE",
                balRhythm, balDuration);
            sc.AddMessageToLog(msg, 0);
        }

        marketState = observedState;
        shiftIndex  = index;
        swingStartIndex = -1;  // re-anchor for the next rhythm
    }

    // ---- Acceptance monitoring while hunting (§9-§11)
    if (huntState == ACCEPT_HUNTING_IMBALANCE && reqImbSwing > 0.0f)
    {
        const float imbSwing = direction > 0
            ? price - imbSwingRef : imbSwingRef - price;

        if (imbSwing >= reqImbSwing)
        {
            sc.Subgraph[SG_PRICE_ACCEPT][index] = sc.Low[index]
                - 4.0f * (sc.TickSize > 0.0f ? sc.TickSize : 1.0f);
            SCString msg;
            msg.Format("V2 PRICE ACCEPTANCE QUALIFIED time=%s price=%f "
                "imbSwing=%f required=%f rhythm=%f",
                sc.FormatDateTimeMS(timestamp).GetChars(), price,
                imbSwing, reqImbSwing, balRhythm);
            sc.AddMessageToLog(msg, 0);
        }

        // Pullback qualification after the imbalance swing (§10)
        if (imbSwing >= reqImbSwing)
        {
            const float pullback = direction > 0
                ? (swingHigh != 0.0f ? swingHigh - price : 0.0f)
                : (swingLow  != 0.0f ? price - swingLow  : 0.0f);
            if (pullback >= reqPullback && reqPullback > 0.0f)
            {
                SCString msg;
                msg.Format("V2 PULLBACK QUALIFIED time=%s price=%f "
                    "pullback=%f required=%f",
                    sc.FormatDateTimeMS(timestamp).GetChars(), price,
                    pullback, reqPullback);
                sc.AddMessageToLog(msg, 0);
            }
        }

        // Time acceptance (§11)
        const float elapsed =
            (float)(timestamp.GetAsDouble() - (double)imbSwingRefTs);
        if (reqImbTime > 0.0f && elapsed >= reqImbTime)
        {
            sc.Subgraph[SG_TIME_ACCEPT][index] = sc.High[index]
                + 4.0f * (sc.TickSize > 0.0f ? sc.TickSize : 1.0f);
            SCString msg;
            msg.Format("V2 TIME ACCEPTANCE QUALIFIED time=%s price=%f "
                "elapsed=%f sec required=%f sec",
                sc.FormatDateTimeMS(timestamp).GetChars(), price,
                elapsed, reqImbTime);
            sc.AddMessageToLog(msg, 0);
        }
    }

    // ---- Continuous state subgraphs (§23)
    sc.Subgraph[SG_MARKET_STATE][index] = (float)marketState;
    sc.Subgraph[SG_HUNT_STATE][index]   = (float)huntState;

    if (debug)
    {
        SCString msg;
        msg.Format("V2 ACCEPT EVAL: time=%s price=%f state=%d hunt=%d "
            "rhythm=%f dur=%f reqSwing=%f reqPB=%f reqTime=%f "
            "inside=%d above=%s below=%s",
            sc.FormatDateTimeMS(timestamp).GetChars(), price,
            marketState, huntState,
            balRhythm, balDuration, reqImbSwing, reqPullback, reqImbTime,
            info.insideAny ? 1 : 0,
            *info.aboveNames ? info.aboveNames : "-",
            *info.belowNames ? info.belowNames : "-");
        Debug(sc, debug, msg);
    }
}

// =============================================================================
// MAIN BAR EVALUATION PIPELINE
// =============================================================================

static void EvaluateBar(SCStudyInterfaceRef sc, int index, bool debug)
{
    const SCDateTime timestamp = sc.BaseDateTimeIn[index];

    if (debug)
    {
        SCString hb;
        hb.Format("V2 HEARTBEAT: idx=%d time=%s close=%f",
            index, sc.FormatDateTimeMS(timestamp).GetChars(), sc.Close[index]);
        sc.AddMessageToLog(hb, 0);
    }

    if (!IsMESSymbol(sc))
    { Debug(sc, debug, "V2 PASS: trade symbol does not begin with MES."); return; }

    const int tradingDay = sc.GetTradingDayDate(timestamp);

    if (sc.GetPersistentInt(PK_TRADING_DAY) != tradingDay)
        ResetDailyState(sc, tradingDay);

    LogDataCheck(sc, index, debug);

    const Snapshot snapshot = LoadSnapshot(sc, timestamp);

    RunWdvaLockEngine(sc, timestamp, snapshot, debug);

    // =============================================================================
    // AREA DETECTION — PVA / WDVA
    // =============================================================================

const int pvaToleranceTicks =
    sc.Input[IN_PVA_AREA_TOLERANCE_TICKS].GetInt();

const int wdvaToleranceTicks =
    sc.Input[IN_WDVA_AREA_TOLERANCE_TICKS].GetInt();

const bool nearPVAH =
    snapshot.PVAH.Valid &&
    IsNear(
        sc.Close[index],
        snapshot.PVAH.Value,
        pvaToleranceTicks,
        sc.TickSize);

const bool nearPVAL =
    snapshot.PVAL.Valid &&
    IsNear(
        sc.Close[index],
        snapshot.PVAL.Value,
        pvaToleranceTicks,
        sc.TickSize);

const bool wdvaLocked =
    sc.GetPersistentInt(PK_WDVA_LOCKED) != 0;

const double lockedWDVAH =
    sc.GetPersistentFloat(PFK_LOCKED_WDVAH);

const double lockedWDVAL =
    sc.GetPersistentFloat(PFK_LOCKED_WDVAL);

const bool nearWDVAH =
    wdvaLocked &&
    IsNear(
        sc.Close[index],
        lockedWDVAH,
        wdvaToleranceTicks,
        sc.TickSize);

const bool nearWDVAL =
    wdvaLocked &&
    IsNear(
        sc.Close[index],
        lockedWDVAL,
        wdvaToleranceTicks,
        sc.TickSize);


// =============================================================================
// 3-MINUTE STRUCTURE BREAK — AREA QUALIFICATION
// =============================================================================
//
// Use the LAST CONFIRMED 3-minute swing values.
//
// We deliberately use the persistent swing values here rather than
// RunMarketStructureEngine()'s newly-updated context. This prevents the
// current bar from first creating/updating a swing and then immediately
// treating that same value as the structure level it broke.
//
// A bullish structure break occurs when the current bar trades above the
// last confirmed 3-minute swing high.
//
// A bearish structure break occurs when the current bar trades below the
// last confirmed 3-minute swing low.
//

const double last3MSwingHigh =
    sc.GetPersistentFloat(PFK_LAST_SWING_HIGH);

const double last3MSwingLow =
    sc.GetPersistentFloat(PFK_LAST_SWING_LOW);

const bool valid3MSwingHigh =
    last3MSwingHigh > 0.0;

const bool valid3MSwingLow =
    last3MSwingLow > 0.0;

const bool structureBreakLong =
    valid3MSwingHigh &&
    sc.High[index] > last3MSwingHigh;

const bool structureBreakShort =
    valid3MSwingLow &&
    sc.Low[index] < last3MSwingLow;


// =============================================================================
// AREA + STRUCTURE BREAK
// =============================================================================
//
// These are RESEARCH SIGNALS only.
// They are NOT trade-entry signals yet.
//
// Area interaction:
//   PVAH / PVAL / WDVAH / WDVAL
//
// Structure confirmation:
//   3-minute swing break
//

const bool pvaArea =
    nearPVAH || nearPVAL;

const bool wdvaArea =
    nearWDVAH || nearWDVAL;

const bool pvaLongStructureBreak =
    pvaArea &&
    structureBreakLong;

const bool pvaShortStructureBreak =
    pvaArea &&
    structureBreakShort;

const bool wdvaLongStructureBreak =
    wdvaArea &&
    structureBreakLong;

const bool wdvaShortStructureBreak =
    wdvaArea &&
    structureBreakShort;


// =============================================================================
// SETUP QUALIFICATION LOCK
// =============================================================================
//
// The area is the LOCATION/QUALIFICATION condition; the 3-minute structure
// break is the TRIGGER. Once a qualifying break occurs near a PVA/WDVA area,
// the setup is LOCKED in persistent state for the remainder of the trading
// day — later bars neither re-qualify nor rescind it, and the lock never
// flips long<->short intraday.

const bool qualifyingLongBreak =
    pvaLongStructureBreak || wdvaLongStructureBreak;

const bool qualifyingShortBreak =
    pvaShortStructureBreak || wdvaShortStructureBreak;

int& longSetupLocked  = sc.GetPersistentInt(PK_LONG_SETUP_LOCKED);
int& shortSetupLocked = sc.GetPersistentInt(PK_SHORT_SETUP_LOCKED);

if (longSetupLocked == 0 && shortSetupLocked == 0
    && (qualifyingLongBreak || qualifyingShortBreak))
{
    const bool pvaQual  = pvaLongStructureBreak  || pvaShortStructureBreak;
    const bool wdvaQual = wdvaLongStructureBreak || wdvaShortStructureBreak;
    const char* areaName =
        pvaQual && wdvaQual ? "PVA+WDVA" : (pvaQual ? "PVA" : "WDVA");

    if (qualifyingLongBreak && qualifyingShortBreak)
    {
        // Ambiguous same-bar long/short conflict — lock neither side.
        SCString msg;
        msg.Format("V2 SETUP CONFLICT: time=%s price=%f area=%s — "
            "long and short qualified on the same bar; no lock established.",
            sc.FormatDateTimeMS(timestamp).GetChars(),
            sc.Close[index], areaName);
        sc.AddMessageToLog(msg, 0);
    }
    else if (qualifyingLongBreak)
    {
        longSetupLocked = 1;
        SCString msg;
        msg.Format("V2 SETUP LOCKED: LONG %s structure qualification "
            "time=%s price=%f",
            areaName,
            sc.FormatDateTimeMS(timestamp).GetChars(),
            sc.Close[index]);
        sc.AddMessageToLog(msg, 0);
    }
    else
    {
        shortSetupLocked = 1;
        SCString msg;
        msg.Format("V2 SETUP LOCKED: SHORT %s structure qualification "
            "time=%s price=%f",
            areaName,
            sc.FormatDateTimeMS(timestamp).GetChars(),
            sc.Close[index]);
        sc.AddMessageToLog(msg, 0);
    }
}


// =============================================================================
// STRUCTURE BREAK DIAGNOSTICS
// =============================================================================

if (debug)
{
    SCString structureMsg;

    structureMsg.Format(
        "V2 AREA/STRUCTURE: "
        "PVAH=%d PVAL=%d WDVAH=%d WDVAL=%d "
        "3MHigh=%f 3MLow=%f "
        "BreakLong=%d BreakShort=%d "
        "PVALong=%d PVAShort=%d "
        "WDVALong=%d WDVAShort=%d "
        "LSetup=%d SSetup=%d",
        nearPVAH ? 1 : 0,
        nearPVAL ? 1 : 0,
        nearWDVAH ? 1 : 0,
        nearWDVAL ? 1 : 0,
        last3MSwingHigh,
        last3MSwingLow,
        structureBreakLong ? 1 : 0,
        structureBreakShort ? 1 : 0,
        pvaLongStructureBreak ? 1 : 0,
        pvaShortStructureBreak ? 1 : 0,
        wdvaLongStructureBreak ? 1 : 0,
        wdvaShortStructureBreak ? 1 : 0,
        longSetupLocked, shortSetupLocked);

    sc.AddMessageToLog(structureMsg, 0);
}


    RunAcceptanceEngine(sc, index, timestamp, snapshot, debug);

const MarketStructureContext structure =
    RunMarketStructureEngine(sc, timestamp, debug);
    const AcceptanceMetrics acceptance =
        RunMarketStateEngine(sc, index, debug);
    (void)acceptance;  // status display only — not gating OR engine per V2 spec

    RunOpenRangeEngine(sc, index, timestamp, snapshot, structure, debug);
    }

} // namespace SashiV2

// =============================================================================
// ACSIL STUDY ENTRY POINT
// DLL: "Sashi Trading Systems V2 Research"
// Function: scsf_SashiV2Research  (distinct from V1 scsf_SashiOpeningRangePhase2)
// =============================================================================
SCSFExport scsf_SashiV2Research(SCStudyInterfaceRef sc)
{
    using namespace SashiV2;

    if (sc.SetDefaults)
    {
        sc.GraphName        = "Sashi V2 Research";
        sc.StudyDescription =
            "V2 RESEARCH: Modular OR/WDVA signal framework. "
            "No live orders. Research candidates logged to message log only.";
        sc.AutoLoop                        = 0;
        sc.CalculationPrecedence           = LOW_PREC_LEVEL;
        sc.SupportAttachedOrdersForTrading = false;
        sc.MaintainTradeStatisticsAndTradesData = false;
        sc.AllowOnlyOneTradePerBar         = false;
        sc.MaximumPositionAllowed          = 0;

        sc.Input[IN_ENABLED].Name = "Enabled";
        sc.Input[IN_ENABLED].SetYesNo(false);

        sc.Input[IN_STOP_TICKS].Name = "Stop Size (ticks, 1R) [reference only]";
        sc.Input[IN_STOP_TICKS].SetInt(20);
        sc.Input[IN_STOP_TICKS].SetIntLimits(1, 1000);

        sc.Input[IN_TARGET_R].Name = "Target (R) [reference only]";
        sc.Input[IN_TARGET_R].SetFloat(2.0f);
        sc.Input[IN_TARGET_R].SetFloatLimits(0.1f, 20.0f);

        sc.Input[IN_DAILY_LOSS_R].Name = "Daily Loss Limit (R) [reference only]";
        sc.Input[IN_DAILY_LOSS_R].SetFloat(3.0f);

        sc.Input[IN_CD_REFERENCE].Name =
            "ETH 1500V Cumulative Delta: Chart / Study / Subgraph";
        sc.Input[IN_CD_REFERENCE].SetChartStudySubgraphValues(1, 1, 0);

        sc.Input[IN_CD_FULL_THRESHOLD].Name = "Full Trade CD Threshold";
        sc.Input[IN_CD_FULL_THRESHOLD].SetFloat(4000.0f);

        sc.Input[IN_CD_MODE].Name = "CD Qualification";
        sc.Input[IN_CD_MODE].SetCustomInputStrings("Full;Scalp");
        sc.Input[IN_CD_MODE].SetCustomInputIndex(0);

        sc.Input[IN_OR_HIGH_REFERENCE].Name = "OR High Source";
        sc.Input[IN_OR_HIGH_REFERENCE].SetChartStudySubgraphValues(1, 1, 0);

        sc.Input[IN_OR_LOW_REFERENCE].Name = "OR Low Source";
        sc.Input[IN_OR_LOW_REFERENCE].SetChartStudySubgraphValues(1, 1, 0);

        sc.Input[IN_PULLBACK_TOLERANCE_TICKS].Name = "Pullback Tolerance (ticks)";
        sc.Input[IN_PULLBACK_TOLERANCE_TICKS].SetInt(5);
        sc.Input[IN_PULLBACK_TOLERANCE_TICKS].SetIntLimits(0, 100);

        sc.Input[IN_DEPARTURE_TOLERANCE_TICKS].Name =
            "Required Departure Beyond OR (ticks)";
        sc.Input[IN_DEPARTURE_TOLERANCE_TICKS].SetInt(1);
        sc.Input[IN_DEPARTURE_TOLERANCE_TICKS].SetIntLimits(0, 100);

        sc.Input[IN_MAXIMUM_ATTEMPTS].Name = "Maximum Pullback Attempts per OR Side";
        sc.Input[IN_MAXIMUM_ATTEMPTS].SetInt(1);
        sc.Input[IN_MAXIMUM_ATTEMPTS].SetIntLimits(1, 3);

        sc.Input[IN_SWING_HIGH_REFERENCE].Name = "3-Minute Swing High (SG1)";
        sc.Input[IN_SWING_HIGH_REFERENCE].SetChartStudySubgraphValues(1, 1, 0);

        sc.Input[IN_SWING_LOW_REFERENCE].Name = "3-Minute Swing Low (SG2)";
        sc.Input[IN_SWING_LOW_REFERENCE].SetChartStudySubgraphValues(1, 1, 1);

        sc.Input[IN_PVAH_REFERENCE].Name =
            "PVAH Reference";
        sc.Input[IN_PVAH_REFERENCE].SetChartStudySubgraphValues(1, 1, 0);

        sc.Input[IN_PVAL_REFERENCE].Name =
            "PVAL Reference";
        sc.Input[IN_PVAL_REFERENCE].SetChartStudySubgraphValues(1, 1, 0);

        sc.Input[IN_WDVAH_REFERENCE].Name =
            "WDVAH Source (locked once per day)";
        sc.Input[IN_WDVAH_REFERENCE].SetChartStudySubgraphValues(1, 1, 0);

        sc.Input[IN_WDVAL_REFERENCE].Name =
            "WDVAL Source (locked once per day)";
        sc.Input[IN_WDVAL_REFERENCE].SetChartStudySubgraphValues(1, 1, 0);

        sc.Input[IN_PVA_AREA_TOLERANCE_TICKS].Name =
            "PVA Area Tolerance (ticks)";
        sc.Input[IN_PVA_AREA_TOLERANCE_TICKS].SetInt(12);
        sc.Input[IN_PVA_AREA_TOLERANCE_TICKS].SetIntLimits(0, 100);

        sc.Input[IN_WDVA_AREA_TOLERANCE_TICKS].Name =
            "WDVA Area Tolerance (ticks)";
        sc.Input[IN_WDVA_AREA_TOLERANCE_TICKS].SetInt(12);
        sc.Input[IN_WDVA_AREA_TOLERANCE_TICKS].SetIntLimits(0, 100);

        sc.Input[IN_DEBUG].Name = "Debug Diagnostics";
        sc.Input[IN_DEBUG].SetYesNo(false);

        sc.Input[IN_MDVAH_REFERENCE].Name = "MDVAH Reference (placeholder)";
        sc.Input[IN_MDVAH_REFERENCE].SetChartStudySubgraphValues(0, 0, 0);
        sc.Input[IN_MDVAL_REFERENCE].Name = "MDVAL Reference (placeholder)";
        sc.Input[IN_MDVAL_REFERENCE].SetChartStudySubgraphValues(0, 0, 0);
        sc.Input[IN_QDVAH_REFERENCE].Name = "QDVAH Reference (placeholder)";
        sc.Input[IN_QDVAH_REFERENCE].SetChartStudySubgraphValues(0, 0, 0);
        sc.Input[IN_QDVAL_REFERENCE].Name = "QDVAL Reference (placeholder)";
        sc.Input[IN_QDVAL_REFERENCE].SetChartStudySubgraphValues(0, 0, 0);
        sc.Input[IN_YDVAH_REFERENCE].Name = "YDVAH Reference (placeholder)";
        sc.Input[IN_YDVAH_REFERENCE].SetChartStudySubgraphValues(0, 0, 0);
        sc.Input[IN_YDVAL_REFERENCE].Name = "YDVAL Reference (placeholder)";
        sc.Input[IN_YDVAL_REFERENCE].SetChartStudySubgraphValues(0, 0, 0);

        sc.Input[IN_IMBALANCE_RHYTHM_THRESHOLD].Name =
            "Imbalance Rhythm Threshold (%)";
        sc.Input[IN_IMBALANCE_RHYTHM_THRESHOLD].SetInt(60);
        sc.Input[IN_IMBALANCE_RHYTHM_THRESHOLD].SetIntLimits(1, 200);

        sc.Input[IN_IMBALANCE_PULLBACK_THRESHOLD].Name =
            "Imbalance Pullback Threshold (%)";
        sc.Input[IN_IMBALANCE_PULLBACK_THRESHOLD].SetInt(60);
        sc.Input[IN_IMBALANCE_PULLBACK_THRESHOLD].SetIntLimits(1, 200);

        sc.Input[IN_IMBALANCE_TIME_MULTIPLIER].Name =
            "Imbalance Time Multiplier";
        sc.Input[IN_IMBALANCE_TIME_MULTIPLIER].SetFloat(2.0f);
        sc.Input[IN_IMBALANCE_TIME_MULTIPLIER].SetFloatLimits(0.1f, 20.0f);

        // Acceptance Engine research subgraphs
        sc.Subgraph[SG_SHIFT_BAL_TO_IMBAL].Name = "Fresh Balance->Imbalance";
        sc.Subgraph[SG_SHIFT_BAL_TO_IMBAL].DrawStyle = DRAWSTYLE_DIAMOND;
        sc.Subgraph[SG_SHIFT_BAL_TO_IMBAL].PrimaryColor = RGB(255, 0, 0);
        sc.Subgraph[SG_SHIFT_BAL_TO_IMBAL].LineWidth = 3;
        sc.Subgraph[SG_SHIFT_BAL_TO_IMBAL].DrawZeros = false;

        sc.Subgraph[SG_SHIFT_IMBAL_TO_BAL].Name = "Fresh Imbalance->Balance";
        sc.Subgraph[SG_SHIFT_IMBAL_TO_BAL].DrawStyle = DRAWSTYLE_DIAMOND;
        sc.Subgraph[SG_SHIFT_IMBAL_TO_BAL].PrimaryColor = RGB(0, 200, 0);
        sc.Subgraph[SG_SHIFT_IMBAL_TO_BAL].LineWidth = 3;
        sc.Subgraph[SG_SHIFT_IMBAL_TO_BAL].DrawZeros = false;

        sc.Subgraph[SG_PRICE_ACCEPT].Name = "Price Acceptance";
        sc.Subgraph[SG_PRICE_ACCEPT].DrawStyle = DRAWSTYLE_POINT;
        sc.Subgraph[SG_PRICE_ACCEPT].PrimaryColor = RGB(255, 165, 0);
        sc.Subgraph[SG_PRICE_ACCEPT].LineWidth = 3;
        sc.Subgraph[SG_PRICE_ACCEPT].DrawZeros = false;

        sc.Subgraph[SG_TIME_ACCEPT].Name = "Time Acceptance";
        sc.Subgraph[SG_TIME_ACCEPT].DrawStyle = DRAWSTYLE_POINT;
        sc.Subgraph[SG_TIME_ACCEPT].PrimaryColor = RGB(0, 128, 255);
        sc.Subgraph[SG_TIME_ACCEPT].LineWidth = 3;
        sc.Subgraph[SG_TIME_ACCEPT].DrawZeros = false;

        sc.Subgraph[SG_MARKET_STATE].Name = "Market State";
        sc.Subgraph[SG_MARKET_STATE].DrawStyle = DRAWSTYLE_LINE;
        sc.Subgraph[SG_MARKET_STATE].PrimaryColor = RGB(180, 180, 180);
        sc.Subgraph[SG_MARKET_STATE].DrawZeros = false;

        sc.Subgraph[SG_HUNT_STATE].Name = "Hunting State";
        sc.Subgraph[SG_HUNT_STATE].DrawStyle = DRAWSTYLE_LINE;
        sc.Subgraph[SG_HUNT_STATE].PrimaryColor = RGB(255, 255, 0);
        sc.Subgraph[SG_HUNT_STATE].DrawZeros = true;

        sc.Subgraph[SG_STATE_BAL_TO_IMBAL].Name = "State (Shifted Imbalance)";
        sc.Subgraph[SG_STATE_BAL_TO_IMBAL].DrawStyle = DRAWSTYLE_IGNORE;
        sc.Subgraph[SG_STATE_BAL_TO_IMBAL].DrawZeros = false;

        sc.Subgraph[SG_STATE_IMBAL_TO_BAL].Name = "State (Shifted Balance)";
        sc.Subgraph[SG_STATE_IMBAL_TO_BAL].DrawStyle = DRAWSTYLE_IGNORE;
        sc.Subgraph[SG_STATE_IMBAL_TO_BAL].DrawZeros = false;

        return;
    }

    if (!sc.Input[IN_ENABLED].GetYesNo())
        return;

    const bool debug = sc.Input[IN_DEBUG].GetYesNo();

    for (int index = sc.UpdateStartIndex; index < sc.ArraySize; ++index)
    {
        sc.Index = index;
        EvaluateBar(sc, index, debug);
    }
}