#pragma once

/**
 * @file
 * @brief The syntax tree of the code in the editor, kept up to date with tree-sitter
 */

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "tree_sitter/api.h"

enum ESyntaxStyle : unsigned char
{
  kStyleDefault = 0,
  kStyleComment,
  kStyleDoc,
  kStyleNumber,
  kStyleString,
  kStyleKeyword,
  kStyleBuiltin,
  kStyleWidget,
  kStyleFunction,
  kStyleCall,
  kStyleParameter,
  kStyleLibrary,
  kStyleOperator,
  kStylePunctuation,
  kStyleProcess,
  kNumSyntaxStyles
};

class SyntaxTree
{
public:
  using Range = std::pair<uint32_t, uint32_t>; // byte offsets, the end is exclusive

  SyntaxTree();
  ~SyntaxTree();
  SyntaxTree(const SyntaxTree&) = delete;
  SyntaxTree& operator=(const SyntaxTree&) = delete;

  /** Tell the tree about an edit, before the next Parse() */
  void Edit(const TSInputEdit& edit);

  /** Update the tree, reusing the parts that weren't edited */
  void Parse(const char* text, uint32_t length);

  /** @return An ESyntaxStyle for each byte */
  std::vector<char> GetStyles(uint32_t length) const;

  struct LineFold
  {
    int level = 0;
    bool header = false;
  };

  std::vector<LineFold> GetFolds(int nLines) const;

  /** @return The smallest expression that contains a range and is larger than it, or the same range if there is none */
  Range Expand(Range range) const;

  /** @return Where a name used at a position is defined, the innermost definition that contains it, or {0, 0} */
  Range FindDefinition(const char* text, const std::string& name, uint32_t usedAt) const;

  /** @return The names that are defined in the code, sorted and unique */
  std::vector<std::string> GetDefinedNames(const char* text) const;

  bool IsValid() const { return mQuery != nullptr; }

private:
  TSParser* mParser = nullptr;
  TSTree* mTree = nullptr;
  TSQuery* mQuery = nullptr;
  std::string mText; // as of the last Parse()
  std::vector<unsigned char> mCaptureStyles; // capture index -> ESyntaxStyle
};
