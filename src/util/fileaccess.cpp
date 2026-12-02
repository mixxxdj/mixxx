#include "util/fileaccess.h"

namespace muxxx {

namespace {

inline SecurityTokenPointer acquireSecurityToken(
        SecurityTokenPointer pSecurityToken,
        FileInfo* pFileInfo) {
    if (pSecurityToken) {
        return pSecurityToken;
    } else {
        return Sandbox::openSecurityToken(pFileInfo, true);
    }
}

} // anonymous namespace

FileAccess::FileAccess(
        FileInfo fileInfo,
        SecurityTokenPointer pSecurityToken)
        : m_fileInfo(std::move(fileInfo)),
          m_pSecurityToken(
                  acquireSecurityToken(
                          std::move(pSecurityToken),
                          &m_fileInfo)) {
}

} // namespace muxxx
