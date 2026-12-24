// Tests SyntaxTree and LibraryIndex without a window: editor_test <libraries folder>
#include "../LibraryIndex.h"
#include "../SyntaxTree.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

static int sFailures = 0;
static void Check(bool ok, const char* what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what); sFailures += !ok; }

int main(int argc, char** argv)
{
  const std::string code = "import(\"stdfaust.lib\");\n// note\ngain = hslider(\"gain\", 0.5, 0, 1, 0.01);\nfilt(fc) = fi.lowpass(2, fc) : *(g)\nwith {\n  g = gain * 2;\n};\nprocess = par(i, 2, filt(500)) : _,_;\n";
  SyntaxTree tree;
  Check(tree.IsValid(), "the highlighting query compiles");
  tree.Parse(code.c_str(), (uint32_t) code.size());
  auto styles = tree.GetStyles((uint32_t) code.size());
  auto at = [&](const char* s, int skip = 0) { return styles[code.find(s) + skip]; };
  for (size_t i = 0; i < code.size(); i++) putchar(code[i] == '\n' ? '\n' : 'a' + styles[i]);
  Check(at("import") == kStyleKeyword, "import");
  Check(at("// note") == kStyleComment, "comment");
  Check(at("hslider") == kStyleWidget, "hslider");
  Check(at("0.5") == kStyleNumber, "number");
  Check(at("\"gain\"") == kStyleString, "string");
  Check(at("filt(fc)") == kStyleFunction, "definition");
  Check(at("filt(fc)", 5) == kStyleParameter, "parameter");
  Check(at("fi.lowpass") == kStyleLibrary, "library prefix");
  Check(at("fi.lowpass", 3) == kStyleCall, "library function");
  Check(at("with") == kStyleKeyword, "with");
  Check(at("process") == kStyleProcess, "process");
  Check(at("par(") == kStyleBuiltin, "par");
  Check(at("filt(500)") == kStyleCall, "call");
  auto folds = tree.GetFolds(8);
  for (auto& f : folds) printf("%d%s ", f.level, f.header ? "H" : "");
  puts("");
  Check(folds[3].header && folds[5].level > 0 && folds[7].level == 0, "folds the function");
  const uint32_t use = (uint32_t) code.find("gain * 2");
  Check(tree.FindDefinition(code.c_str(), "gain", use).first == code.find("gain ="), "finds a global definition");
  Check(tree.FindDefinition(code.c_str(), "g", (uint32_t) code.find("g)\nwith")).first == code.find("g = gain"), "finds a local definition");
  Check(tree.FindDefinition(code.c_str(), "fc", (uint32_t) code.find("fc) : *")).first == code.find("fc) = "), "finds a parameter");
  auto r = tree.Expand({use, use + 4});
  Check(code.substr(r.first, r.second - r.first) == "gain * 2", "expands to the expression");
  std::string all; for (auto& n : tree.GetDefinedNames(code.c_str())) all += n + " ";
  Check(all == "fc filt g gain i process ", all.c_str());

  // An incremental edit gives the same result as parsing from scratch
  std::string edited = code; const uint32_t pos = (uint32_t) code.find("500"); edited.insert(pos, "1 + ");
  const uint32_t row = 7, col = pos - (uint32_t) code.find("process");
  tree.Edit({pos, pos, pos + 4, {row, col}, {row, col}, {row, col + 4}});
  tree.Parse(edited.c_str(), (uint32_t) edited.size());
  SyntaxTree fresh; fresh.Parse(edited.c_str(), (uint32_t) edited.size());
  Check(tree.GetStyles((uint32_t) edited.size()) == fresh.GetStyles((uint32_t) edited.size()), "incremental edits match");

  auto t = std::chrono::steady_clock::now();
  LibraryIndex index; index.Load(argv[1]);
  printf("      index: %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
  size_t n = 0, documented = 0; for (auto& l : index.GetLibraries()) for (auto& f : l.second) { n++; documented += !f.doc.empty(); }
  printf("      %zu libraries, %zu functions, %zu documented\n", index.GetLibraries().size(), n, documented);
  const auto* lp = index.Find("fi", "lowpass");
  Check(lp && lp->usage == "_ : lowpass(N,fc) : _" && lp->doc.find("Butterworth") != std::string::npos, "documents fi.lowpass");

  std::ifstream f(std::string(argv[1]) + "/filters.lib", std::ios::binary); std::stringstream s; s << f.rdbuf(); const std::string big = s.str();
  t = std::chrono::steady_clock::now(); fresh.Parse("", 0); SyntaxTree b; b.Parse(big.c_str(), (uint32_t) big.size());
  auto mid = std::chrono::steady_clock::now(); b.GetStyles((uint32_t) big.size()); b.GetFolds(5000);
  auto end = std::chrono::steady_clock::now();
  printf("      filters.lib, %zu KB: parse %.1f ms, style %.1f ms\n", big.size() / 1024, std::chrono::duration<double, std::milli>(mid - t).count(), std::chrono::duration<double, std::milli>(end - mid).count());
  printf("%d failure(s)\n", sFailures);
  return sFailures;
}
