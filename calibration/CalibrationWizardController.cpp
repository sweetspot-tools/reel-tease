#include "CalibrationWizardController.h"

#include <algorithm>
#include <cmath>

namespace reeltease::calibration
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kTailSeconds = 0.6;
constexpr double kProbeSeconds = 2.0; // after the start marker ends: long enough to see a loop's second round trip,
                                      // and well before the first stronger tone

SequenceOptions fullOptions(double rate)
{
    SequenceOptions o;
    o.sampleRate = rate;
    o.markerVariant = 0;
    return o;
}
SequenceOptions quickOptions(double rate)
{
    SequenceOptions o;
    o.sampleRate = rate;
    o.profile = Profile::Quick;
    o.markerVariant = 1; // a different marker: a quick check is never mistaken for the measurement
    return o;
}

std::int64_t markerEnd(const CalibrationSequence& s)
{
    for (const auto& seg : s.segments)
        if (seg.kind == SegmentKind::Marker)
            return seg.start + seg.length;
    return 0;
}
} // namespace

const char* toString(WizardStep s) noexcept
{
    switch (s)
    {
        case WizardStep::Presets: return "presets";
        case WizardStep::Routing: return "routing";
        case WizardStep::InterfaceCheck: return "interface check";
        case WizardStep::ConnectDeck: return "connect the deck";
        case WizardStep::Alignment: return "alignment";
        case WizardStep::Measure: return "measure";
        case WizardStep::TapeRewind: return "rewind";
        case WizardStep::TapePlayback: return "playback";
        case WizardStep::Analysing: return "analysing";
        case WizardStep::Result: return "result";
        case WizardStep::Failed: return "failed";
        case WizardStep::Cancelled: return "cancelled";
        case WizardStep::Done: return "done";
    }
    return "";
}

namespace
{
SequenceOptions checkOptions(double rate)
{
    auto o = quickOptions(rate);
    o.markerVariant = 2; // distinct from the measurement's and the interface check's markers
    return o;
}
} // namespace

CalibrationWizardController::CalibrationWizardController(WizardOptions options) : options_(std::move(options))
{
    sequence_ = buildSequence(quickMode() ? checkOptions(options_.sampleRate) : fullOptions(options_.sampleRate));
    quick_ = buildSequence(quickOptions(options_.sampleRate));
    if (quickMode())
    {
        selection_ = options_.current;
        step_ = WizardStep::Routing; // the equipment is the project's: nothing to choose
    }
}

void CalibrationWizardController::setSampleRate(double rate)
{
    if (phase_.load() == static_cast<int>(Phase::Running))
        return;
    options_.sampleRate = rate;
    sequence_ = buildSequence(quickMode() ? checkOptions(rate) : fullOptions(rate));
    quick_ = buildSequence(quickOptions(rate));
}

// ---- instructions -----------------------------------------------------------------------------------------------------

Instruction CalibrationWizardController::instruction() const
{
    Instruction i;
    const bool two = twoHead();
    const bool idle = phase_.load() != static_cast<int>(Phase::Running);
    i.emitting = !idle && !awaiting_.load();
    i.needsStrongerConfirmation = awaiting_.load();
    switch (step_)
    {
        case WizardStep::Presets:
            i.title = "Your equipment";
            i.text = "Choose the audio interface, the cassette deck and the cassette you are going to use. Presets only describe the equipment: the measurement is what counts.";
            i.nextLabel = "Next";
            i.canNext = true;
            break;
        case WizardStep::Routing:
            i.title = "Inputs and outputs";
            i.text = "Choose the interface and the two output and two input channels the deck is connected to. Turn input monitoring off on the interface: the test signal must never be fed back to the output.";
            i.nextLabel = "Next";
            i.canNext = true;
            i.canBack = true;
            break;
        case WizardStep::InterfaceCheck:
            i.title = "Check the interface";
            i.text = "Connect the interface's outputs straight to its inputs with two cables, left to left and right to right, without the deck. A short, quiet sequence will check the interface alone.";
            i.nextLabel = i.emitting ? std::string() : "Start";
            i.canNext = false;
            i.canBack = idle;
            break;
        case WizardStep::ConnectDeck:
            i.title = "Now connect the deck";
            i.text = two ? "Remove the cables between the interface's outputs and inputs. Connect the interface's outputs to the deck's line inputs, and the deck's line outputs to the interface's inputs."
                         : "Remove the cables between the interface's outputs and inputs. Connect the interface's outputs to the deck's line inputs, and the deck's line outputs (tape monitor) to the interface's inputs.";
            i.nextLabel = "The deck is connected";
            i.canNext = true;
            i.canBack = true;
            break;
        case WizardStep::Alignment:
            i.title = "0 VU alignment (optional)";
            i.text = zeroVuDbfs_ ? "Alignment recorded: the deck reads 0 VU at " + std::to_string(static_cast<int>(std::lround(*zeroVuDbfs_))) + " dBFS."
                                 : "To relate the digital level to the deck's meter, play a steady tone (at -24 dBFS, louder than the quiet checks) and set the deck's record level until the meter reads 0 VU, then confirm. Skip it if you prefer: the measurement still works, but the analog level stays unknown.";
            i.nextLabel = "Continue";
            i.canNext = !i.emitting;
            i.canBack = idle;
            break;
        case WizardStep::Measure:
            if (i.needsStrongerConfirmation)
            {
                i.title = "Stronger tones ahead";
                i.text = "So far the signals were quiet. The next tones are stronger, up to " + std::to_string(static_cast<int>(std::lround(sequence_.peakLevelDbfs))) +
                         " dBFS. Check that the deck's record level and your monitoring are where you want them, then continue.";
                i.nextLabel = "Play stronger tones";
            }
            else if (quickMode())
            {
                i.title = "Quick check";
                i.text = two ? "Put a blank cassette in the deck and start recording, then press Start. A short, quiet sequence plays; stop recording when it ends."
                             : "Connect the deck as it is for the transfer, with a blank cassette set to record (or record-pause) and the tape monitor on, then press Start. The sequence is short and quiet.";
                i.nextLabel = i.emitting ? std::string() : "Start";
                i.canBack = !i.emitting && !two;
            }
            else
            {
                i.title = two ? "Record the test sequence" : "Measuring";
                i.text = two ? "Put a blank cassette in the deck and start recording, then press Start. The sequence plays for about a minute; stop recording when it ends."
                             : "Put a blank cassette in the deck, set it to record (or record-pause) with the tape monitor on, then press Start. Do not touch the record level while it runs.";
                i.nextLabel = i.emitting ? std::string() : "Start";
            }
            if (!quickMode()) i.canBack = !i.emitting && !two;
            break;
        case WizardStep::TapeRewind:
            i.title = "Rewind";
            i.text = "Stop recording and rewind the tape to the start of the recording. Set the deck to play, with Dolby off (or as it was recorded).";
            i.nextLabel = "The tape is rewound";
            i.canNext = true;
            break;
        case WizardStep::TapePlayback:
            i.title = "Play the tape back";
            i.text = i.emitting ? "Capturing. Press Finished when the sequence has played to the end." : "Press Start, then play the tape. Nothing is sent to the deck during playback.";
            i.nextLabel = i.emitting ? "Finished" : "Start";
            i.canBack = !i.emitting;
            break;
        case WizardStep::Analysing:
            i.title = "Analysing";
            i.text = "Working out the delay, the levels, the response and where the tape starts to saturate.";
            i.canCancel = true;
            break;
        case WizardStep::Result:
            if (quickResult_)
            {
                i.title = quickResult_->passed() ? "The chain matches" : "Check the chain";
                i.text = quickResult_->summary;
                i.nextLabel = quickResult_->passed() ? "Done" : "Close";
                i.canNext = true;
                i.canCancel = false;
                break;
            }
            i.title = "Result";
            i.text = record_ && record_->status == MeasurementStatus::Valid ? "Review the left and right results, then keep the measurement or discard it."
                                                                            : "The measurement could not be used. Nothing was changed.";
            i.nextLabel = record_ ? "Keep" : std::string();
            i.canNext = record_.has_value();
            i.canCancel = false;
            break;
        case WizardStep::Failed:
            i.title = "Stopped";
            i.text = message_;
            i.canCancel = false;
            break;
        case WizardStep::Cancelled:
            i.title = "Cancelled";
            i.text = "Nothing was changed: the previous measurement, if any, is still in use.";
            i.canCancel = false;
            break;
        case WizardStep::Done:
            i.title = "Done";
            i.text = message_;
            i.canCancel = false;
            break;
    }
    return i;
}

double CalibrationWizardController::progress() const noexcept
{
    const auto& s = static_cast<Run>(run_.load()) == Run::Interface ? quick_ : sequence_;
    if (s.totalSamples <= 0) return 0.0;
    return std::clamp(static_cast<double>(position_.load()) / static_cast<double>(s.totalSamples), 0.0, 1.0);
}

std::optional<std::string> CalibrationWizardController::currentSegmentLabel() const
{
    if (phase_.load() != static_cast<int>(Phase::Running)) return std::nullopt;
    const auto& s = static_cast<Run>(run_.load()) == Run::Interface ? quick_ : sequence_;
    const auto at = position_.load();
    for (const auto& seg : s.segments)
        if (at >= seg.start && at < seg.start + seg.length)
            return seg.label;
    return std::nullopt;
}

// ---- navigation -------------------------------------------------------------------------------------------------------

bool CalibrationWizardController::next()
{
    message_.clear();
    const bool running = phase_.load() == static_cast<int>(Phase::Running);
    switch (step_)
    {
        case WizardStep::Presets:
            if (!selection_.interface || !selection_.deck || !selection_.cassette)
            {
                message_ = "Choose an interface, a deck and a cassette first.";
                return false;
            }
            step_ = WizardStep::Routing;
            return true;
        case WizardStep::Routing:
        {
            const auto issues = checkRouting(routing_);
            if (blocked(issues))
            {
                message_ = issues.front().message;
                return false;
            }
            step_ = quickMode() ? WizardStep::Measure : WizardStep::InterfaceCheck;
            return true;
        }
        case WizardStep::ConnectDeck:
            step_ = WizardStep::Alignment;
            return true;
        case WizardStep::Alignment:
            if (running)
            {
                message_ = "Confirm or stop the alignment tone first.";
                return false;
            }
            step_ = WizardStep::Measure;
            return true;
        case WizardStep::TapeRewind:
            step_ = WizardStep::TapePlayback;
            return true;
        case WizardStep::Result:
            message_ = "Use Keep or Discard.";
            return false;
        case WizardStep::InterfaceCheck:
            message_ = "Run the interface check first.";
            return false;
        case WizardStep::Measure:
        case WizardStep::TapePlayback:
        case WizardStep::Analysing:
        case WizardStep::Failed:
        case WizardStep::Cancelled:
        case WizardStep::Done:
            return false;
    }
    return false;
}

bool CalibrationWizardController::back()
{
    message_.clear();
    if (phase_.load() == static_cast<int>(Phase::Running))
    {
        message_ = "Stop the run first.";
        return false;
    }
    switch (step_)
    {
        case WizardStep::Routing: step_ = WizardStep::Presets; return true;
        case WizardStep::InterfaceCheck: step_ = WizardStep::Routing; return true;
        case WizardStep::ConnectDeck: step_ = WizardStep::InterfaceCheck; return true;
        case WizardStep::Alignment: step_ = WizardStep::ConnectDeck; return true;
        case WizardStep::Measure:
            if (quickMode()) { step_ = WizardStep::Routing; return true; }
            if (twoHead()) { message_ = "The sequence is about to be recorded: use Cancel to leave."; return false; }
            step_ = WizardStep::Alignment;
            return true;
        case WizardStep::TapePlayback: step_ = WizardStep::TapeRewind; return true;
        case WizardStep::Presets:
        case WizardStep::TapeRewind: // the recording is already on the tape
        case WizardStep::Analysing:
        case WizardStep::Result:
        case WizardStep::Failed:
        case WizardStep::Cancelled:
        case WizardStep::Done:
            return false;
    }
    return false;
}

void CalibrationWizardController::cancel()
{
    if (step_ == WizardStep::Cancelled || step_ == WizardStep::Done || step_ == WizardStep::Failed)
        return;
    const bool wasRunning = phase_.load() == static_cast<int>(Phase::Running) || step_ == WizardStep::Measure || step_ == WizardStep::TapePlayback;
    cancelRequested_.store(true); // sticky: the audio thread is silent from its next block on
    toneOn_.store(false);
    if (wasRunning && sequence_.valid())
        interrupted_ = makeInterrupted(sequence_, runInfo(0.0, false), "The calibration was cancelled.");
    phase_.store(static_cast<int>(Phase::Idle));
    step_ = WizardStep::Cancelled;
}

void CalibrationWizardController::deviceLost()
{
    if (step_ == WizardStep::Cancelled || step_ == WizardStep::Done || step_ == WizardStep::Failed)
        return;
    deviceLostRequested_.store(true);
    fail("The audio device was lost. Reconnect it and start the calibration again: the previous measurement is unchanged.");
}

void CalibrationWizardController::fail(const std::string& why)
{
    cancelRequested_.store(true);
    toneOn_.store(false);
    message_ = why;
    interrupted_ = makeInterrupted(sequence_, runInfo(0.0, false), why);
    phase_.store(static_cast<int>(Phase::Idle));
    step_ = WizardStep::Failed;
}

RunInfo CalibrationWizardController::runInfo(double speedError, bool clipped) const
{
    RunInfo r;
    r.id = "pending";
    r.date = options_.today;
    r.flow = twoHead() ? DeckFlow::TwoHead : DeckFlow::ThreeHead;
    r.selection = selection_;
    r.routing = routing_;
    r.speedErrorPercent = speedError;
    r.captureClipped = clipped;
    r.zeroVuDbfs = zeroVuDbfs_;
    return r;
}

std::optional<MeasurementRecord> CalibrationWizardController::interruptedRecord() const { return interrupted_; }

// ---- runs -------------------------------------------------------------------------------------------------------------

void CalibrationWizardController::prepareCapture(std::int64_t frames)
{
    capL_.assign(static_cast<std::size_t>(frames), 0.0f);
    capR_.assign(static_cast<std::size_t>(frames), 0.0f);
    captured_.store(0);
}

void CalibrationWizardController::startRun(Run what)
{
    cancelRequested_.store(false);
    deviceLostRequested_.store(false);
    strongerRequested_.store(false);
    probeVerdict_.store(-1);
    awaiting_.store(false);
    position_.store(0);
    probeChecked_ = false;
    tailFrames_ = 0;
    const double rate = options_.sampleRate;
    const auto tail = static_cast<std::int64_t>((kTailSeconds + 2.0) * rate);
    if (what == Run::Interface)
    {
        prepareCapture(quick_.totalSamples + tail);
        protocol_ = std::make_unique<CalibrationProtocol>();
        protocol_->load(quick_, routing_);
        protocol_->confirmStart();
    }
    else if (what == Run::Measure)
    {
        prepareCapture(twoHead() ? 1 : sequence_.totalSamples + tail);
        protocol_ = std::make_unique<CalibrationProtocol>();
        protocol_->load(sequence_, routing_);
        protocol_->confirmStart();
        if (twoHead())
            probeChecked_ = true; // nothing comes back live to check: the deck is recording
    }
    else if (what == Run::Playback)
    {
        protocol_.reset();
        prepareCapture(static_cast<std::int64_t>(options_.maxPlaybackSeconds * rate));
    }
    run_.store(static_cast<int>(what));
    phase_.store(static_cast<int>(Phase::Running)); // publishes everything prepared above to the audio thread
}

bool CalibrationWizardController::confirmStart()
{
    message_.clear();
    if (phase_.load() == static_cast<int>(Phase::Running)) return false;
    if (step_ != WizardStep::InterfaceCheck && step_ != WizardStep::Measure && step_ != WizardStep::TapePlayback)
        return false;
    if (const auto issues = checkRouting(routing_); blocked(issues))
    {
        message_ = issues.front().message;
        return false;
    }
    if (!sequence_.valid() || !quick_.valid())
    {
        message_ = "The sample rate is not supported for calibration.";
        return false;
    }
    startRun(step_ == WizardStep::InterfaceCheck ? Run::Interface : step_ == WizardStep::Measure ? Run::Measure : Run::Playback);
    return true;
}

bool CalibrationWizardController::confirmStronger()
{
    if (step_ != WizardStep::Measure || !awaiting_.load()) return false;
    if (!probeChecked_)
    {
        message_ = "The first quiet check has not finished yet.";
        return false;
    }
    strongerRequested_.store(true);
    return true;
}

bool CalibrationWizardController::playAlignmentTone()
{
    message_.clear();
    if (step_ != WizardStep::Alignment || phase_.load() == static_cast<int>(Phase::Running)) return false;
    if (const auto issues = checkRouting(routing_); blocked(issues))
    {
        message_ = issues.front().message;
        return false;
    }
    cancelRequested_.store(false);
    deviceLostRequested_.store(false);
    toneFrames_ = 0;
    tonePhase_.store(0);
    toneGain_.store(0.0f);
    toneOn_.store(true);
    run_.store(static_cast<int>(Run::Alignment));
    phase_.store(static_cast<int>(Phase::Running));
    return true;
}

bool CalibrationWizardController::confirmZeroVu()
{
    if (step_ != WizardStep::Alignment || static_cast<Run>(run_.load()) != Run::Alignment || !toneOn_.load()) return false;
    zeroVuDbfs_ = kAlignmentToneDbfs;
    toneOn_.store(false);
    phase_.store(static_cast<int>(Phase::Idle));
    return true;
}

bool CalibrationWizardController::skipAlignment()
{
    if (step_ != WizardStep::Alignment) return false;
    toneOn_.store(false);
    phase_.store(static_cast<int>(Phase::Idle));
    zeroVuDbfs_.reset();
    step_ = WizardStep::Measure;
    return true;
}

bool CalibrationWizardController::finishCapture()
{
    if (step_ != WizardStep::TapePlayback || static_cast<Run>(run_.load()) != Run::Playback ||
        phase_.load() != static_cast<int>(Phase::Running))
        return false;
    phase_.store(static_cast<int>(Phase::Finished));
    return true;
}

// ---- the audio callback -----------------------------------------------------------------------------------------------

void CalibrationWizardController::process(const float* inL, const float* inR, float* outL, float* outR, int frames) noexcept
{
    std::fill(outL, outL + frames, 0.0f);
    std::fill(outR, outR + frames, 0.0f); // the input is never copied to the output
    if (phase_.load(std::memory_order_acquire) != static_cast<int>(Phase::Running))
        return;
    if (cancelRequested_.load() || deviceLostRequested_.load())
    {
        if (protocol_) protocol_->cancel();
        return;
    }
    const auto what = static_cast<Run>(run_.load());
    const auto write = [&](int count) {
        const auto at = captured_.load(std::memory_order_relaxed);
        const auto room = static_cast<std::int64_t>(capL_.size()) - at;
        const auto n = std::min<std::int64_t>(count, room);
        for (std::int64_t i = 0; i < n; ++i)
        {
            capL_[static_cast<std::size_t>(at + i)] = inL != nullptr ? inL[i] : 0.0f;
            capR_[static_cast<std::size_t>(at + i)] = inR != nullptr ? inR[i] : 0.0f;
        }
        captured_.store(at + n, std::memory_order_release);
        return n;
    };

    if (what == Run::Alignment)
    {
        const double rate = options_.sampleRate;
        const float amp = static_cast<float>(std::pow(10.0, kAlignmentToneDbfs / 20.0));
        const float target = toneOn_.load() ? 1.0f : 0.0f;
        float gain = toneGain_.load();
        auto ph = tonePhase_.load();
        for (int i = 0; i < frames; ++i)
        {
            gain += (target - gain) * static_cast<float>(1.0 / (0.02 * rate)); // 20 ms ramp
            const float v = amp * gain * static_cast<float>(std::sin(2.0 * kPi * kReferenceHz * static_cast<double>(ph++) / rate));
            outL[i] = v;
            outR[i] = v;
        }
        tonePhase_.store(ph);
        toneGain_.store(gain);
        return;
    }
    if (what == Run::Playback)
    {
        write(frames); // silent output; capture until the user finishes or the buffer is full
        if (captured_.load() >= static_cast<std::int64_t>(capL_.size()))
            phase_.store(static_cast<int>(Phase::Finished));
        return;
    }
    if (!protocol_)
        return;

    // A probe that came back unsafe ends the run before anything stronger is played.
    if (const int verdict = probeVerdict_.load(); verdict >= 0 && verdict != static_cast<int>(LoopVerdict::Safe))
    {
        ProbeAnalysis p;
        p.verdict = static_cast<LoopVerdict>(verdict);
        p.message = describe(p.verdict);
        protocol_->probeResult(p);
        return;
    }
    if (strongerRequested_.exchange(false))
        protocol_->confirmStrongerTones();

    const auto before = protocol_->position();
    protocol_->renderNext(frames, outL, outR);
    const auto emitted = static_cast<int>(std::min<std::int64_t>(frames, protocol_->position() - before));
    position_.store(protocol_->position());
    awaiting_.store(protocol_->state() == ProtocolState::AwaitingConfirmation);
    if (what == Run::Measure && twoHead())
    {
        if (protocol_->state() == ProtocolState::Completed)
            phase_.store(static_cast<int>(Phase::Finished)); // nothing to capture: the deck is recording it
        return;
    }
    if (emitted > 0)
        write(emitted);
    if (protocol_->state() == ProtocolState::Completed)
    {
        // the rest of the frames in this block and a short tail still belong to the return
        if (tailFrames_ == 0)
            tailFrames_ = static_cast<std::int64_t>(kTailSeconds * options_.sampleRate);
        const int rest = frames - emitted;
        const auto n = write(std::min<std::int64_t>(rest, tailFrames_));
        (void) n;
        tailFrames_ -= std::min<std::int64_t>(rest, tailFrames_);
        if (tailFrames_ <= 0)
            phase_.store(static_cast<int>(Phase::Finished));
    }
}

// ---- the message-thread tick --------------------------------------------------------------------------------------------

void CalibrationWizardController::poll()
{
    if (analysing_)
    {
        if (analysis_.valid() && analysis_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        {
            analysing_ = false;
            applyOutcome(analysis_.get());
        }
        return;
    }
    const auto phase = static_cast<Phase>(phase_.load());
    const auto what = static_cast<Run>(run_.load());

    if (phase == Phase::Running && protocol_ && (what == Run::Interface || what == Run::Measure) && !probeChecked_ && !(what == Run::Measure && twoHead()))
    {
        const auto& s = what == Run::Interface ? quick_ : sequence_;
        const auto ready = markerEnd(s) + static_cast<std::int64_t>(kProbeSeconds * options_.sampleRate);
        const auto have = captured_.load(std::memory_order_acquire);
        if (have >= ready)
        {
            probeChecked_ = true;
            const auto probe = markerSamples(s.options);
            const std::vector<float> left(capL_.begin(), capL_.begin() + have), right(capR_.begin(), capR_.begin() + have);
            const auto a = analyseProbe(probe, left), b = analyseProbe(probe, right);
            LoopVerdict verdict = LoopVerdict::Safe;
            if (a.verdict == LoopVerdict::NoReturn && b.verdict == LoopVerdict::NoReturn) verdict = LoopVerdict::NoReturn;
            for (const auto& x : {a, b})
                if (x.verdict == LoopVerdict::Regenerative || x.verdict == LoopVerdict::GainTooHigh) verdict = x.verdict;
            if (verdict != LoopVerdict::Safe)
            {
                probeVerdict_.store(static_cast<int>(verdict));
                if (what == Run::Interface)
                {
                    // the cables are the user's to fix: stop the run, keep the step, let them try again
                    cancelRequested_.store(true);
                    phase_.store(static_cast<int>(Phase::Idle));
                    message_ = describe(verdict);
                    return;
                }
                fail(describe(verdict) + (verdict == LoopVerdict::NoReturn ? "" : " Nothing stronger was played."));
                return;
            }
            probeVerdict_.store(static_cast<int>(LoopVerdict::Safe));
        }
    }
    if (phase_.load() == static_cast<int>(Phase::Running) && protocol_ && protocol_->state() == ProtocolState::Failed)
    {
        fail(protocol_->failureReason());
        return;
    }
    if (phase != Phase::Finished)
        return;
    finishRun();
}

void CalibrationWizardController::finishRun()
{
    const auto what = static_cast<Run>(run_.load());
    phase_.store(static_cast<int>(Phase::Idle));
    const auto have = captured_.load(std::memory_order_acquire);
    if (what == Run::Interface)
    {
        const std::vector<float> left(capL_.begin(), capL_.begin() + have), right(capR_.begin(), capR_.begin() + have);
        const auto r = characterizeLoopback(quick_, left, right);
        interface_ = r;
        if (r.quality != Quality::Ok)
        {
            message_ = r.message + " Check the cables and the input levels, then try again.";
            return;
        }
        if (r.swapped || r.left.inverted != r.right.inverted || std::abs(r.imbalanceDb) > 1.5)
        {
            message_ = r.swapped ? "Left and right are swapped between the interface's outputs and inputs. Fix the cables and try again."
                                 : r.left.inverted != r.right.inverted ? "One channel is inverted. Check the cables and try again."
                                                                       : "Left and right differ by more than 1.5 dB through the interface alone. Check the cables and the input gains, then try again.";
            return;
        }
        message_ = "The interface checks out.";
        step_ = WizardStep::ConnectDeck;
        return;
    }
    if (what == Run::Measure && twoHead())
    {
        step_ = WizardStep::TapeRewind;
        return;
    }
    if (what == Run::Measure || what == Run::Playback)
    {
        step_ = WizardStep::Analysing;
        std::vector<float> left(capL_.begin(), capL_.begin() + have), right(capR_.begin(), capR_.begin() + have);
        const bool two = what == Run::Playback;
        if (options_.asyncAnalysis)
        {
            analysing_ = true;
            analysis_ = std::async(std::launch::async, [this, l = std::move(left), r = std::move(right), two]() mutable { return analyseCapture(std::move(l), std::move(r), two); });
        }
        else
            applyOutcome(analyseCapture(std::move(left), std::move(right), two));
    }
}

CalibrationWizardController::Outcome CalibrationWizardController::analyseCapture(std::vector<float> left, std::vector<float> right, bool two) const
{
    Outcome o;
    o.clipped = captureClipped(left, right);
    if (quickMode())
    {
        QuickCheckInput in;
        in.reference = &*options_.reference;
        in.current = selection_;
        in.routing = routing_;
        in.today = options_.today;
        in.sequence = &sequence_;
        in.left = &left;
        in.right = &right;
        o.quick = quickCheck(in);
        return o;
    }
    if (two)
    {
        TwoHeadSession session(sequence_.options);
        auto v = session.conclude(left, right);
        o.speedErrorPercent = v.speedErrorPercent;
        o.recognition = v.recognition;
        static_cast<ThreeHeadVerdict&>(o.verdict) = std::move(static_cast<ThreeHeadVerdict&>(v));
    }
    else
    {
        ThreeHeadSession session(sequence_.options);
        o.verdict = session.conclude(left, right);
    }
    return o;
}

void CalibrationWizardController::applyOutcome(Outcome o)
{
    if (o.quick)
    {
        quickResult_ = std::move(o.quick);
        message_ = quickResult_->summary;
        step_ = WizardStep::Result;
        return;
    }
    verdict_ = o.verdict;
    speedErrorPercent_ = o.speedErrorPercent;
    record_ = makeRecord(sequence_, o.verdict, runInfo(o.speedErrorPercent, o.clipped));
    recommendation_ = recommend(record_);
    message_ = record_->status == MeasurementStatus::Valid ? recommendation_->summary : record_->message;
    step_ = WizardStep::Result;
}

bool CalibrationWizardController::accept(MeasurementStore& store)
{
    if (step_ != WizardStep::Result || !record_)
        return false;
    auto r = *record_;
    r.id = store.nextId(r.date);
    const auto saved = store.save(r);
    if (!saved.ok)
    {
        message_ = saved.message;
        return false;
    }
    record_ = r;
    message_ = r.status == MeasurementStatus::Valid ? "The measurement was saved." : "The measurement was saved as history; it is not used for recommendations.";
    step_ = WizardStep::Done;
    return true;
}

bool CalibrationWizardController::finishQuick(SessionLog& log, const std::string& project)
{
    if (step_ != WizardStep::Result || !quickResult_) return false;
    log.append(entryFor(*quickResult_, "quick-check", project, options_.today));
    message_ = quickResult_->passed() ? "The chain matches the calibration." : "The check was closed without going ahead.";
    step_ = WizardStep::Done;
    return true;
}

bool CalibrationWizardController::proceedAnyway(SessionLog& log, const std::string& project)
{
    if (step_ != WizardStep::Result || !quickResult_ || quickResult_->passed()) return false;
    log.append(entryFor(*quickResult_, "quick-check", project, options_.today));
    log.append(entryFor(*quickResult_, "proceed-anyway", project, options_.today)); // the override is recorded as such
    message_ = "Going ahead against the check. This was recorded in the session log.";
    step_ = WizardStep::Done;
    return true;
}

void CalibrationWizardController::discard()
{
    if (step_ != WizardStep::Result)
        return;
    message_ = "The measurement was discarded. Nothing was changed.";
    step_ = WizardStep::Done;
}
} // namespace reeltease::calibration
