#include "SessionLog.h"

namespace reeltease::calibration
{
LogEntry entryFor(const QuickCheckResult& result, const std::string& kind, const std::string& project, const std::string& date)
{
    LogEntry e;
    e.date = date;
    e.kind = kind;
    e.project = project;
    e.outcome = toString(result.overall);
    for (const auto& i : result.items)
        if (i.status != CheckStatus::Pass)
            e.details.push_back(i.label + ": " + i.evidence);
    return e;
}

bool SessionLog::append(const LogEntry& e)
{
    if (file_ == juce::File())
        return false;
    auto* o = new juce::DynamicObject();
    o->setProperty("date", juce::String::fromUTF8(e.date.c_str()));
    o->setProperty("kind", juce::String::fromUTF8(e.kind.c_str()));
    o->setProperty("project", juce::String::fromUTF8(e.project.c_str()));
    o->setProperty("outcome", juce::String::fromUTF8(e.outcome.c_str()));
    juce::Array<juce::var> d;
    for (const auto& s : e.details) d.add(juce::String::fromUTF8(s.c_str()));
    o->setProperty("details", juce::var(d));
    if (!file_.getParentDirectory().createDirectory().wasOk())
        return false;
    juce::FileOutputStream out(file_);
    if (!out.openedOk())
        return false;
    out.setPosition(file_.getSize()); // append
    out << juce::JSON::toString(juce::var(o), true) << "\n";
    out.flush();
    return out.getStatus().wasOk();
}

std::vector<LogEntry> SessionLog::read() const
{
    std::vector<LogEntry> entries;
    if (!file_.existsAsFile())
        return entries;
    juce::StringArray lines;
    lines.addLines(file_.loadFileAsString());
    for (const auto& line : lines)
    {
        if (line.trim().isEmpty())
            continue;
        const auto v = juce::JSON::parse(line);
        if (!v.isObject() || !v["kind"].isString())
            continue;
        LogEntry e;
        e.date = v["date"].toString().toStdString();
        e.kind = v["kind"].toString().toStdString();
        e.project = v["project"].toString().toStdString();
        e.outcome = v["outcome"].toString().toStdString();
        if (v["details"].isArray())
            for (const auto& d : *v["details"].getArray()) e.details.push_back(d.toString().toStdString());
        entries.push_back(std::move(e));
    }
    return entries;
}
} // namespace reeltease::calibration
