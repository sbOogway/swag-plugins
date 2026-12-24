#include "LibraryIndex.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>

namespace
{
  bool IsIdentifierChar(char c) { return isalnum(static_cast<unsigned char>(c)) || c == '_'; }

  std::string Trim(const std::string& s)
  {
    const size_t start = s.find_first_not_of(" \t\r");
    return start == std::string::npos ? "" : s.substr(start, s.find_last_not_of(" \t\r") - start + 1);
  }

  bool LessNoCase(const std::string& a, const std::string& b)
  {
    const int c = _stricmp(a.c_str(), b.c_str());
    return c != 0 ? c < 0 : a < b;
  }
}

void LibraryIndex::Load(const std::filesystem::path& librariesDir)
{
  mLibraries.clear();
  std::ifstream file(librariesDir / "stdfaust.lib");
  std::string line;

  // Lines like: fi = library("filters.lib");
  while (std::getline(file, line))
  {
    const size_t equals = line.find('=');
    const size_t open = line.find("library(\"");

    if (equals == std::string::npos || open == std::string::npos || open < equals || line.compare(0, 2, "//") == 0)
      continue;

    const size_t nameStart = open + strlen("library(\"");
    const size_t nameEnd = line.find('"', nameStart);

    // "sf" is all the libraries at once, which would be a list of everything
    if (const std::string prefix = Trim(line.substr(0, equals)); nameEnd != std::string::npos && prefix != "sf")
      mLibraries[prefix] = ReadLibrary(librariesDir / line.substr(nameStart, nameEnd - nameStart));
  }
}

std::vector<LibraryIndex::Function> LibraryIndex::ReadLibrary(const std::filesystem::path& path)
{
  // A documented function starts with a line like //-----`(fi.)lowpass`-----, or several names: `(fi.)a`, `(fi.)b`.
  // The description follows, then "#### Usage" with an example in a ``` block
  std::map<std::string, Function> functions;
  std::ifstream file(path);
  std::string line;
  std::vector<std::string> names;
  std::string doc, usage;
  bool inUsage = false, inCode = false, docDone = false;

  auto flush = [&]() {
    for (const auto& name : names)
      functions[name] = {name, usage, Trim(doc)};
    names.clear();
    doc.clear();
    usage.clear();
    inUsage = inCode = docDone = false;
  };

  while (std::getline(file, line))
  {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();

    if (line.compare(0, 2, "//") == 0)
    {
      const size_t tick = line.find('`');

      if (line.compare(2, 3, "---") == 0 && tick != std::string::npos)
      {
        flush();

        for (size_t start = tick; start != std::string::npos;)
        {
          const size_t end = line.find('`', start + 1);
          if (end == std::string::npos)
            break;

          std::string name = line.substr(start + 1, end - start - 1);
          if (const size_t bracket = name.find(')'); !name.empty() && name[0] == '(' && bracket != std::string::npos)
            name = name.substr(bracket + 1);
          if (!name.empty() && std::all_of(name.begin(), name.end(), IsIdentifierChar))
            names.push_back(name);

          start = line.find('`', end + 1);
        }
        continue;
      }

      if (names.empty())
        continue;

      const std::string text = Trim(line.substr(2));

      if (text.compare(0, 3, "```") == 0)
      {
        inCode = !inCode;
        if (!inCode && !usage.empty())
          inUsage = false;
      }
      else if (text.compare(0, 4, "####") == 0)
      {
        inUsage = text.find("Usage") != std::string::npos && usage.empty();
        docDone = true;
      }
      else if (inCode && inUsage)
      {
        if (!text.empty())
          usage += (usage.empty() ? "" : "\n") + text;
      }
      else if (!docDone && !inCode)
      {
        if (text.empty())
          docDone = !doc.empty();
        else if (text.compare(0, 3, "---") != 0)
          doc += (doc.empty() ? "" : "\n") + text;
      }
    }
    else if (!line.empty() && (isalpha(static_cast<unsigned char>(line[0])) || line[0] == '_'))
    {
      flush();

      // Definitions without documentation, that start a line: name = ... or name(a, b) = ...
      size_t end = 0;
      while (end < line.size() && IsIdentifierChar(line[end]))
        end++;

      const std::string name = line.substr(0, end);
      size_t next = line.find_first_not_of(" \t", end);
      std::string params;

      if (next != std::string::npos && line[next] == '(')
      {
        const size_t close = line.find(')', next);
        if (close == std::string::npos)
          continue;
        params = line.substr(next, close - next + 1);
        next = line.find_first_not_of(" \t", close + 1);
      }

      if (next != std::string::npos && line[next] == '=' && line.find("library(") == std::string::npos && !functions.count(name))
        functions[name] = {name, name + params, ""};
    }
  }

  flush();

  std::vector<Function> result;
  for (auto& f : functions)
    result.push_back(std::move(f.second));

  std::sort(result.begin(), result.end(), [](const Function& a, const Function& b) { return LessNoCase(a.name, b.name); });
  return result;
}

const std::vector<LibraryIndex::Function>& LibraryIndex::GetFunctions(const std::string& prefix) const
{
  static const std::vector<Function> sEmpty;
  const auto it = mLibraries.find(prefix);
  return it == mLibraries.end() ? sEmpty : it->second;
}

const LibraryIndex::Function* LibraryIndex::Find(const std::string& prefix, const std::string& name) const
{
  for (const auto& f : GetFunctions(prefix))
  {
    if (f.name == name)
      return &f;
  }

  return nullptr;
}
