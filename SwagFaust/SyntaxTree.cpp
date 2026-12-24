#include "SyntaxTree.h"

#include <algorithm>
#include <cstring>

extern "C" const TSLanguage* tree_sitter_faust(void);

namespace
{
  // Based on queries/highlights.scm of tree-sitter-faust. Where several match, the last and innermost one wins
  constexpr char kHighlights[] = R"scm(
(parameters (identifier) @parameter)
(access environment: (identifier) @library)
(function_definition name: (identifier) @function)
(definition variable: (identifier) @function)
(recinition name: (identifier) @function)
(function_call (identifier) @call)
(function_call (access definition: (identifier) @call))
(access definition: (identifier) @call)
(global_metadata key: (identifier) @parameter)
(iteration current_iter: (identifier) @parameter)
((identifier) @process (#eq? @process "process"))

[(string) (fstring)] @string
[(int) (real)] @number

["exp" "log" "log10" "sqrt" "abs" "floor" "ceil" "rint" "round" "acos" "asin" "atan" "cos" "sin" "tan" "atan2"
 "int" "float" "pow" "min" "max" "fmod" "remainder" "prefix" "attach" "enable" "control" "rdtable" "rwtable"
 "select2" "select3" "lowest" "highest" "assertbounds" "inputs" "outputs" "route" "waveform"
 (par) (seq) (sum) (prod)] @builtin

["button" "checkbox" "soundfile" (vslider_type) (hslider_type) (nentry_type) (vbargraph_type) (hbargraph_type)
 (vgroup_type) (hgroup_type) (tgroup_type)] @widget

[(add) (sub) (mult) (div) (mod) (pow) (or) (and) (xor) (lshift) (rshift) (lt) (le) (gt) (ge) (eq) (neq) (delay)
 (one_sample_delay) (wire) (cut) (mem) "=" "=>" "->"] @operator
(recursive "~" @operator)
(sequential ":" @operator)
(split "<:" @operator)
(merge ":>" @operator)
(parallel "," @operator)

["import" "declare" "with" "letrec" "where" "environment" "case" "ffunction" "fconstant" "fvariable"
 (component) (library)] @keyword

[";" "." "(" ")" "[" "]" "{" "}"] @punctuation
(documentation) @doc
(comment) @comment
)scm";

  ESyntaxStyle StyleFromCapture(const std::string& name)
  {
    static constexpr std::pair<const char*, ESyntaxStyle> kNames[] = {
      {"comment", kStyleComment}, {"doc", kStyleDoc}, {"number", kStyleNumber}, {"string", kStyleString},
      {"keyword", kStyleKeyword}, {"builtin", kStyleBuiltin}, {"widget", kStyleWidget}, {"function", kStyleFunction},
      {"call", kStyleCall}, {"parameter", kStyleParameter}, {"library", kStyleLibrary}, {"operator", kStyleOperator},
      {"punctuation", kStylePunctuation}, {"process", kStyleProcess}};

    for (const auto& n : kNames)
    {
      if (name == n.first)
        return n.second;
    }

    return kStyleDefault;
  }

  /** Visits all the nodes of a tree, parents first. The visitor returns false to skip the children */
  template <typename F>
  void Walk(TSNode root, F&& visit)
  {
    TSTreeCursor cursor = ts_tree_cursor_new(root);
    bool done = false;

    while (!done)
    {
      if (visit(ts_tree_cursor_current_node(&cursor)) && ts_tree_cursor_goto_first_child(&cursor))
        continue;

      while (!ts_tree_cursor_goto_next_sibling(&cursor))
      {
        if (!ts_tree_cursor_goto_parent(&cursor))
        {
          done = true;
          break;
        }
      }
    }

    ts_tree_cursor_delete(&cursor);
  }

  bool IsType(TSNode node, const char* type) { return strcmp(ts_node_type(node), type) == 0; }

  std::string NodeText(const char* text, TSNode node)
  {
    const uint32_t start = ts_node_start_byte(node);
    return std::string(text + start, ts_node_end_byte(node) - start);
  }

  TSNode Field(TSNode node, const char* name) { return ts_node_child_by_field_name(node, name, static_cast<uint32_t>(strlen(name))); }

  /** Calls the function with each identifier that a node defines: the name of a definition or the parameters of a function */
  template <typename F>
  void ForDefinedIdentifiers(TSNode node, F&& func)
  {
    TSNode name = {};

    if (IsType(node, "function_definition") || IsType(node, "recinition"))
      name = Field(node, "name");
    else if (IsType(node, "definition"))
      name = Field(node, "variable");
    else if (IsType(node, "iteration"))
      name = Field(node, "current_iter");
    else if (IsType(node, "parameters"))
    {
      for (uint32_t i = 0; i < ts_node_named_child_count(node); i++)
      {
        if (const TSNode child = ts_node_named_child(node, i); IsType(child, "identifier"))
          func(child);
      }
      return;
    }

    if (!ts_node_is_null(name))
      func(name);
  }
}

SyntaxTree::SyntaxTree()
{
  mParser = ts_parser_new();
  ts_parser_set_language(mParser, tree_sitter_faust());

  uint32_t errorOffset = 0;
  TSQueryError error = TSQueryErrorNone;
  mQuery = ts_query_new(tree_sitter_faust(), kHighlights, static_cast<uint32_t>(strlen(kHighlights)), &errorOffset, &error);

  if (mQuery)
  {
    for (uint32_t i = 0; i < ts_query_capture_count(mQuery); i++)
    {
      uint32_t length = 0;
      const char* name = ts_query_capture_name_for_id(mQuery, i, &length);
      mCaptureStyles.push_back(StyleFromCapture(std::string(name, length)));
    }
  }
}

SyntaxTree::~SyntaxTree()
{
  if (mQuery)
    ts_query_delete(mQuery);
  if (mTree)
    ts_tree_delete(mTree);
  ts_parser_delete(mParser);
}

void SyntaxTree::Edit(const TSInputEdit& edit)
{
  if (mTree)
    ts_tree_edit(mTree, &edit);
}

void SyntaxTree::Parse(const char* text, uint32_t length)
{
  TSTree* pTree = ts_parser_parse_string(mParser, mTree, text, length);

  if (mTree)
    ts_tree_delete(mTree);

  mTree = pTree;
  mText.assign(text, length);
}

std::vector<char> SyntaxTree::GetStyles(uint32_t length) const
{
  std::vector<char> styles(length, kStyleDefault);

  if (!mTree || !mQuery)
    return styles;

  TSQueryCursor* pCursor = ts_query_cursor_new();
  ts_query_cursor_exec(pCursor, mQuery, ts_tree_root_node(mTree));
  TSQueryMatch match;
  uint32_t captureIdx = 0;

  while (ts_query_cursor_next_capture(pCursor, &match, &captureIdx))
  {
    const TSQueryCapture& capture = match.captures[captureIdx];
    const uint32_t start = std::min(ts_node_start_byte(capture.node), length);
    const uint32_t end = std::min(ts_node_end_byte(capture.node), length);
    const unsigned char style = mCaptureStyles[capture.index];

    // tree-sitter leaves predicates to its user. This is the only one in the query
    if (style == kStyleProcess && (end - start != 7 || mText.compare(start, 7, "process") != 0))
      continue;

    std::fill(styles.begin() + start, styles.begin() + end, static_cast<char>(style));
  }

  ts_query_cursor_delete(pCursor);
  return styles;
}

std::vector<SyntaxTree::LineFold> SyntaxTree::GetFolds(int nLines) const
{
  std::vector<LineFold> folds(nLines);

  if (!mTree)
    return folds;

  static constexpr const char* kFoldable[] = {"definition", "function_definition", "with_environment", "letrec_environment", "environment",
                                              "rec_environment", "rules", "comment", "documentation", "group"};

  Walk(ts_tree_root_node(mTree), [&](TSNode node) {
    const int first = static_cast<int>(ts_node_start_point(node).row);
    const int last = static_cast<int>(ts_node_end_point(node).row);

    if (last <= first)
      return false; // nothing inside it can span lines either

    const bool foldable = std::any_of(std::begin(kFoldable), std::end(kFoldable), [node](const char* type) { return IsType(node, type); });

    // Only the outermost node that starts on a line folds it
    if (foldable && first < nLines && !folds[first].header)
    {
      folds[first].header = true;
      for (int i = first + 1; i <= last && i < nLines; i++)
        folds[i].level++;
    }

    return true;
  });

  return folds;
}

SyntaxTree::Range SyntaxTree::Expand(Range range) const
{
  if (!mTree)
    return range;

  TSNode node = ts_node_descendant_for_byte_range(ts_tree_root_node(mTree), range.first, range.second);

  while (!ts_node_is_null(node))
  {
    const Range r {ts_node_start_byte(node), ts_node_end_byte(node)};

    if (r.first <= range.first && r.second >= range.second && r != range)
      return r;

    node = ts_node_parent(node);
  }

  return range;
}

SyntaxTree::Range SyntaxTree::FindDefinition(const char* text, const std::string& name, uint32_t usedAt) const
{
  Range best {0, 0};

  if (!mTree)
    return best;

  uint32_t bestScope = UINT32_MAX;

  Walk(ts_tree_root_node(mTree), [&](TSNode node) {
    ForDefinedIdentifiers(node, [&](TSNode identifier) {
      if (NodeText(text, identifier) != name)
        return;

      // A definition is visible in the node that it is in: the program, the braces of a with {}, or the function of a parameter.
      // The scope of a with {} is the expression in front of it too
      TSNode scope = IsType(node, "iteration") ? node : ts_node_parent(node);

      if (!ts_node_is_null(scope) && IsType(scope, "environment"))
        scope = ts_node_parent(scope);

      if (ts_node_is_null(scope))
        return;

      const uint32_t start = ts_node_start_byte(scope), end = ts_node_end_byte(scope);
      const bool isProgram = ts_node_is_null(ts_node_parent(scope));

      if ((isProgram || (start <= usedAt && usedAt <= end)) && end - start < bestScope)
      {
        bestScope = end - start;
        best = {ts_node_start_byte(identifier), ts_node_end_byte(identifier)};
      }
    });
    return true;
  });

  return best;
}

std::vector<std::string> SyntaxTree::GetDefinedNames(const char* text) const
{
  std::vector<std::string> names;

  if (mTree)
  {
    Walk(ts_tree_root_node(mTree), [&](TSNode node) {
      ForDefinedIdentifiers(node, [&](TSNode identifier) { names.push_back(NodeText(text, identifier)); });
      return true;
    });
  }

  std::sort(names.begin(), names.end());
  names.erase(std::unique(names.begin(), names.end()), names.end());
  return names;
}
