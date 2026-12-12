#include "PreparationProposal.h"

namespace reeltease::preparation
{
const char* toString(PreparationClass c) noexcept
{
    switch (c)
    {
        case PreparationClass::Ready: return "ready";
        case PreparationClass::Adapt: return "adapt";
        case PreparationClass::Finish: return "finish";
        case PreparationClass::Warning: return "warning";
    }
    return "warning";
}

PreparationClass classFromString(const std::string& s) noexcept
{
    if (s == "ready") return PreparationClass::Ready;
    if (s == "adapt") return PreparationClass::Adapt;
    if (s == "finish") return PreparationClass::Finish;
    return PreparationClass::Warning;
}

bool PreparationState::acceptProposal()
{
    if (!proposal || proposal->classification == PreparationClass::Warning || !proposal->settings.valid())
        return false;
    auto s = proposal->settings;
    s.source = PreparationSource::Proposal;
    accepted = s;
    return true;
}

bool PreparationState::acceptUser(PreparationSettings s)
{
    if (!s.valid())
        return false;
    s.source = PreparationSource::User;
    accepted = s;
    return true;
}
} // namespace reeltease::preparation
