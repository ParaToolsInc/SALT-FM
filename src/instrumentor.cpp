#include <sstream>

#include <ryml_all.hpp>
#include "config_file.hpp"
#include "instrumentor.hpp"
#include "clang/AST/ASTConsumer.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/ASTTypeTraits.h"
#include "clang/AST/Type.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/Basic/Linkage.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Frontend/CompilerInstance.h"
#include "clang/Frontend/FrontendAction.h"
#include "clang/Lex/Lexer.h"
#include "clang/Parse/ParseAST.h"
#include "clang/Sema/Sema.h"
#include "clang/Tooling/CommonOptionsParser.h"
#include "llvm/ADT/IntrusiveRefCntPtr.h"
#include "llvm/Config/llvm-config.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <iostream>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <vector>
#include <sys/stat.h>

#include "dprint.hpp"
#include "output_file.hpp"
#include "selectfile.hpp"
#include "sema_fabricator.hpp"

using namespace clang;

#include "clang_header_includes.h"

extern const char* loc_typ_strs[NUM_LOC_TYPES];

const std::string file_get_contents(FILE *fp)
{
    char *buffer = 0;
    long length;
    fseek (fp, 0, SEEK_END);
    length = ftell(fp);
    fseek (fp, 0, SEEK_SET);
    buffer = (char *) malloc(length);
    if (buffer)
    {
        fread (buffer, 1, length, fp);
    }
    return std::string(buffer);
}

const char *loc_typ_strs[NUM_LOC_TYPES] = {"begin func", "return", "multiline return", "exit"};

static std::vector<inst_loc *> inst_locs;
std::vector<std::string> files_to_go;
std::vector<std::string> files_skipped;

std::string makeFuncAndTimerNames(FunctionDecl *func, ASTContext *context, SourceManager &src_mgr,
                                  std::string &func_name, std::string &timer_name);

// Exit with an error naming `file` and the reason when `failed`.
static void exit_if_io_failed(bool failed, const char *what, const std::string &file)
{
    if (failed)
    {
        const int err = errno;
        llvm::errs() << "ERROR: Could not " << what << " " << file << ": " << std::strerror(err) << "\n";
        std::exit(EXIT_FAILURE);
    }
}

// `path` made absolute and without `.` or `..` components, so that a
// source named on the command line compares equal to Clang's name for it
static std::string normal_path(const std::string &path)
{
    llvm::SmallString<256> result(path);
    llvm::sys::fs::make_absolute(result);
    llvm::sys::path::remove_dots(result, /*remove_dot_dot=*/true);
    return std::string(result);
}

// The sources that Clang parsed as C++, as normal_path() gives them
static std::set<std::string> cxx_sources;

// The configuration file, parsed on the first call. Exits with an error
// when it cannot be read or parsed, lacks `include`, or has a bad value.
static const ryml::Tree &config()
{
    static const ryml::Tree tree = []
    {
        ryml::Tree parsed = read_config_file(configfile);
        check_config_key(parsed.crootref(), "include", configfile);
        // Only the log line uses `instrumentation`
        check_config_key(parsed.crootref(), "instrumentation", configfile, nullptr, true);
        check_config_key(parsed.crootref(), "main_setup_insert", configfile, nullptr, true);
        check_config_key(parsed.crootref(), "main_setup_insert_noargs", configfile, nullptr, true);
        return parsed;
    }();
    return tree;
}

static const std::vector<const char *> c_api_keys{"main_insert", "function_begin_insert", "function_end_insert"};
static const std::vector<const char *> cxx_api_keys{"main_insert_scope", "function_begin_insert_scope"};

// Whether the configuration file has the timer code for TAU's C++ API.
// Warns once when it does not.
static bool has_cxx_api_keys()
{
    static const bool found = []
    {
        for (const char *key : cxx_api_keys)
        {
            if (check_config_key(config().crootref(), key, configfile, nullptr, true).invalid())
            {
                llvm::errs() << "WARNING: '" << key << "' key not found in the configuration file\n"
                             << "  " << configfile << "\n"
                             << "  SALT-FM uses the timer code for C in C++ sources instead. The output can\n"
                             << "  miss timer stops, empty a returned member, or fail to compile. To use\n"
                             << "  timers that stop at the end of their scope, add 'main_insert_scope' and\n"
                             << "  'function_begin_insert_scope'.\n";
                return false;
            }
        }
        return true;
    }();
    return found;
}

// Whether the timer code of `source`, as normal_path() gives it, uses
// TAU's C++ API: as --tau_use_cxx_api says, or else if Clang parsed it as
// C++ and the configuration file has that code
static bool uses_cxx_api(const std::string &source)
{
    if (use_cxx_api.getNumOccurrences() > 0)
    {
        return use_cxx_api;
    }
    return cxx_sources.count(source) > 0 && has_cxx_api_keys();
}

// only works for inst_locs that are in the same file
static bool comp_inst_loc(inst_loc *first, inst_loc *second)
{
    if (first->line != second->line)
    {
        return first->line < second->line;
    }
    else if (first->col != second->col)
    {
        return first->col < second->col;
    }
    else
    { // SOME PEOPLE have functions that are just {} so we need to make sure begin comes before return
        return first->kind < second->kind;
    }
}

static bool eq_inst_loc(inst_loc *first, inst_loc *second)
{
    if (first->line == second->line && first->col == second->col && first->kind == second->kind &&
        strcmp(first->func_name, second->func_name) == 0)
    {
        return true;
    }
    return false;
}

void dump_inst_loc(inst_loc *loc)
{
    DPRINT("\tLine:                 %d\n", loc->line);
    DPRINT("\tCol:                    %d\n", loc->col);
    DPRINT("\tKind:                 %s\n", loc_typ_strs[loc->kind]);
    DPRINT("\tRet type:         %s\n", loc->return_type);
    DPRINT("\tName:                 \"%s\"\n", loc->func_name);
    DPRINT("\tTimer:                    %s\n", loc->full_timer_name);
    DPRINT("\tHas args:         %s\n", loc->has_args ? "Yes" : "No");
    DPRINT("\tIs ret ptr:     %s\n", loc->is_return_ptr ? "Yes" : "No");
    DPRINT("\tNeeds move:     %s\n", loc->needs_move ? "Yes" : "No");
    DPRINT("\tSkip:                 %s\n", loc->skip ? "Yes" : "No");
}

void dump_inst_loc(inst_loc *loc, int n)
{
    DPRINT("location %d\n", n);
    dump_inst_loc(loc);
}

void dump_inst_loc(inst_loc *loc, int n, bool (*filter)(inst_loc *))
{
    if (filter(loc))
    {
        DPRINT("location %d\n", n);
        dump_inst_loc(loc);
    }
}

void dump_all_locs()
{
    for (int i = 0; i < inst_locs.size(); i++)
    {
        dump_inst_loc(inst_locs[i], i);
    }
}

void dump_all_locs(std::vector<inst_loc *> locs)
{
    for (int i = 0; i < locs.size(); i++)
    {
        dump_inst_loc(locs[i], i);
    }
}

void dump_all_locs(bool (*filter)(inst_loc *))
{
    for (int i = 0; i < inst_locs.size(); i++)
    {
        dump_inst_loc(inst_locs[i], i, filter);
    }
}

// Appends the main code lines `lines` to `code`
static void append_main_code(ryml::ConstNodeRef lines, inst_loc *loc, std::string &code)
{
    for (ryml::ConstNodeRef const& child : lines.children())
    {
        std::stringstream ss;
        ss << child.val();
        code += ReplacePhrase(ss.str(), "${full_timer_name}", Lexer::Stringify(loc->full_timer_name)) + "\n";
    }
}

void make_begin_func_code(inst_loc *loc, std::string &code, ryml::Tree yaml_tree, const bool use_cxx_api=false)
{
    /* dump the location */
    /* dump_inst_loc(loc); */
    if (strcmp(loc->func_name, "main") == 0)
    {
        // main gets its setup code even when the SIF removes its timer. A
        // main without parameters gets main_setup_insert_noargs if given.
        ryml::ConstNodeRef root = yaml_tree.crootref();
        ryml::ConstNodeRef setup;
        if (!loc->has_args)
        {
            setup = root.find_child("main_setup_insert_noargs");
        }
        if (setup.invalid())
        {
            setup = root.find_child("main_setup_insert");
        }
        if (!setup.invalid())
        {
            append_main_code(setup, loc, code);
        }
    }
    if (!loc->skip)
    {
        if (strcmp(loc->func_name, "main") == 0 )
        {
            // Insert main's timer
            append_main_code(yaml_tree[use_cxx_api ? "main_insert_scope" : "main_insert"], loc, code);
        }
        else
        {
            // Insert on function begin insert
            for (ryml::NodeRef const& child : yaml_tree[use_cxx_api ? "function_begin_insert_scope" : "function_begin_insert"].children())
            {
                std::stringstream ss;
                ss << child.val();
                std::string updated_str;
                updated_str  = ReplacePhrase(ss.str(), "${full_timer_name}", Lexer::Stringify(loc->full_timer_name));
                code += updated_str + "\n";
            }
        }
    }
}

// Whether a `return` statement starts at column `col` of `line`; else the
// point is the closing brace of the function
static bool is_return_at(const std::string &line, size_t col)
{
    return line.find("return", col) == col;
}

// Appends the code for the end point `loc`: a `return` statement, which
// runs from column `loc->col` of `line` to its `;` at `last_pos`, or the
// closing brace
void make_end_func_code(inst_loc *loc, std::string &code, std::string &line, size_t last_pos,
                        ryml::Tree yaml_tree)
{
    if (!is_return_at(line, loc->col))
    {
        // don't put anything in for non-void functions missing explicit return
        // if we have int main() with no explicit return, use -optDisable hack
        // -glares at cmake-
        if (std::string(loc->return_type).find("void") == std::string::npos)
        {
            return;
        }
        else
        {
            // if it is void, put in stop just in case
            // Insert on function begin insert
            for (ryml::NodeRef const& child : yaml_tree["function_end_insert"].children())
            {
                std::stringstream ss;
                ss << child.val();
                std::string updated_str;
                updated_str  = ReplacePhrase(ss.str(), "${full_timer_name}", Lexer::Stringify(loc->full_timer_name));
                code += "\t" + updated_str + "\n";
            }
            return;
        }
    }
    // types are harder, need to pull the arg to return before the stop in case it does things
    else
    {
        // The text of the statement after `return`
        const size_t first_pos = loc->col + 6;
        if (line.find_first_not_of(" \t\r\n\v\f", first_pos) == last_pos)
        {
            // also throw in brackets in case SOMEONE didn't put brackets around their if
            // Insert on function begin insert
            for (ryml::NodeRef const& child : yaml_tree["function_end_insert"].children())
            {
                std::stringstream ss;
                ss << child.val();
                std::string updated_str;
                updated_str  = ReplacePhrase(ss.str(), "${full_timer_name}", Lexer::Stringify(loc->full_timer_name));
                code += "\t{" + updated_str + " ";
            }
            code += "return;}\n";
            return;
        }
        else
        {
            // special case void*
            if (std::string(loc->return_type).find("void") != std::string::npos && !loc->is_return_ptr)
            {
                code += "\t{ ";
                code += line.substr(first_pos, last_pos - first_pos + 1);

                // Insert on function begin insert
                for (ryml::NodeRef const& child : yaml_tree["function_end_insert"].children())
                {
                    std::stringstream ss;
                    ss << child.val();
                    std::string updated_str;
                    updated_str  = ReplacePhrase(ss.str(), "${full_timer_name}", Lexer::Stringify(loc->full_timer_name));
                    code += " " + updated_str + " ";
                }
                code += "return; }\n";
            }
            // special case if we need to throw in a std::move because of copy assign shenanigans
            else if (loc->needs_move)
            {
                code += "\t{ ";
                code += loc->return_type;
                code += " inst_ret_val = std::move(";
                // no +1, don't want semicolon
                code += line.substr(first_pos, last_pos - first_pos);
                code += "); ";

                 // Insert on function begin insert
                for (ryml::NodeRef const& child : yaml_tree["function_end_insert"].children())
                {
                    std::stringstream ss;
                    ss << child.val();
                    std::string updated_str;
                    updated_str  = ReplacePhrase(ss.str(), "${full_timer_name}", Lexer::Stringify(loc->full_timer_name));
                    code += " " + updated_str + " ";
                }
                code += "return inst_ret_val; }\n";
            }
            // general case for typed returns
            else
            {
                code += "\t{ ";
                code += loc->return_type;
                code += " inst_ret_val = ";
                // +1 to catch the semicolon too
                code += line.substr(first_pos, last_pos - first_pos + 1);

                 // Insert on function begin insert
                for (ryml::NodeRef const& child : yaml_tree["function_end_insert"].children())
                {
                    std::stringstream ss;
                    ss << child.val();
                    std::string updated_str;
                    updated_str  = ReplacePhrase(ss.str(), "${full_timer_name}", Lexer::Stringify(loc->full_timer_name));
                    code += " " + updated_str + " ";
                }
                code += "return inst_ret_val; }\n";
            }
            return;
        }
    }
}

// The name that SIF routine entries match: the timer name before its
// source location, e.g. "void f(int)" for "void f(int)  [{f.c} ...]".
static std::string selectName(const std::string &timer_name)
{
    std::string name = timer_name.substr(0, timer_name.find(" [{"));
    name.erase(name.find_last_not_of(' ') + 1);
    return name;
}

// returns true if function matches something in list
bool check_func_against_list(std::list<std::string> list, FunctionDecl *func, ASTContext *context,
                             SourceManager &src_mgr)
{
    std::string func_name;
    std::string timer_name;
    makeFuncAndTimerNames(func, context, src_mgr, func_name, timer_name);
    return routineInList(list, selectName(timer_name));
}

// Whether an entry of `list` is the name of `func`, as written, with no
// wildcard match
static bool namedInList(const std::list<std::string> &list, FunctionDecl *func, ASTContext *context,
                        SourceManager &src_mgr)
{
    if (list.empty())
    {
        return false;
    }
    std::string func_name;
    std::string timer_name;
    makeFuncAndTimerNames(func, context, src_mgr, func_name, timer_name);
    return std::find(list.begin(), list.end(), selectName(timer_name)) != list.end();
}

// Strip the elaborations the semantic type printer introduces
static std::string cleanSemanticTypeName(std::string name)
{
    while (name.find("class ") != std::string::npos)
    {
        name.erase(name.find("class "), 6);
    }
    while (name.find("enum ") != std::string::npos)
    {
        name.erase(name.find("enum "), 5);
    }
    while (name.find("_Bool") != std::string::npos)
    {
        name.replace(name.find("_Bool"), 5, "bool");
    }
    return name;
}

// Extract the raw source text of a declarator with its name token spliced out
static std::optional<std::string> extractDeclaratorText(SourceRange range,
                                                        SourceLocation name_loc,
                                                        SourceLocation cut_loc,
                                                        const SourceManager &src_mgr,
                                                        const LangOptions &lang_opts)
{
    if (range.isInvalid())
    {
        return std::nullopt;
    }
    bool failed = false;
    auto charText = [&](SourceLocation begin, SourceLocation end) -> std::string
    {
        bool invalid = false;
        llvm::StringRef text = Lexer::getSourceText(
            CharSourceRange::getCharRange(begin, end), src_mgr, lang_opts, &invalid);
        failed = failed || invalid;
        return text.str();
    };
    SourceLocation end_loc = cut_loc.isValid()
                                 ? cut_loc
                                 : Lexer::getLocForEndOfToken(range.getEnd(), 0, src_mgr, lang_opts);
    if (end_loc.isInvalid())
    {
        return std::nullopt;
    }
    std::string raw;
    if (name_loc.isInvalid())
    {
        raw = charText(range.getBegin(), end_loc);
    }
    else
    {
        raw = charText(range.getBegin(), name_loc);
        SourceLocation after_name = Lexer::getLocForEndOfToken(name_loc, 0, src_mgr, lang_opts);
        if (after_name.isValid() && src_mgr.isBeforeInTranslationUnit(after_name, end_loc))
        {
            raw += charText(after_name, end_loc);
        }
    }
    if (failed)
    {
        return std::nullopt;
    }
    return raw;
}

// Strip comments to remove comments inline in function declaration
static std::string stripComments(const std::string &text)
{
    std::string result;
    for (size_t i = 0; i < text.size();)
    {
        if (text[i] == '/' && i + 1 < text.size() && text[i + 1] == '*')
        {
            size_t end = text.find("*/", i + 2);
            i = (end == std::string::npos) ? text.size() : end + 2;
            result += ' ';
            continue;
        }
        if (text[i] == '/' && i + 1 < text.size() && text[i + 1] == '/')
        {
            size_t end = text.find('\n', i + 2);
            i = (end == std::string::npos) ? text.size() : end;
            result += ' ';
            continue;
        }
        result += text[i++];
    }
    return result;
}

// Collapse whitespace runs to single spaces
static std::string collapseWhitespace(const std::string &text)
{
    std::string result;
    bool in_whitespace = false;
    for (char c : text)
    {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r')
        {
            in_whitespace = true;
            continue;
        }
        if (in_whitespace && !result.empty())
        {
            result += ' ';
        }
        in_whitespace = false;
        result += c;
    }
    return result;
}

// Escape '\' and '"' so the text can be embedded in generated TAU_PROFILE_TIMER("...") string literal.
static std::string escapeForStringLiteral(const std::string &text)
{
    std::string result;
    for (char c : text)
    {
        if (c == '\\' || c == '"')
        {
            result += '\\';
        }
        result += c;
    }
    return result;
}

// Reconstruct the source-spelled text of a declarator's type
static std::optional<std::string> spelledTypeText(SourceRange range,
                                                  SourceLocation name_loc,
                                                  SourceLocation cut_loc,
                                                  const SourceManager &src_mgr,
                                                  const LangOptions &lang_opts)
{
    std::optional<std::string> raw =
        extractDeclaratorText(range, name_loc, cut_loc, src_mgr, lang_opts);
    if (!raw)
    {
        return std::nullopt;
    }
    std::string clean = collapseWhitespace(stripComments(*raw));
    // Drop a trailing '=' left over from a removed default argument
    while (!clean.empty() && (clean.back() == '=' || clean.back() == ' '))
    {
        clean.pop_back();
    }
    if (clean.empty())
    {
        return std::nullopt;
    }
    return escapeForStringLiteral(clean);
}

static std::optional<std::string> spelledParamType(const ParmVarDecl *param,
                                                   const SourceManager &src_mgr,
                                                   const LangOptions &lang_opts)
{
    SourceLocation name_loc;
    if (!param->getDeclName().isEmpty())
    {
        name_loc = param->getLocation();
    }
    SourceLocation cut_loc;
    if (param->hasDefaultArg() || param->hasUnparsedDefaultArg() ||
        param->hasUninstantiatedDefaultArg())
    {
        SourceRange default_range = param->getDefaultArgRange();
        if (default_range.isValid())
        {
            cut_loc = default_range.getBegin();
        }
    }
    return spelledTypeText(param->getSourceRange(), name_loc, cut_loc, src_mgr, lang_opts);
}

static std::string spelledOrSemantic(std::optional<std::string> spelled, QualType semantic)
{
    if (spelled && !spelled->empty())
    {
        return *spelled;
    }
    return cleanSemanticTypeName(semantic.getAsString());
}

// Assemble a signature using spelled text for the return type
// when the function is invalid and for each
// parameter that is invalid or belongs to an invalid function.
static std::string spelledSignature(FunctionDecl *func, SourceManager &src_mgr,
                                    const LangOptions &lang_opts)
{
    const bool func_invalid = func->isInvalidDecl();
    std::string ret_str = spelledOrSemantic(
        func_invalid ? spelledTypeText(func->getReturnTypeSourceRange(), SourceLocation(),
                                       SourceLocation(), src_mgr, lang_opts)
                     : std::nullopt,
        func->getReturnType());
    std::string params;
    for (const ParmVarDecl *param : func->parameters())
    {
        if (!params.empty())
        {
            params += ", ";
        }
        params += spelledOrSemantic((func_invalid || param->isInvalidDecl())
                                        ? spelledParamType(param, src_mgr, lang_opts)
                                        : std::nullopt,
                                    param->getType());
    }
    if (params.empty())
    {
        params = func->isVariadic() ? "..." : "void";
    }
    else if (func->isVariadic())
    {
        params += ", ...";
    }
    const char *sep = (!ret_str.empty() && (ret_str.back() == '*' || ret_str.back() == '&'))
                          ? ""
                          : " ";
    return ret_str + sep + "(" + params + ")";
}

static bool useSpelledSignature(const FunctionDecl *func)
{
    if (!fabricate_unknown_types)
    {
        return false;
    }
    if (func->isInvalidDecl())
    {
        return true;
    }
    for (const ParmVarDecl *param : func->parameters())
    {
        if (param->isInvalidDecl())
        {
            return true;
        }
    }
    return false;
}

// A file, line, and column, as compiler messages give them
struct src_pos
{
    std::string file;
    unsigned line;
    unsigned col;
};

// The computed file, line, and column of the place where the text of `loc` is
// written, as in compiler messages, or, if Clang has none, its file and
// physical line and column. Clang calls that place the spelling location: in
// the `#define` directive for a token of a macro body, at the macro call for a
// token of a macro argument, else `loc` itself.
static src_pos presumedPos(const SourceManager &src_mgr, SourceLocation loc)
{
    const SourceLocation spelling = src_mgr.getSpellingLoc(loc);
    const PresumedLoc presumed = src_mgr.getPresumedLoc(spelling);
    if (presumed.isInvalid())
    {
        return {src_mgr.getFilename(spelling).str(), src_mgr.getSpellingLineNumber(spelling),
                src_mgr.getSpellingColumnNumber(spelling)};
    }
    return {presumed.getFilename(), presumed.getLine(), presumed.getColumn()};
}

// The computed line number minus the physical line number of the place where
// the text of `loc` is written (see `presumedPos`): add it to a physical line
// near `loc` to get its computed line; 0 with no `#line` directives
static int lineShift(const SourceManager &src_mgr, SourceLocation loc)
{
    return static_cast<int>(presumedPos(src_mgr, loc).line) - static_cast<int>(src_mgr.getSpellingLineNumber(loc));
}

// Sets the name of `func` and its timer name, which has the computed file and
// lines, as in compiler messages, and returns the file that holds `func`,
// whose physical lines the instrumentation uses
std::string makeFuncAndTimerNames(FunctionDecl *func, ASTContext *context, SourceManager &src_mgr,
                                  std::string &func_name, std::string &timer_name)
{
    // PDT TAU instrumentor convention: timer source-range spans from the
    // function declaration head (return type / signature start) to the
    // closing brace of the body (utils/tau_instrumentor.cpp:200-209 in TAU
    // uses fatItem->headBegin() -> bodyEnd()).  Using getBody() for the
    // start would put start_col on the opening `{` and miss the signature.
    Stmt *func_body = func->getBody();
    SourceRange body_range = func_body->getSourceRange();

    // Where a macro gives the start or the end, the place of the macro in the
    // file that holds the body, not of its definition, which may be in a header
    SourceLocation begin = src_mgr.getExpansionLoc(func->getSourceRange().getBegin());
    const src_pos start_loc = presumedPos(src_mgr, begin);
    // The end of a macro call, which may span lines
    const src_pos end_loc = presumedPos(src_mgr, src_mgr.getExpansionRange(body_range.getEnd()).getEnd());

    func_name = func->getQualifiedNameAsString();
    QualType type = func->getType();
    std::string sig;
    if (useSpelledSignature(func))
    {
        sig = spelledSignature(func, src_mgr, context->getLangOpts());
    }
    else
    {
        sig = type.getAsString();
        while (sig.find("class ") != std::string::npos)
        {
            sig.erase(sig.find("class "), 6);
        }
        while (sig.find("enum ") != std::string::npos)
        {
            sig.erase(sig.find("enum "), 5);
        }
        // not sure we need this yet
        // while (sig.find("struct ") != std::string::npos) {
        //     sig.erase(sig.find("struct "), 7);
        // }
        while (sig.find("_Bool") != std::string::npos)
        {
            // printf("%s\n", sig.c_str());
            sig.replace(sig.find("_Bool"), 5, "bool");
        }
    }
    sig.insert(sig.find_first_of("("), func_name);

    // unused variable
    // LanguageLinkage lang = func->getLanguageLinkage();
    std::string lang_string = "";
    // Kevin said this is unnecessary -- but selectfiles have it at the end so ???
    // if (lang == CLanguageLinkage) {
    //     lang_string = "C";
    // }
    // else if (lang == CXXLanguageLinkage) {
    //     lang_string = "C++";
    // }
    // else {
    //     lang_string = "unknown";
    // }

    timer_name = sig + " " + lang_string + " [{" + start_loc.file + "} {" + std::to_string(start_loc.line) + "," +
                 std::to_string(start_loc.col) + "}-{" + std::to_string(end_loc.line) + "," +
                 std::to_string(end_loc.col) + "}]";
    return src_mgr.getFilename(begin).str();
}

// Returns why timer code cannot go at `loc`, or "" if it can. `file` is the
// file that contains the function. `what` names the code at `loc` for the
// message, such as "its opening brace".
static std::string whyNoCodeAt(const SourceManager &src_mgr, SourceLocation loc, FileID file, const char *what)
{
    if (loc.isMacroID())
    {
        return std::string("a macro gives ") + what;
    }
    if (src_mgr.getFileID(loc) != file)
    {
        return "a timer call would go in the included file " + src_mgr.getFilename(loc).str();
    }
    return "";
}

// Whether `func` is a function to instrument: the declaration with the
// body, since a prototype does not visit its returns, not a defaulted
// function, whose body, in or outside its class, is not in the source
// (#119), not a constexpr or consteval function, which can run at compile
// time, where timer calls cannot (#147), and inline only with
// --tau_instrument_inline or in the include list. The body is checked
// first to protect check_func_against_list (and makeFuncInstLoc) from
// segfaults.
static bool getsTimer(FunctionDecl *func, ASTContext *context, SourceManager &src_mgr)
{
    return func->doesThisDeclarationHaveABody() && !func->isDefaulted() && !func->isConstexpr() &&
           (!func->isInlined() || do_inline || check_func_against_list(includelist, func, context, src_mgr));
}

// Finds a function to instrument in a statement, such as a method of a
// class in a lambda
class FindTimedFunction : public RecursiveASTVisitor<FindTimedFunction>
{
    ASTContext *context;
    SourceManager &src_mgr;

  public:
    bool found = false;

    FindTimedFunction(ASTContext *context, SourceManager &SM) : context(context), src_mgr(SM)
    {
    }

    bool VisitFunctionDecl(FunctionDecl *func)
    {
        found = getsTimer(func, context, src_mgr);
        return !found;
    }
};

class FindReturnVisitor : public RecursiveASTVisitor<FindReturnVisitor>
{
    ASTContext *context;
    SourceManager &src_mgr;
    FunctionDecl *encl_function;
    // The file that holds `encl_function`
    FileID file;
    // How many return statements hold the one that is visited, itself
    // included
    unsigned return_depth = 0;
    // Why the first return statement of `encl_function` that has no place
    // for its timer code has none, or ""
    std::string end_skip;

  public:
    explicit FindReturnVisitor(ASTContext *context, SourceManager &SM) : context(context), src_mgr(SM)
    {
    }

    // Counts the return statements that hold the one visited. It takes no
    // queue argument, so the statements in `ret` are visited before it ends.
    bool TraverseReturnStmt(ReturnStmt *ret)
    {
        ++return_depth;
        const bool result = RecursiveASTVisitor::TraverseReturnStmt(ret);
        --return_depth;
        return result;
    }

    // Visits the captures of a lambda, which its function runs, but not its
    // body, whose return statements return from the lambda
    bool TraverseLambdaExpr(LambdaExpr *lambda)
    {
        for (Expr *init : lambda->capture_inits())
        {
            if (!TraverseStmt(init))
            {
                return false;
            }
        }
        return true;
    }

    // Skip the classes and blocks in a function: their return statements
    // return from their methods and blocks
    bool TraverseCXXRecordDecl(CXXRecordDecl *)
    {
        return true;
    }

    bool TraverseBlockDecl(BlockDecl *)
    {
        return true;
    }

    bool VisitReturnStmt(ReturnStmt *ret)
    {
        SourceLocation semi;
        const std::string why = checkReturn(ret, semi);
        if (end_skip.empty())
        {
            end_skip = why;
        }
        makeRetInstLoc(ret, semi);
        return true;
    }

  private:
    // Why the timer code of `ret` has no place in `file`, or "" if it has
    // one; then sets `semi` to the `;` that ends `ret`
    std::string checkReturn(ReturnStmt *ret, SourceLocation &semi)
    {
        if (return_depth > 1)
        {
            return "a return statement holds another return statement";
        }
        // Without the C++ API, the timer code of `ret` replaces its text,
        // which then cannot also take the timer code of a function in it.
        // shortcut: ignores the routine exclude list, so a method that the
        // list excludes still costs the enclosing function its timer; check
        // the list if needed.
        FindTimedFunction timed(context, src_mgr);
        timed.TraverseStmt(ret);
        if (timed.found)
        {
            return "a return statement holds a method that gets timer code";
        }
        std::string why = whyNoCodeAt(src_mgr, ret->getReturnLoc(), file, "a return statement");
        if (!why.empty())
        {
            return why;
        }
        // Clang does not record where the `;` is. It is the token after the
        // end of the statement, or, where a macro gives that end, after the
        // macro call, unless a macro gives the `;` too, or a directive, such
        // as `#if` or an `#include` that gives the `;`, comes before it. The
        // lexer skips comments, but not directives. `findNextToken` gives
        // the token after a macro call that the statement ends with, or none
        // if it ends inside one, as `return R;` does with `#define R 0; f`.
        const SourceLocation end = ret->getEndLoc();
        const std::optional<Token> next =
            end.isValid() ? Lexer::findNextToken(end, src_mgr, context->getLangOpts()) : std::nullopt;
        if (next && next->is(tok::hash))
        {
            return "a directive comes between a return statement and its `;`";
        }
        if (!next || !next->is(tok::semi))
        {
            return "a timer stop would go at a statement that ends in a macro";
        }
        why = whyNoCodeAt(src_mgr, next->getLocation(), file, "a return statement");
        if (why.empty())
        {
            semi = next->getLocation();
        }
        return why;
    }

    void makeRetInstLoc(ReturnStmt *retstmt, SourceLocation semi)
    {
        SourceRange range = retstmt->getSourceRange();

        FullSourceLoc start_loc = context->getFullLoc(range.getBegin());

        unsigned int start_line = start_loc.getSpellingLineNumber();
        unsigned int start_col = start_loc.getSpellingColumnNumber();
        // The line of the `;`, if the statement has a place for timer code
        const unsigned int end_line = semi.isValid() ? src_mgr.getSpellingLineNumber(semi) : start_line;

        std::string func_name;
        std::string timer_name;
        std::string file = makeFuncAndTimerNames(encl_function, context, src_mgr, func_name, timer_name);

        char *func_name_c = new char[func_name.length() + 1];
        std::strcpy(func_name_c, func_name.c_str());

        char *timer_name_c = new char[timer_name.length() + 1];
        std::strcpy(timer_name_c, timer_name.c_str());

        char *file_c = new char[file.length() + 1];
        std::strcpy(file_c, file.c_str());

        std::string ret_name = encl_function->getReturnType().getAsString();
        if (encl_function->getReturnType().getTypePtr()->isBooleanType() && ret_name.find("_Bool") != std::string::npos)
        {
            ret_name.replace(ret_name.find("_Bool"), 5, "bool");
        }
        if (ret_name.substr(0, 5).find("class") != std::string::npos)
        {
            ret_name = ret_name.substr(6); // if it starts with "class", chop that off
        }
        if (ret_name.substr(0, 11).find("const class") != std::string::npos)
        {
            ret_name = ret_name.erase(6, 6); // if it starts with "class", chop that off
        }

        bool needs_move = false;
        if (encl_function->getReturnType()->isClassType())
        {
            CXXRecordDecl *decl = encl_function->getReturnType()->getAsCXXRecordDecl();
            // Check whether there's actually a definition.
            // A fabricated type won't have one.
            if (decl != nullptr && decl->hasDefinition() &&
                !(decl->hasSimpleCopyAssignment() || decl->hasTrivialCopyAssignment()))
            {
                needs_move = true;
            }
        }

        char *ret_name_c = new char[ret_name.length() + 1];
        std::strcpy(ret_name_c, ret_name.c_str());

        inst_loc *ret = new inst_loc;
        ret->line = start_line;
        ret->line_shift = lineShift(src_mgr, range.getBegin());
        ret->col = start_col - 1;
        ret->kind = start_line == end_line ? RETURN_FUNC : MULTILINE_RETURN_FUNC;
        if (semi.isValid())
        {
            ret->semi_line = end_line;
            ret->semi_col = src_mgr.getSpellingColumnNumber(semi) - 1;
        }
        ret->func_name = func_name_c;
        ret->return_type = ret_name_c;
        ret->full_timer_name = timer_name_c;
        ret->file = file_c;
        ret->has_args = encl_function->getNumParams() > 0;
        ret->is_return_ptr = encl_function->getReturnType()->isPointerType();
        ret->needs_move = needs_move;

        inst_locs.push_back(ret);

        // llvm::outs() << "\tFound return at " << start_line << ":" << start_col << "\n";
    }

    friend class FindFunctionVisitor;
};

class FindFunctionVisitor : public RecursiveASTVisitor<FindFunctionVisitor>
{
    ASTContext *context;
    SourceManager &src_mgr;
    FindReturnVisitor return_visitor;

  public:
    // Whether the timer code of the parsed source, without the files that
    // it includes, uses TAU's C++ API, which leaves `return` statements as
    // written
    bool source_uses_cxx_api = false;

    explicit FindFunctionVisitor(ASTContext *context, SourceManager &SM)
        : context(context), src_mgr(SM), return_visitor(context, SM)
    {
    }

    bool VisitFunctionDecl(FunctionDecl *func)
    {
        // if (func->isInlined()) {
        //     printf("Function %s is inline\n", func->getQualifiedNameAsString().c_str());
        // }
        if (getsTimer(func, context, src_mgr))
        { //
            const size_t first = inst_locs.size();
            makeFuncInstLoc(func);
            return_visitor.encl_function = func;
            // As makeFuncAndTimerNames gives it
            return_visitor.file = src_mgr.getFileID(src_mgr.getExpansionLoc(func->getSourceRange().getBegin()));
            return_visitor.end_skip.clear();
            // An included file can also be a source of this run that Clang
            // reads as C, so its functions keep their instrumentation points
            if (!source_uses_cxx_api || return_visitor.file != src_mgr.getMainFileID())
            {
                return_visitor.TraverseDecl(func);
            }
            // The inserts go on the lines of the file that holds the function,
            // so they cannot go where a macro or another file gives the braces
            // or a `return`
            const SourceRange body = func->getBody()->getSourceRange();
            const std::string begin_skip =
                whyNoCodeAt(src_mgr, body.getBegin(), return_visitor.file, "its opening brace");
            const std::string end_skip =
                return_visitor.end_skip.empty()
                    ? whyNoCodeAt(src_mgr, body.getEnd(), return_visitor.file, "its closing brace")
                    : return_visitor.end_skip;
            for (size_t i = first; i < inst_locs.size(); i++)
            {
                inst_locs[i]->begin_skip = begin_skip;
                inst_locs[i]->end_skip = end_skip;
            }
        }
        // A constexpr or consteval function that an include list entry
        // names exactly, not through a wildcard, gets a warning instead,
        // unless the exclude list matches it too
        else if (func->doesThisDeclarationHaveABody() && !func->isDefaulted() && func->isConstexpr() &&
                 namedInList(includelist, func, context, src_mgr))
        {
            const size_t first = inst_locs.size();
            makeFuncInstLoc(func);
            const std::string why = std::string("timer calls cannot go in a ") +
                                    (func->isConsteval() ? "consteval" : "constexpr") + " function";
            for (size_t i = first; i < inst_locs.size(); i++)
            {
                inst_locs[i]->begin_skip = why;
                inst_locs[i]->end_skip = why;
            }
        }
        return true;
    }

  private:
    void makeFuncInstLoc(FunctionDecl *func)
    {
        Stmt *func_body = func->getBody();
        SourceRange range = func_body->getSourceRange();

        FullSourceLoc start_loc = context->getFullLoc(range.getBegin());
        FullSourceLoc end_loc = context->getFullLoc(range.getEnd());

        unsigned int start_line = start_loc.getSpellingLineNumber();
        unsigned int start_col = start_loc.getSpellingColumnNumber();
        unsigned int end_line = end_loc.getSpellingLineNumber();
        unsigned int end_col = end_loc.getSpellingColumnNumber();

        std::string func_name;
        std::string timer_name;

        std::string file = makeFuncAndTimerNames(func, context, src_mgr, func_name, timer_name);

        char *func_name_c = new char[func_name.length() + 1];
        std::strcpy(func_name_c, func_name.c_str());

        char *timer_name_c = new char[timer_name.length() + 1];
        std::strcpy(timer_name_c, timer_name.c_str());

        char *file_c = new char[file.length() + 1];
        std::strcpy(file_c, file.c_str());

        std::string ret_name = func->getReturnType().getAsString();
        // why
        if (func->getReturnType().getTypePtr()->isBooleanType() && ret_name.find("_Bool") != std::string::npos)
        {
            ret_name.replace(ret_name.find("_Bool"), 5, "bool ");
        }
        if (ret_name.substr(0, 5).find("class") != std::string::npos)
        {
            ret_name = ret_name.substr(6); // if it starts with "class", chop that off
        }
        if (ret_name.substr(0, 11).find("const class") != std::string::npos)
        {
            ret_name = ret_name.erase(6, 6); // if it starts with "class", chop that off
        }
        char *ret_name_c = new char[ret_name.length() + 1];
        std::strcpy(ret_name_c, ret_name.c_str());

        bool needs_move = false;
        if (func->getReturnType()->isClassType())
        {
            CXXRecordDecl *decl = func->getReturnType()->getAsCXXRecordDecl();
            // Check whether there's actually a definition.
            // A fabricated type won't have one.
            if (decl != nullptr && decl->hasDefinition() &&
                !(decl->hasSimpleCopyAssignment() || decl->hasTrivialCopyAssignment()))
            {
                needs_move = true;
            }
        }

        inst_loc *start = new inst_loc;
        start->line = start_line;
        start->line_shift = lineShift(src_mgr, range.getBegin());
        start->col = start_col;
        start->kind = BEGIN_FUNC;
        start->return_type = ret_name_c;
        start->func_name = func_name_c;
        start->full_timer_name = timer_name_c;
        start->file = file_c;
        // As makeFuncAndTimerNames gives them
        const src_pos where = presumedPos(src_mgr, src_mgr.getExpansionLoc(func->getSourceRange().getBegin()));
        start->where_file = where.file;
        start->where_line = where.line;
        start->has_args = func->getNumParams() > 0;
        start->is_return_ptr = func->getReturnType()->isPointerType();
        start->needs_move = needs_move;

        inst_locs.push_back(start);

        inst_loc *end = new inst_loc;
        end->line = end_line;
        end->line_shift = lineShift(src_mgr, range.getEnd());
        end->col = end_col - 1;
        end->kind = RETURN_FUNC;
        end->return_type = ret_name_c;
        end->func_name = func_name_c;
        end->full_timer_name = timer_name_c;
        end->file = file_c;
        end->has_args = func->getNumParams() > 0;
        end->is_return_ptr = func->getReturnType()->isPointerType();
        end->needs_move = needs_move;

        inst_locs.push_back(end);

        // llvm::outs() << "Found function " << timer_name << "\n";
    }
};

class FindFunctionConsumer : public clang::ASTConsumer
{
    FindFunctionVisitor func_visitor;
    SourceManager &src_mgr;

  public:
    FindFunctionConsumer(ASTContext *context, SourceManager &SM) : func_visitor(context, SM), src_mgr(SM)
    {
    }

    virtual void HandleTranslationUnit(ASTContext &context)
    {
        const SourceLocation main_file = src_mgr.getLocForStartOfFile(src_mgr.getMainFileID());
        const std::string source = normal_path(src_mgr.getFilename(main_file).str());
        if (context.getLangOpts().CPlusPlus)
        {
            cxx_sources.insert(source);
        }
        // uses_cxx_api() can read the configuration file, which a run that
        // only copies its sources does not need
        func_visitor.source_uses_cxx_api = !files_to_go.empty() && uses_cxx_api(source);
        auto decls = context.getTranslationUnitDecl()->decls();
        for (auto &decl : decls)
        {
            // Implicit decls don't have source locations
            if (decl->isImplicit())
            {
                continue;
            }
            SourceLocation srcloc = decl->getLocation();
            // always exclude system headers
            if (src_mgr.isInSystemHeader(srcloc) ||
                src_mgr.isInExternCSystemHeader(srcloc) ||
                src_mgr.isInSystemMacro(srcloc))
            {
                continue;
            }
            // findFiles() applies the file lists to the source files
            func_visitor.TraverseDecl(decl);
        }
    }
};

class FindFunctionAction : public ASTFrontendAction
{
  public:
    std::unique_ptr<ASTConsumer> CreateASTConsumer(CompilerInstance &Compiler, llvm::StringRef InFile) override
    {
        return std::make_unique<FindFunctionConsumer>(&Compiler.getASTContext(), Compiler.getSourceManager());
    }

    void ExecuteAction() override
    {
        if (!fabricate_unknown_types)
        {
            ASTFrontendAction::ExecuteAction();
            return;
        }
        CompilerInstance &CI = getCompilerInstance();
        if (!CI.hasPreprocessor())
        {
            return;
        }
        if (!CI.hasSema())
        {
            CI.createSema(getTranslationUnitKind(), nullptr);
        }
        fabricator = llvm::makeIntrusiveRefCnt<salt::SaltSemaFabricator>();
        fabricator->InitializeSema(CI.getSema());
#if LLVM_VERSION_MAJOR >= 22
        CI.getSema().addExternalSource(fabricator);
#else
        CI.getSema().addExternalSource(fabricator.get());
#endif
        ParseAST(CI.getSema(), CI.getFrontendOpts().ShowStats,
                 CI.getFrontendOpts().SkipFunctionBodies);
        llvm::outs() << "Fabricated " << fabricator->numNamespaces()
                     << " namespaces, " << fabricator->numTemplates()
                     << " class templates, " << fabricator->numRecords()
                     << " records\n";
    }

  private:
    llvm::IntrusiveRefCntPtr<salt::SaltSemaFabricator> fabricator;
};

instrumentor::instrumentor()
{
    // Constructor currently does not need to do anything
}

int instrumentor::run_tool()
{
    return Tool->run(tooling::newFrontendActionFactory<FindFunctionAction>().get());
}

void instrumentor::select_routines()
{
    for (inst_loc *loc : inst_locs)
    {
        const std::string name = selectName(loc->full_timer_name);
        loc->skip = !instrumentRoutine(name);
        if (excluded_main_setup != ExcludedMainSetup::none && loc->kind == BEGIN_FUNC &&
            strcmp(loc->func_name, "main") == 0)
        {
            warnIfMainNotIncluded(name);
        }
    }
}

void instrumentor::instrument_file(std::ifstream &og_file, std::ofstream &inst_file, std::string filename,
                     std::vector<inst_loc *> inst_locations, bool use_cxx_api, ryml::Tree yaml_tree)
{
    std::string line;
    int lineno = 0;

    auto inst_loc_iter = inst_locations.begin();

    for (ryml::NodeRef const& child : yaml_tree["include"].children()) {
        inst_file << "#include " << child.val() << "\n";
    }

    inst_file << "#line 1 \"" << Lexer::Stringify(filename) << "\"\n";

    while (getline(og_file, line))
    {
        lineno++;
        // The first character of `line` not yet written
        size_t pos = 0;
        // The points of this line, in column order: write the text before
        // each, then its code
        for (; inst_loc_iter != inst_locations.end() && (*inst_loc_iter)->line == lineno; inst_loc_iter++)
        {
            inst_loc *curr_inst_loc = *inst_loc_iter;
            const size_t col = std::clamp<size_t>(curr_inst_loc->col, pos, line.size());
            inst_file << line.substr(pos, col - pos);
            pos = col;
            std::string inst_code = "";
            // Each `#line` directive written here gives only the computed line
            // number; the input's own `#line` directives, which the output keeps,
            // set the file, or else the `#line 1` directive at the top
            switch (curr_inst_loc->kind)
            {
            case BEGIN_FUNC:
                inst_file << "\n#line " << lineno + curr_inst_loc->line_shift << "\n";
                make_begin_func_code(curr_inst_loc, inst_code, yaml_tree, use_cxx_api);
                inst_file << inst_code;
                inst_file << "#line " << lineno + curr_inst_loc->line_shift << "\n";
                break;
            case RETURN_FUNC:
            case MULTILINE_RETURN_FUNC:
                if (!use_cxx_api)
                {
                    inst_file << "\n#line " << lineno + curr_inst_loc->line_shift << "\n";
                    // A `return` statement may end on a later line: join the lines
                    // up to its `;` so make_end_func_code sees all of it, with the
                    // line ends, which end `//` comments and separate tokens
                    std::string text = line;
                    std::string next;
                    const bool is_return = is_return_at(text, curr_inst_loc->col) && curr_inst_loc->semi_line > 0;
                    while (is_return && lineno < curr_inst_loc->semi_line && getline(og_file, next))
                    {
                        text += "\n" + next;
                        line = next;
                        lineno++;
                    }
                    // The `;` of the statement in `text`, on its last line, `line`
                    const size_t semi =
                        is_return ? text.size() - line.size() + curr_inst_loc->semi_col : std::string::npos;
                    make_end_func_code(curr_inst_loc, inst_code, text, semi, yaml_tree);
                    inst_file << inst_code;
                    inst_file << "#line " << lineno + curr_inst_loc->line_shift << "\n";
                    // The code replaces the statement: go on after its `;`
                    if (is_return)
                    {
                        pos = curr_inst_loc->semi_col + 1;
                    }
                    pos = std::min(pos, line.size());
                }
                break;
            default:
                break;
            }
        }
        inst_file << line.substr(pos) << "\n";
    }
}

// The output file for source `fname`: --tau_output if given, else the
// basename of `fname` with ".inst" before its extension, in the working
// directory.
static std::string inst_file_name(const std::string &fname)
{
    if (!outputfile.empty())
    {
        return outputfile;
    }
    std::string newname = fname.substr(fname.find_last_of("/\\") + 1);
    const auto location = newname.find_last_of(".");
    newname.insert(location == std::string::npos ? newname.size() : location, ".inst");
    return newname;
}

void instrumentor::instrument()
{
    // printf("size %zu\n", files_to_go.size());
    // for (std::string fname : files_to_go) {
    //     printf("Instrumenting %s\n", fname.c_str());
    // }

    // The file lists exclude the files after files_to_go, but main keeps
    // its setup code there
    std::vector<std::string> files = files_to_go;
    files.insert(files.end(), files_skipped.begin(), files_skipped.end());

    for (size_t i = 0; i < files.size(); i++)
    {
        const std::string &fname = files[i];
        const bool skipped = i >= files_to_go.size();
        DPRINT("Instrumenting %s\n", fname.c_str());
        std::vector<inst_loc *> inst_locations;
        const std::string abs_fname = normal_path(fname);

        DPRINT0("filtering locations for file\n");
        std::set<std::tuple<int, int, std::string>> warned;
        // filter on fname
        for (inst_loc *loc : inst_locs)
        {
            if (normal_path(loc->file) == abs_fname)
            {
                loc->skip = loc->skip || skipped;
                // A routine the lists leave out keeps its lines as written,
                // except that main gets its setup code unless --tau_excluded_main_setup=none
                if (loc->skip && (excluded_main_setup == ExcludedMainSetup::none || loc->kind != BEGIN_FUNC ||
                                  strcmp(loc->func_name, "main") != 0))
                {
                    continue;
                }
                // The C++ API inserts only at the opening brace
                const std::string &why =
                    loc->begin_skip.empty() && !uses_cxx_api(abs_fname) ? loc->end_skip : loc->begin_skip;
                if (!why.empty())
                {
                    // main keeps its setup code, unless it has no place either
                    const bool is_main = strcmp(loc->func_name, "main") == 0;
                    const bool keeps_setup = is_main && loc->begin_skip.empty();
                    // Once for each function, as eq_inst_loc() below keeps one insert
                    if (loc->kind == BEGIN_FUNC && warned.emplace(loc->line, loc->col, loc->func_name).second)
                    {
                        // As Fortran warnings give it: the source as the command line
                        // names it, unless a `#line` directive names another file
                        const std::string &file = loc->where_file == loc->file ? fname : loc->where_file;
                        llvm::errs() << "[SALT] " << file << ":" << loc->where_line
                                     << ": warning: not instrumenting function '"
                                     << selectName(loc->full_timer_name)
                                     << (is_main && !keeps_setup ? "', which gets no setup code: " : "': ") << why
                                     << "\n";
                    }
                    if (loc->kind == BEGIN_FUNC && keeps_setup)
                    {
                        loc->skip = true;
                        inst_locations.push_back(loc);
                    }
                    continue;
                }
                inst_locations.push_back(loc);
            }
        }

        // inst_locs.begin(), inst_locs.end(), inst_locations.begin(),
        // [&](inst_loc* loc) {
        //     std::string timer_name = std::string(loc->full_timer_name);
        //     // grab contents of first set of curly braces, which is filename
        //     std::string loc_fname = timer_name.substr(timer_name.find_first_of("{")+1, timer_name.find_first_of("}") -
        //     timer_name.find_first_of("{")-1); printf("loc file %s\n", loc_fname.c_str()); printf("cur file %s\n",
        //     fname.c_str()); return trim(loc_fname) == trim(fname);
        // });
        // sort by line numbers then cols (then loc type) so looping goes well
        std::sort(inst_locations.begin(), inst_locations.end(), comp_inst_loc);
        // unique again just in case
        auto new_end3 = std::unique(inst_locations.begin(), inst_locations.end(), eq_inst_loc);
        inst_locations.erase(new_end3, inst_locations.end());

        // if (fname.find("WaveFunction.cpp") != std::string::npos) {
        // dump_all_locs(inst_locations);
        // }

        std::ifstream og_file;
        std::ofstream inst_file;
        const std::string newname = inst_file_name(fname);
        DPRINT("new filename (inst): %s\n", newname.c_str());

        if (skipped && inst_locations.empty())
        {
            if (!copySource(fname, newname, Lexer::Stringify(fname)))
            {
                std::exit(EXIT_FAILURE);
            }
            continue;
        }

        // Only after the copy above, which does not need the configuration file
        const bool cxx_api = uses_cxx_api(abs_fname);
        for (const char *key : cxx_api ? cxx_api_keys : c_api_keys)
        {
            check_config_key(config().crootref(), key, configfile);
        }
        // Open the input first, so a missing one leaves no output file
        og_file.open(fname);
        exit_if_io_failed(!og_file.is_open(), "open input file", fname);
        const std::optional<std::string> write_name = openOutput(newname);
        if (!write_name)
        {
            std::exit(EXIT_FAILURE);
        }
        inst_file.open(*write_name);
        exit_if_io_failed(!inst_file.is_open(), "open output file", newname);

        if (ryml::ConstNodeRef name = check_config_key(config().crootref(), "instrumentation", configfile, nullptr, true);
            !name.invalid())
        {
            llvm::outs() << "Instrumentation: " << name.val() << "\n";
        }
        instrument_file(og_file, inst_file, fname, inst_locations, cxx_api, config());
        exit_if_io_failed(!inst_file, "write output file", newname);
        og_file.close();
        inst_file.close();
        exit_if_io_failed(!inst_file, "write output file", newname);
    }
    // Only now, so that an error in a later source leaves no output
    if (!keepOutputs())
    {
        std::exit(EXIT_FAILURE);
    }
}
