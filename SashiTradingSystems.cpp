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
    IN_PVAH_REFERENCE,              // 14 placeholder
    IN_PVAL_REFERENCE,              // 15 placeholder
    IN_WDVAH_REFERENCE,             // 16 placeholder
    IN_WDVAL_REFERENCE,   
    // AREA TOLERANCES
    IN_PVA_AREA_TOLERANCE_TICKS,
    IN_WDVA_AREA_TOLERANCE_TICKS,          
    IN_DEBUG                        // 18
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
    PK_WDVA_SIGNAL_LOGGED
    PK_WDVA_LOCKED
    PK_LOCKED_WDVAH,
    PK_LOCKED_WDVAL
};

enum FloatPersistentKey
{
    PFK_LAST_SWING_HIGH = 101,
    PFK_LAST_SWING_LOW,
    PFK_HIGHEST_CONFIRMED_HIGH,
    PFK_LOWEST_CONFIRMED_LOW,
    PFK_PROTECTED_HL,
    PFK_PROTECTED_LH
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
    // V2 additions (wired; logic UNRESOLVED)
    TimedValue WDVAH;
    TimedValue WDVAL;
    TimedValue PVAH;
    TimedValue PVAL;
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
        AcceptanceStatus = "UNRESOLVED: MarketStateEngine acceptance rule not yet defined.";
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

// =============================================================================
// MODULE: MARKET STATE ENGINE — UNRESOLVED
// =============================================================================
static AcceptanceMetrics RunMarketStateEngine(SCStudyInterfaceRef sc,
    const SCDateTime& /*timestamp*/,
    const MarketStructureContext& /*structure*/,
    bool debug)
{
    AcceptanceMetrics metrics;
    Debug(sc, debug,
        "V2 STATE: UNRESOLVED — MarketStateEngine gate blocked; acceptance rule not defined.");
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

    // WDVA co-qualification: UNRESOLVED — gate permanently blocked
    const bool wdvaLong  = false;
    const bool wdvaShort = false;

    const bool longCand  = longPullback  && longCD  && structure.TrendDirection > 0 && longValid;
    const bool shortCand = shortPullback && shortCD && structure.TrendDirection < 0 && shortValid;

    SCString evalMsg;
    evalMsg.Format(
        "V2 OR EVAL: time=%s ORH=%f ORL=%f px=%f CD=%f pCD=%f slope=%f "
        "mode=%s lCD=%d sCD=%d trend=%d hCls=%s lCls=%s "
        "lAttempts=%d sAttempts=%d lCand=%d sCand=%d wdvaGate=UNRESOLVED",
        sc.FormatDateTimeMS(timestamp).GetChars(),
        snapshot.ORHigh.Value, snapshot.ORLow.Value, price,
        snapshot.CD.Value, snapshot.PreviousCD.Value, slope,
        fullTrade ? "Full" : "Scalp",
        longCD ? 1 : 0, shortCD ? 1 : 0, structure.TrendDirection,
        SwingClassName(structure.LastSwingHighClass),
        SwingClassName(structure.LastSwingLowClass),
        sc.GetPersistentInt(PK_LONG_ATTEMPTS),
        sc.GetPersistentInt(PK_SHORT_ATTEMPTS),
        longCand ? 1 : 0, shortCand ? 1 : 0);
    Debug(sc, debug, evalMsg);

    if (longCand && !wdvaLong)
    {
        sc.GetPersistentInt(PK_LONG_CANDIDATE_LOGGED) = 1;
        SCString msg;
        msg.Format("V2 OR CANDIDATE LONG [BLOCKED wdvaGate=UNRESOLVED]: "
            "price=%f ORH=%f CD=%f trend=%d",
            price, snapshot.ORHigh.Value, snapshot.CD.Value, structure.TrendDirection);
        sc.AddMessageToLog(msg, 0);
    }
    else if (shortCand && !wdvaShort)
    {
        sc.GetPersistentInt(PK_SHORT_CANDIDATE_LOGGED) = 1;
        SCString msg;
        msg.Format("V2 OR CANDIDATE SHORT [BLOCKED wdvaGate=UNRESOLVED]: "
            "price=%f ORL=%f CD=%f trend=%d",
            price, snapshot.ORLow.Value, snapshot.CD.Value, structure.TrendDirection);
        sc.AddMessageToLog(msg, 0);
    }
}

// =============================================================================
// MODULE: WDVA ENGINE — UNRESOLVED
// =============================================================================
static void RunWdvaEngine(SCStudyInterfaceRef sc, const SCDateTime& /*timestamp*/,
    const Snapshot& snapshot, bool debug)
{
    // UNRESOLVED: WDVA signal logic not defined.
    if (debug)
    {
        SCString msg;
        msg.Format("V2 WDVA ENGINE: UNRESOLVED — "
            "WDVAH valid=%d(%f) WDVAL valid=%d(%f)",
            snapshot.WDVAH.Valid ? 1 : 0, snapshot.WDVAH.Value,
            snapshot.WDVAL.Valid ? 1 : 0, snapshot.WDVAL.Value);
        sc.AddMessageToLog(msg, 0);
    }
}

// =============================================================================
// MODULE: CONFLUENCE GATE — UNRESOLVED
// =============================================================================
static bool RunConfluenceGate(SCStudyInterfaceRef sc,
    const char* signalSource, bool debug)
{
    SCString msg;
    msg.Format("V2 GATE: BLOCKED — %s confluence rule UNRESOLVED.", signalSource);
    Debug(sc, debug, msg);
    return false;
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
    SCString msg;
    msg.Format("V2 DATA CHECK: time=%s %s %s %s %s %s %s %s %s",
        sc.FormatDateTimeMS(t).GetChars(),
        FormatReferenceDiagnostic("CD",      cdD).GetChars(),
        FormatReferenceDiagnostic("CD_PREV", prevD).GetChars(),
        FormatReferenceDiagnostic("ORH",     orhD).GetChars(),
        FormatReferenceDiagnostic("ORL",     orlD).GetChars(),
        FormatReferenceDiagnostic("3M_SG1",  sg1D).GetChars(),
        FormatReferenceDiagnostic("3M_SG2",  sg2D).GetChars(),
        FormatReferenceDiagnostic("WDVAH",   wdvahD).GetChars(),
        FormatReferenceDiagnostic("WDVAL",   wdvalD).GetChars());
    sc.AddMessageToLog(msg, 0);
}

// =============================================================================
// MODULE: WDVA LOCK ENGINE
// =============================================================================

static void RunWdvaLockEngine(
    SCStudyInterfaceRef* sc,
    const SCDateTime& timestamp,
    const Snapshot& snapshot,
    bool* debug)
{
    if (sc->GetPersistentInt(PK_WDVA_LOCKED))
        return;

    const int hour = timestamp.GetHour();
    const int minute = timestamp.GetMinute();

    // Lock WDVA at 09:25.
    if (hour < 9 || (hour == 9 && minute < 25))
        return;

    if (!snapshot.WDVAH.Valid || !snapshot.WDVAL.Valid)
        return;

    sc->GetPersistentFloat(PK_LOCKED_WDVAH) =
        static_cast<float>(snapshot.WDVAH.Value);

    sc->GetPersistentFloat(PK_LOCKED_WDVAL) =
        static_cast<float>(snapshot.WDVAL.Value);

    sc->GetPersistentInt(PK_WDVA_LOCKED) = 1;

    if (debug)
    {
        SCString msg;
        msg.Format(
            "V2 WDVA LOCKED: time=%s WDVAH=%f WDVAL=%f",
            sc->FormatDateTimeMS(timestamp).GetChars(),
            snapshot.WDVAH.Value,
            snapshot.WDVAL.Value);

        sc->AddMessageToLog(msg, 0);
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

    const int tradingDay = sc->GetTradingDayDate(timestamp);

if (sc->GetPersistentInt(PK_TRADING_DAY) != tradingDay)
{
    ResetDailyState(sc, tradingDay);

    sc->GetPersistentInt(PK_WDVA_LOCKED) = 0;
    sc->GetPersistentFloat(PK_LOCKED_WDVAH) = 0.0f;
    sc->GetPersistentFloat(PK_LOCKED_WDVAL) = 0.0f;
}

LogDataCheck(sc, index, debug);

const Snapshot snapshot = LoadSnapshot(sc, timestamp);

RunWdvaLockEngine(sc, timestamp, snapshot, debug);
    // =============================================================================
// AREA DETECTION — PVA / WDVA
// =============================================================================

const int pvaToleranceTicks =
sc->Input[IN_PVA_AREA_TOLERANCE_TICKS].GetInt();

const int wdvaToleranceTicks =
sc->Input[IN_WDVA_AREA_TOLERANCE_TICKS].GetInt();

const bool nearPVAH =
snapshot.PVAH.Valid &&
IsNear(
    sc->Close[index],
    snapshot.PVAH.Value,
    pvaToleranceTicks,
    sc->TickSize);

const bool nearPVAL =
snapshot.PVAL.Valid &&
IsNear(
    sc->Close[index],
    snapshot.PVAL.Value,
    pvaToleranceTicks,
    sc->TickSize);

    const bool wdvaLocked =
    sc->GetPersistentInt(PK_WDVA_LOCKED) != 0;

const double lockedWDVAH =
    sc->GetPersistentFloat(PK_LOCKED_WDVAH);

const double lockedWDVAL =
    sc->GetPersistentFloat(PK_LOCKED_WDVAL);

// =============================================================================
// AREA DETECTION — PVA / WDVA
// =============================================================================

const int pvaToleranceTicks =
    sc->Input[IN_PVA_AREA_TOLERANCE_TICKS].GetInt();

const int wdvaToleranceTicks =
    sc->Input[IN_WDVA_AREA_TOLERANCE_TICKS].GetInt();

const bool nearPVAH =
    snapshot.PVAH.Valid &&
    IsNear(
        sc->Close[index],
        snapshot.PVAH.Value,
        pvaToleranceTicks,
        sc->TickSize);

const bool nearPVAL =
    snapshot.PVAL.Valid &&
    IsNear(
        sc->Close[index],
        snapshot.PVAL.Value,
        pvaToleranceTicks,
        sc->TickSize);

const bool wdvaLocked =
    sc->GetPersistentInt(PK_WDVA_LOCKED) != 0;

const double lockedWDVAH =
    sc->GetPersistentFloat(PK_LOCKED_WDVAH);

const double lockedWDVAL =
    sc->GetPersistentFloat(PK_LOCKED_WDVAL);

const bool nearWDVAH =
    wdvaLocked &&
    IsNear(
        sc->Close[index],
        lockedWDVAH,
        wdvaToleranceTicks,
        sc->TickSize);

const bool nearWDVAL =
    wdvaLocked &&
    IsNear(
        sc->Close[index],
        lockedWDVAL,
        wdvaToleranceTicks,
        sc->TickSize);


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
    sc->GetPersistentFloat(PFK_LAST_SWING_HIGH);

const double last3MSwingLow =
    sc->GetPersistentFloat(PFK_LAST_SWING_LOW);

const bool valid3MSwingHigh =
    last3MSwingHigh > 0.0;

const bool valid3MSwingLow =
    last3MSwingLow > 0.0;

const bool structureBreakLong =
    valid3MSwingHigh &&
    sc->High[index] > last3MSwingHigh;

const bool structureBreakShort =
    valid3MSwingLow &&
    sc->Low[index] < last3MSwingLow;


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
        "WDVALong=%d WDVAShort=%d",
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
        wdvaShortStructureBreak ? 1 : 0);

    sc->AddMessageToLog(structureMsg, 0);
}


const MarketStructureContext structure =
    RunMarketStructureEngine(sc, timestamp, debug);
    const AcceptanceMetrics acceptance =
        RunMarketStateEngine(sc, timestamp, structure, debug);
    (void)acceptance;  // UNRESOLVED — not gating OR engine yet per V2 spec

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
            "Developing WDVAH)";
        sc.Input[IN_WDVAH_REFERENCE].SetChartStudySubgraphValues(1, 1, 0);

        sc.Input[IN_WDVAL_REFERENCE].Name =
            "Developing WDVAL)";
        sc.Input[IN_WDVAL_REFERENCE].SetChartStudySubgraphValues(1, 1, 0);

        sc.Input[IN_DEBUG].Name = "Debug Diagnostics";
        sc.Input[IN_DEBUG].SetYesNo(false);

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
