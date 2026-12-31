#pragma once

#include <QString>

#include "library/savedsearch/savedsearchid.h"

/// Represents a saved search with a user-given name and query string.
struct SavedSearch {
    SavedSearchId id;
    QString name;
    QString query;
};
