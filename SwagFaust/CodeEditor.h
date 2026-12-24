#pragma once

/**
 * @file
 * @brief A native code editor for Faust: Scintilla for the editing, coloured and folded from a tree-sitter syntax tree
 */

#include <windows.h>

#include <functional>
#include <memory>
#include <string>

#include "LibraryIndex.h"

class CodeEditor
{
public:
  CodeEditor();
  ~CodeEditor();
  CodeEditor(const CodeEditor&) = delete;
  CodeEditor& operator=(const CodeEditor&) = delete;

  /** Create the windows inside a parent window. They are destroyed with the parent, or with Close() */
  bool Open(HWND parent);
  void Close();
  bool IsOpen() const;

  /** @param bounds The position in the parent, in pixels
   * @param scale Pixels per point of the surrounding UI, so the text has the size of the rest */
  void SetBounds(const RECT& bounds, float scale);

  /** Replaces the text and forgets the undo history */
  void SetText(const std::string& text);
  std::string GetText() const;

  /** Mark a line, with the message below it. @param line 1-based */
  void ShowError(int line, const std::string& message);
  void ClearError();
  void GoToLine(int line);

  /** The functions offered by autocomplete and shown in tooltips. It must outlive the editor */
  void SetLibraryIndex(const LibraryIndex* pIndex);

  std::function<void()> mOnChange;
  std::function<void()> mOnCompile; // Ctrl+Enter

private:
  struct Impl;
  std::unique_ptr<Impl> mImpl;
};
