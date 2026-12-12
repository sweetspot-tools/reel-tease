#pragma once

// The logic behind the Prepare panel, with no UI: evidence in, proposals out, what the user accepted written to the
// project (one undo step per action). Proposals never overwrite accepted settings; the user's own edits survive
// "Apply All" and regeneration; a predicted digital clip blocks playback until the user records an override.

#include <atomic>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "PreparationEngine.h"
#include "ProjectController.h"

namespace reeltease::preparation
{
// A calibration reference can be present but out of date (the interface, deck or cassette changed since).
struct CalibrationInput
{
    CalibrationReference reference;
    bool stale = false;
};

struct TrackStatus
{
    TrackId id;
    std::string label;        // "READY" / "ADAPT" / "FINISH" / "WARNING" / "NOT ANALYSED" / "STALE"; text as well as colour
    PreparationClass classification = PreparationClass::Warning;
    bool analysed = false;
    bool stale = false;
    bool hasProposal = false;
    bool accepted = false;
    bool userEdited = false;  // accepted settings were set by hand
    double lufs = 0.0;
    double gainDb = 0.0;      // accepted gain if accepted, else the proposed one
    double predictedPeakDb = 0.0;
    bool calibrationKnown = false;
    std::optional<double> marginDb; // ceiling minus predicted peak, only with a valid calibration
    std::vector<std::string> reasons;
};

struct PlaybackBlock
{
    TrackId id;
    std::string reason;
};

class PrepareController
{
public:
    explicit PrepareController(ProjectController& project);

    // --- analysis. A token identifies one run; cancelling or starting another makes earlier results obsolete.
    int beginAnalysis();
    void cancelAnalysis() noexcept;
    bool analysing() const noexcept { return running; }
    // False (ignored) when the run was cancelled or superseded.
    bool deliver(int token, PreparationEvidence evidence);
    void finishAnalysis(int token);
    std::size_t analysedCount() const noexcept { return evidence_.size(); }

    // --- inputs of the recommendation
    void setStrength(Strength s) { strength_ = s; }
    Strength strength() const noexcept { return strength_; }
    void setCalibration(std::optional<CalibrationInput> c) { calibration_ = std::move(c); }

    // --- proposals. Regenerating replaces proposals only.
    void prepareAll();
    const std::vector<std::string>& notes() const noexcept { return notes_; }

    // --- what the user accepts. Every call is one undo step on the project.
    struct ApplyResult
    {
        int applied = 0;
        int keptUserEdits = 0;  // tracks the user had set by hand, left alone
        int skippedWarnings = 0;
    };
    ApplyResult applyAll();
    bool applyTo(TrackId id);                              // this track's proposal
    bool override_(TrackId id, PreparationSettings s);     // the user's own settings
    bool clear(TrackId id);                                // no preparation for this track
    bool allowClipping(TrackId id, bool allowed);          // the recorded override

    // --- reading
    TrackStatus status(TrackId id) const;
    std::vector<TrackStatus> statuses() const;             // side A, side B, unplaced, in order
    PreparationState stateOf(TrackId id) const;
    std::optional<PreparationEvidence> evidenceFor(TrackId id) const;
    // Tracks whose playback is blocked by an unresolved digital clip.
    std::vector<PlaybackBlock> playbackBlocks() const;
    // Calibration summary line for the UI: says so when analog capacity is unknown or stale.
    std::string calibrationText() const;

private:
    std::vector<EngineInput> inputsFor(const std::vector<Track>& tracks) const;
    const Track* find(TrackId id) const;

    ProjectController& project_;
    std::map<std::uint64_t, PreparationEvidence> evidence_;
    std::map<std::uint64_t, PreparationProposal> proposals_;
    std::vector<std::string> notes_;
    std::optional<CalibrationInput> calibration_;
    Strength strength_ = Strength::Normal;
    int generation_ = 0;
    bool running = false;
};
} // namespace reeltease::preparation
