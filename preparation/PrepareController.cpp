#include "PrepareController.h"

#include <cmath>
#include <cstdio>

namespace reeltease::preparation
{
namespace
{
std::string upper(PreparationClass c)
{
    switch (c)
    {
        case PreparationClass::Ready: return "READY";
        case PreparationClass::Adapt: return "ADAPT";
        case PreparationClass::Finish: return "FINISH";
        case PreparationClass::Warning: return "WARNING";
    }
    return "WARNING";
}
} // namespace

PrepareController::PrepareController(ProjectController& p) : project_(p) {}

int PrepareController::beginAnalysis()
{
    running = true;
    return ++generation_;
}

void PrepareController::cancelAnalysis() noexcept
{
    ++generation_; // anything still in flight is now ignored
    running = false;
}

bool PrepareController::deliver(int token, PreparationEvidence e)
{
    if (token != generation_)
        return false;
    evidence_[e.id.value] = std::move(e);
    return true;
}

void PrepareController::finishAnalysis(int token)
{
    if (token == generation_)
        running = false;
}

const Track* PrepareController::find(TrackId id) const
{
    const auto& p = project_.project();
    for (const auto* list : {&p.sideA.tracks, &p.sideB.tracks, &p.unplaced})
        for (const auto& t : *list)
            if (t.id == id)
                return &t;
    return nullptr;
}

std::vector<EngineInput> PrepareController::inputsFor(const std::vector<Track>& tracks) const
{
    std::vector<EngineInput> in;
    for (const auto& t : tracks)
    {
        EngineInput i;
        const auto found = evidence_.find(t.id.value);
        if (found == evidence_.end())
        {
            i.evidence.id = t.id;
            i.evidence.valid = false; // never analysed: not usable
            i.evidence.confidence = 0.0;
        }
        else
        {
            i.evidence = found->second;
            i.stale = isStale(i.evidence, t);
        }
        // A calibration that is out of date is not trusted: the analog side is treated as unknown.
        i.evidence.calibration = calibration_ && !calibration_->stale ? std::optional<CalibrationReference>(calibration_->reference) : std::nullopt;
        in.push_back(std::move(i));
    }
    return in;
}

void PrepareController::prepareAll()
{
    proposals_.clear();
    notes_.clear();
    const auto& p = project_.project();
    for (const auto* list : {&p.sideA.tracks, &p.sideB.tracks, &p.unplaced})
    {
        if (list->empty())
            continue;
        // Each side is its own programme; the unplaced list is judged on its own.
        const auto plan = recommend(inputsFor(*list), strength_);
        const char* name = list == &p.sideA.tracks ? "Side A: " : list == &p.sideB.tracks ? "Side B: " : "Unplaced: ";
        for (const auto& n : plan.notes)
            notes_.push_back(name + n);
        for (std::size_t i = 0; i < list->size(); ++i)
        {
            auto proposal = plan.tracks[i];
            // Never analysed: say so instead of the generic reason.
            if (!evidence_.count((*list)[i].id.value))
            {
                proposal.reasons.clear();
                proposal.reasons.push_back("Not analysed yet: press Analyze.");
            }
            proposals_[(*list)[i].id.value] = std::move(proposal);
        }
    }
    if (!calibration_)
        notes_.push_back("No calibration: analog tape capacity is unknown; only the digital preparation is shown.");
    else if (calibration_->stale)
        notes_.push_back("The calibration is out of date and is not used: analog tape capacity is unknown.");
}

PreparationState PrepareController::stateOf(TrackId id) const
{
    PreparationState s;
    if (const auto* t = find(id))
        s.accepted = t->preparation;
    if (const auto it = proposals_.find(id.value); it != proposals_.end())
        s.proposal = it->second;
    return s;
}

PrepareController::ApplyResult PrepareController::applyAll()
{
    ApplyResult r;
    std::vector<ProjectController::PreparationChange> changes;
    const auto& p = project_.project();
    for (const auto* list : {&p.sideA.tracks, &p.sideB.tracks, &p.unplaced})
        for (const auto& t : *list)
        {
            const auto it = proposals_.find(t.id.value);
            if (it == proposals_.end())
                continue;
            if (t.preparation && t.preparation->source == PreparationSource::User)
            {
                ++r.keptUserEdits;
                continue;
            }
            auto state = stateOf(t.id);
            if (!state.acceptProposal())
            {
                ++r.skippedWarnings;
                continue;
            }
            changes.push_back({t.id, state.accepted});
            ++r.applied;
        }
    if (!changes.empty() && !project_.applyPreparation(changes))
        r.applied = 0; // nothing differed from what was already accepted
    return r;
}

bool PrepareController::applyTo(TrackId id)
{
    auto state = stateOf(id);
    if (!state.acceptProposal())
        return false;
    return project_.applyPreparation({{id, state.accepted}});
}

bool PrepareController::override_(TrackId id, PreparationSettings s)
{
    PreparationState state;
    if (!state.acceptUser(s))
        return false;
    return find(id) && project_.applyPreparation({{id, state.accepted}});
}

bool PrepareController::clear(TrackId id)
{
    return project_.applyPreparation({{id, std::nullopt}});
}

bool PrepareController::allowClipping(TrackId id, bool allowed)
{
    return project_.setClippingOverride(id, allowed);
}

std::optional<PreparationEvidence> PrepareController::evidenceFor(TrackId id) const
{
    const auto it = evidence_.find(id.value);
    return it == evidence_.end() ? std::nullopt : std::optional<PreparationEvidence>(it->second);
}

TrackStatus PrepareController::status(TrackId id) const
{
    TrackStatus s;
    s.id = id;
    const auto* track = find(id);
    const auto state = stateOf(id);
    const auto ev = evidence_.find(id.value);
    s.analysed = ev != evidence_.end();
    s.stale = s.analysed && track && isStale(ev->second, *track);
    s.accepted = state.accepted.has_value();
    s.userEdited = s.accepted && state.accepted->source == PreparationSource::User;
    s.hasProposal = state.proposal.has_value();
    s.calibrationKnown = calibration_ && !calibration_->stale;
    if (s.analysed)
        s.lufs = ev->second.lufs;

    if (!s.analysed)
    {
        s.label = "NOT ANALYSED";
        s.reasons.push_back("Not analysed yet: press Analyze.");
        return s;
    }
    if (s.stale)
    {
        s.label = "STALE";
        s.classification = PreparationClass::Warning;
        s.reasons.push_back("The file changed since it was analysed: analyse it again.");
        return s;
    }
    if (state.proposal)
    {
        s.classification = state.proposal->classification;
        s.label = upper(s.classification);
        s.reasons = state.proposal->reasons;
        s.predictedPeakDb = state.proposal->predictedPeakDb;
    }
    else
    {
        s.label = "ANALYSED";
        s.predictedPeakDb = ev->second.samplePeakDb;
    }
    s.gainDb = state.accepted ? state.accepted->gainDb : state.proposal ? state.proposal->settings.gainDb : 0.0;
    if (state.accepted)
        s.predictedPeakDb = ev->second.samplePeakDb + (state.accepted->bypass ? 0.0 : state.accepted->gainDb);
    if (s.calibrationKnown)
    {
        auto copy = ev->second;
        copy.calibration = calibration_->reference;
        s.marginDb = peakCeilingDb(copy) - s.predictedPeakDb;
    }
    return s;
}

std::vector<TrackStatus> PrepareController::statuses() const
{
    std::vector<TrackStatus> out;
    const auto& p = project_.project();
    for (const auto* list : {&p.sideA.tracks, &p.sideB.tracks, &p.unplaced})
        for (const auto& t : *list)
            out.push_back(status(t.id));
    return out;
}

std::vector<PlaybackBlock> PrepareController::playbackBlocks() const
{
    std::vector<PlaybackBlock> blocks;
    const auto& p = project_.project();
    for (const auto* list : {&p.sideA.tracks, &p.sideB.tracks})
        for (const auto& t : *list)
        {
            if (t.clippingOverride)
                continue;
            const auto ev = evidence_.find(t.id.value);
            if (ev == evidence_.end() || !ev->second.valid)
                continue;
            const double gain = t.gainDb + (t.preparation && !t.preparation->bypass ? t.preparation->gainDb : 0.0);
            const double peak = ev->second.samplePeakDb + (gain > 0.0 ? gain : 0.0);
            char buf[140];
            if (ev->second.samplePeakDb >= kClippedPeakDb)
            {
                std::snprintf(buf, sizeof buf, "The source already reaches full scale (%.1f dBFS): it may be clipped.", ev->second.samplePeakDb);
                blocks.push_back({t.id, buf});
            }
            else if (peak > 1.0e-9)
            {
                std::snprintf(buf, sizeof buf, "With its gain the peak would reach %.1f dBFS, past digital full scale.", peak);
                blocks.push_back({t.id, buf});
            }
        }
    return blocks;
}

std::string PrepareController::calibrationText() const
{
    if (!calibration_)
        return "No calibration: analog tape capacity unknown";
    if (calibration_->stale)
        return "Calibration out of date: analog tape capacity unknown";
    char buf[120];
    std::snprintf(buf, sizeof buf, "Calibration %s: %.1f dB of analog headroom", calibration_->reference.id.c_str(),
                  calibration_->reference.analogHeadroomDb);
    return buf;
}
} // namespace reeltease::preparation
