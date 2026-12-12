#pragma once

// The guided calibration, with no UI: the steps, what each one tells the user, and the audio hook that emits the test
// signals and captures the return. A wizard window drives it and shows what it says; the tests drive it directly.
//
// Safety, by construction: nothing is emitted before the routing passed the safety checks and the user pressed Start;
// the first quiet probe is checked for a feedback loop before stronger tones; stronger tones wait for an explicit
// confirmation; cancel, a lost device or an unsafe probe silence the output at once; input is never copied to the output.
//
// Threads: every method except process() runs on the message thread; process() is the audio callback and does no
// allocation or locking. They meet through atomics and buffers sized before a run starts.

#include <atomic>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "CalibrationProtocol.h"
#include "InterfaceLoopback.h"
#include "MeasurementStore.h"
#include "QuickCheck.h"
#include "SessionLog.h"
#include "RecommendationEngine.h"
#include "ThreeHeadSession.h"
#include "TwoHeadSession.h"

namespace reeltease::calibration
{
enum class WizardStep
{
    Presets,        // choose the interface, deck and cassette
    Routing,        // which device and channels; input monitoring must be off
    InterfaceCheck, // the interface alone, output cabled straight to input
    ConnectDeck,    // the cable change: now through the deck
    Alignment,      // optional: one guided 0 VU alignment
    Measure,        // three-head: send and return live. Two-head: send to be recorded on the deck
    TapeRewind,     // two-head: stop, rewind
    TapePlayback,   // two-head: capture the tape playing back
    Analysing,
    Result,
    Failed,
    Cancelled,
    Done
};

const char* toString(WizardStep s) noexcept;

struct Instruction
{
    std::string title;
    std::string text;       // plain language: what to connect, press or expect
    std::string nextLabel;  // empty when the step advances by itself
    bool canBack = false;
    bool canNext = false;
    bool canCancel = true;
    bool needsStrongerConfirmation = false; // the run is paused before stronger tones
    bool emitting = false;
};

struct WizardOptions
{
    std::string today;           // YYYY-MM-DD, for the record
    double sampleRate = 48000.0;
    double maxPlaybackSeconds = 180.0; // two-head playback capture limit
    // Quick check: set the calibration in use and the chain selected now; the wizard then skips straight to a short,
    // quiet run and compares it with that calibration instead of measuring a new one.
    std::optional<MeasurementRecord> reference;
    presets::PresetSelection current;
    bool asyncAnalysis = false;        // analyse on a worker thread (the window does); tests analyse inside poll()
};

class CalibrationWizardController
{
public:
    explicit CalibrationWizardController(WizardOptions options = {});

    // ---- message thread ---------------------------------------------------------------------------------------------
    WizardStep step() const noexcept { return step_; }
    Instruction instruction() const;
    const std::string& message() const noexcept { return message_; } // last problem or outcome, plain language

    void setSelection(presets::PresetSelection s) { selection_ = std::move(s); }
    const presets::PresetSelection& selection() const noexcept { return selection_; }
    void setRouting(RoutingPlan r) { routing_ = std::move(r); }
    const RoutingPlan& routing() const noexcept { return routing_; }
    void setSampleRate(double rate); // only before a run starts
    bool quickMode() const noexcept { return options_.reference.has_value(); }
    bool twoHead() const noexcept
    {
        return quickMode() ? options_.reference->flow == DeckFlow::TwoHead : selection_.deck && selection_.deck->heads == presets::HeadConfig::TwoHead;
    }

    bool next();            // advance when the step's conditions are met; false (with message()) otherwise
    bool back();            // to the previous instruction step; refused while anything is emitting
    void cancel();          // ends the run at once and silences the output; no record is stored
    void deviceLost();      // the device went away
    bool confirmStart();    // the user has connected everything and starts the run of this step
    bool confirmStronger(); // the user agrees to the stronger tones ahead
    bool playAlignmentTone();   // starts the steady alignment tone; asks for the confirmation it is above the quiet range
    bool confirmZeroVu();       // "the deck reads 0 VU now": records the level, stops the tone
    bool skipAlignment();
    bool finishCapture();       // two-head: the tape has played back; analyse it
    // Message-thread tick: probe check, run completion, analysis. Call from a timer; tests call it between blocks.
    void poll();

    double progress() const noexcept;
    std::optional<std::string> currentSegmentLabel() const;

    // The result, once step() == Result.
    const std::optional<MeasurementRecord>& record() const noexcept { return record_; }
    const std::optional<LevelRecommendation>& recommendation() const noexcept { return recommendation_; }
    const std::optional<LoopbackResult>& interfaceResult() const noexcept { return interface_; }
    const std::optional<ThreeHeadVerdict>& verdict() const noexcept { return verdict_; }
    // What an interrupted run would be recorded as. Never stored.
    std::optional<MeasurementRecord> interruptedRecord() const;

    // Quick check results. The check is always logged; going ahead against a failed one is logged too, as such.
    const std::optional<QuickCheckResult>& quickResult() const noexcept { return quickResult_; }
    bool finishQuick(SessionLog& log, const std::string& project);      // the check passed or the user closes it
    bool proceedAnyway(SessionLog& log, const std::string& project);   // only when it did not pass

    // Keep the result: stored in `store` (and, if given, handed to `embed` for the project). Done afterwards.
    bool accept(MeasurementStore& store);
    void discard();

    // ---- audio thread -----------------------------------------------------------------------------------------------
    void process(const float* inLeft, const float* inRight, float* outLeft, float* outRight, int frames) noexcept;

private:
    enum class Phase : int { Idle, Running, Waiting, Finished };
    enum class Run : int { None, Interface, Measure, Playback, Alignment };

    void startRun(Run what);
    void finishRun();
    void fail(const std::string& why);
    void analyse();
    RunInfo runInfo(double speedError, bool clipped) const;
    void prepareCapture(std::int64_t frames);

    WizardOptions options_;
    presets::PresetSelection selection_;
    RoutingPlan routing_;
    WizardStep step_ = WizardStep::Presets;
    std::string message_;

    // Prepared on the message thread before Phase::Running, touched by the audio thread while it runs.
    std::unique_ptr<CalibrationProtocol> protocol_;
    CalibrationSequence sequence_;     // the full measurement
    CalibrationSequence quick_;        // the interface check
    std::vector<float> capL_, capR_;
    std::atomic<std::int64_t> captured_ { 0 };
    std::atomic<int> phase_ { static_cast<int>(Phase::Idle) };
    std::atomic<int> run_ { static_cast<int>(Run::None) };
    std::atomic<bool> cancelRequested_ { false };
    std::atomic<bool> deviceLostRequested_ { false };
    std::atomic<bool> strongerRequested_ { false };
    std::atomic<int> probeVerdict_ { -1 };        // posted by poll(), applied by process()
    std::atomic<bool> toneOn_ { false };
    std::atomic<bool> awaiting_ { false };            // the run is paused before stronger tones
    std::atomic<std::int64_t> position_ { 0 };         // frames of the sequence emitted so far
    std::int64_t tailFrames_ = 0;                      // audio thread: capture left after the sequence ended
    std::atomic<std::int64_t> tonePhase_ { 0 };
    std::atomic<float> toneGain_ { 0.0f };
    std::int64_t toneFrames_ = 0;

    bool probeChecked_ = false;
    std::optional<double> zeroVuDbfs_;
    bool alignmentToneConfirmed_ = false;
    std::optional<LoopbackResult> interface_;
    std::optional<ThreeHeadVerdict> verdict_;
    std::optional<MeasurementRecord> record_;
    std::optional<LevelRecommendation> recommendation_;
    std::optional<QuickCheckResult> quickResult_;
    std::optional<MeasurementRecord> interrupted_;
    double speedErrorPercent_ = 0.0;
    struct Outcome
    {
        ThreeHeadVerdict verdict;
        std::optional<Recognition> recognition;
        double speedErrorPercent = 0.0;
        bool clipped = false;
        std::optional<QuickCheckResult> quick;
    };
    Outcome analyseCapture(std::vector<float> left, std::vector<float> right, bool twoHead) const;
    void applyOutcome(Outcome o);
    std::future<Outcome> analysis_;
    bool analysing_ = false;
};

inline constexpr double kAlignmentToneDbfs = -24.0;
} // namespace reeltease::calibration
