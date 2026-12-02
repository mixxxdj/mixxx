#pragma once

#include <memory>

#include "control/controlobject.h"
#include "database/muxxxdb.h"
#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "test/muxxxdbtest.h"
#include "test/soundsourceproviderregistration.h"
#include "util/db/dbconnectionpooled.h"
#include "util/db/dbconnectionpooler.h"

class LibraryTest : public MuxxxDbTest, SoundSourceProviderRegistration {
  protected:
    LibraryTest();
    ~LibraryTest() override;

    TrackCollectionManager* trackCollectionManager() const {
        return m_pTrackCollectionManager.get();
    }

    TrackCollection* internalCollection() const {
        return trackCollectionManager()->internalCollection();
    }

    TrackPointer getOrAddTrackByLocation(
            const QString& trackLocation) const;

  private:
    const std::unique_ptr<TrackCollectionManager> m_pTrackCollectionManager;
    ControlObject m_keyNotationCO;
};
