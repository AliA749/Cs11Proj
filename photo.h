// Photo -> AI lookup -> user confirms. Used by gui.cpp.
#pragma once
#include "core.h"
#include <QString>
#include <QJsonObject>
#include <vector>

class QWidget;

struct Candidate{
    Container item;
    double capacityML;  // 0 if unknown
    QString source;     // where the AI found the dimensions
};

enum class LookupResult{ Cancelled, Accepted, TypeManually };

// Runs the whole flow (camera or file -> AI -> pick a match).
// Accepted: `out` holds the match. TypeManually: the user wants to type the dimensions instead.
LookupResult photoLookup(QWidget* parent, Container& out);

// Reads the AI's answer out of a Messages API response. Exposed for the self-check.
std::vector<Candidate> parseCandidates(const QJsonObject& response);
