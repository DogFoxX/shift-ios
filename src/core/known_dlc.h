#pragma once
// The DLC the app supports: Shift's three packs. Others are neither listed, imported nor
// loaded. Known by the package's file name, which an import keeps, or by its own display name.
// The names are the packages' own (their headers). Header-only: the desktop host builds without
// the app's core files.
#include <cctype>
#include <cstring>
#include <string>

namespace ps {

struct SupportedDlc {
  const char* file;  // the package's file name (its content id)
  const char* name;
};

// In the order the launcher lists them.
inline const SupportedDlc kSupportedDlc[] = {
    {"50DEF2F0098B0C821DC815C4EA17887065719CA845", "Need for Speed\xE2\x84\xA2 SHIFT Exotics Racing Series"},
    {"52AB002DA9F2AF2A8E9671E13F5FFF520D821E1445", "Need for Speed\xE2\x84\xA2 SHIFT Ferrari Racing Series"},
    {"D6EB0CDD05E5DDF46B7A7B0B95B237390EF9FD4E45", "Need for Speed\xE2\x84\xA2 SHIFT Team Racing"},
};

inline bool SameDlcFile(const std::string& path, const char* file) {
  const size_t slash = path.find_last_of("/\\");
  const char* name = path.c_str() + (slash == std::string::npos ? 0 : slash + 1);
  if (strlen(name) != strlen(file)) return false;
  for (size_t i = 0; file[i]; i++)
    if (toupper((unsigned char)name[i]) != file[i]) return false;
  return true;
}
// The supported DLC a package (its path or file name, and its display name) is, or nullptr.
inline const SupportedDlc* FindSupportedDlc(const std::string& path, const std::string& displayName) {
  for (const SupportedDlc& d : kSupportedDlc)
    if (SameDlcFile(path, d.file) || displayName == d.name) return &d;
  return nullptr;
}

}  // namespace ps
