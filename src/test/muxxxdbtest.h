#include "database/muxxxdb.h"
#include "test/muxxxtest.h"
#include "util/db/dbconnectionpooled.h"
#include "util/db/dbconnectionpooler.h"

class MuxxxDbTest : public MuxxxTest {
  protected:
    MuxxxDbTest(bool inMemoryDbConnection = false)
            : m_muxxxDb(config(), inMemoryDbConnection),
              m_dbConnectionPooler(m_muxxxDb.connectionPool()) {
    }

    const muxxx::DbConnectionPoolPtr& dbConnectionPooler() const {
        return m_dbConnectionPooler;
    }

    QSqlDatabase dbConnection() const {
        return muxxx::DbConnectionPooled(m_dbConnectionPooler);
    }

  private:
    const MuxxxDb m_muxxxDb;
    const muxxx::DbConnectionPooler m_dbConnectionPooler;
};
