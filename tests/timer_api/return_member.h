// Methods that return a copy of a member, or of an element of an object
// that a reference names (#146). A move would empty the original.
#include <map>
#ifdef INCLUDE_STRING
#include <string>
#endif

struct Palette {
  std::map<std::string, std::string> code;
  Palette() { code["yellow"] = "33"; }
};

class Printer {
  Palette &palette;
  UndefinedClass &undefined;
  std::string name;

public:
  Printer(Palette &p) : palette(p), undefined(p) {}
  std::string member() { return name; }
  std::string referenced() { return palette.code["yellow"]; }
  std::string of_undefined_class() { return undefined.code["yellow"]; }
};
