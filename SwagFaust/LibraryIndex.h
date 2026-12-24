#pragma once

/**
 * @file
 * @brief The functions in the Faust libraries with their documentation, read from the comments in the .lib files
 */

#include <filesystem>
#include <map>
#include <string>
#include <vector>

class LibraryIndex
{
public:
  struct Function
  {
    std::string name;
    std::string usage; // e.g. "_ : lowpass(N,fc) : _"
    std::string doc;   // the description, one or a few lines
  };

  /** Read stdfaust.lib, and the libraries that it gives a prefix */
  void Load(const std::filesystem::path& librariesDir);

  bool IsPrefix(const std::string& prefix) const { return mLibraries.count(prefix) > 0; }

  /** @return The functions of a library by its prefix, sorted by name ignoring case */
  const std::vector<Function>& GetFunctions(const std::string& prefix) const;
  const Function* Find(const std::string& prefix, const std::string& name) const;
  const std::map<std::string, std::vector<Function>>& GetLibraries() const { return mLibraries; }

private:
  static std::vector<Function> ReadLibrary(const std::filesystem::path& file);

  std::map<std::string, std::vector<Function>> mLibraries;
};
