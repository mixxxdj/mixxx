#pragma once

#include "util/db/dbid.h"

/// Strongly typed database ID for a saved search entry.
class SavedSearchId : public DbId {
  public:
    using DbId::DbId;
};

Q_DECLARE_TYPEINFO(SavedSearchId, Q_MOVABLE_TYPE);
Q_DECLARE_METATYPE(SavedSearchId)
