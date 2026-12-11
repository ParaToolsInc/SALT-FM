# hook-tests.cmake -- ctest cases for the git hooks in .githooks/.
#
# The top-level CMakeLists.txt includes this file. `ctest -L githooks`
# runs these tests alone.

set(_salt_hooks_dir ${CMAKE_SOURCE_DIR}/.githooks)

# Adds test githook_<name>: the command in ARGN must exit with `status`
# and print a line that matches `regex`. The escape hatches of the hooks
# are off; a test that needs one sets ENVIRONMENT again.
function(_salt_add_hook_test name status regex)
  add_test(NAME githook_${name}
    COMMAND ${_salt_hooks_dir}/tests/expect-status ${status} "${regex}" ${ARGN})
  set_tests_properties(githook_${name} PROPERTIES
    LABELS "githooks;phase:check"
    ENVIRONMENT "SALT_HOOK_ALLOW_COMMIT_MSG=;SALT_HOOK_ALLOW_SHORTCUT=")
endfunction()

#---------------------------------------------------------------------------
# commit-msg
#---------------------------------------------------------------------------

# Adds test githook_commit_msg_<name>, which runs the hook on `message`.
function(_salt_add_commit_msg_test name status regex message)
  set(file ${CMAKE_BINARY_DIR}/githook-messages/${name}.txt)
  file(WRITE ${file} "${message}\n")
  _salt_add_hook_test(commit_msg_${name} ${status} "${regex}"
    ${_salt_hooks_dir}/commit-msg ${file})
endfunction()

string(REPEAT "a" 90 _salt_wide)
string(REPEAT "- One more line.\n" 16 _salt_16_lines)
string(REPEAT "# A comment line of git.\n" 16 _salt_16_comments)
set(_salt_bad_message "Update the docs")

_salt_add_commit_msg_test(accepts_format 0 "^$" [=[
fix(cxx): don't add timers to constexpr functions

Problem:
- Timer code in a `constexpr` function can make the output fail to
  compile.

Fix:
- Skip these functions.

Closes #147]=])
_salt_add_commit_msg_test(accepts_merge 0 "^$" "Merge branch 'main' into ${_salt_wide}")
_salt_add_commit_msg_test(accepts_url_in_wide_line 0 "^$"
  "docs: add notes\n\n- See https://example.com/${_salt_wide} for more.")
_salt_add_commit_msg_test(accepts_git_comments 0 "^$"
  "docs: add notes\n\n- Explain the hooks.\n${_salt_16_comments}# --- >8 ---\n+${_salt_wide}")
_salt_add_commit_msg_test(accepts_quoted_phrase 0 "^$" [=[
fix(saltfm): reword the warning for an excluded main

Problem:
- The warning says "the main program gets no setup code", and
  `gets no` is hard to read.]=])
_salt_add_commit_msg_test(accepts_quote_over_two_lines 0 "^$" [=[
fix(saltfm): reword the warning for an excluded main

Problem:
- The warning says "exclude this file, so the main program gets no
  setup code", which is hard to read.]=])

_salt_add_commit_msg_test(rejects_subject_form 1 "the subject is not" "${_salt_bad_message}")
_salt_add_commit_msg_test(rejects_uppercase_scope 1 "the subject is not"
  "fix(CMake): correct the build")
_salt_add_commit_msg_test(rejects_wide_subject 1 "the subject has 96 characters"
  "docs: ${_salt_wide}")
_salt_add_commit_msg_test(rejects_missing_blank_line 1 "the second line is not blank"
  "docs: add notes\n- Explain the hooks.")
_salt_add_commit_msg_test(rejects_long_body 1 "the body has 16 lines"
  "docs: add notes\n\n${_salt_16_lines}")
_salt_add_commit_msg_test(rejects_wide_body_line 1 "a body line passes 72 characters"
  "docs: add notes\n\n- ${_salt_wide}")
_salt_add_commit_msg_test(rejects_negated_object 1 "negate the verb, not the object"
  "fix(cxx): skip constexpr functions\n\n- A constexpr function gets no timer.")

_salt_add_commit_msg_test(allows_with_escape_hatch 0 "committing anyway" "${_salt_bad_message}")
set_tests_properties(githook_commit_msg_allows_with_escape_hatch PROPERTIES
  ENVIRONMENT "SALT_HOOK_ALLOW_COMMIT_MSG=1;SALT_HOOK_ALLOW_SHORTCUT=")
_salt_add_commit_msg_test(rejects_with_escape_hatch_off 1 "to commit anyway, run:"
  "${_salt_bad_message}")
set_tests_properties(githook_commit_msg_rejects_with_escape_hatch_off PROPERTIES
  ENVIRONMENT "SALT_HOOK_ALLOW_COMMIT_MSG=off;SALT_HOOK_ALLOW_SHORTCUT=")

#---------------------------------------------------------------------------
# pre-commit: no stopgap markers in added lines
#---------------------------------------------------------------------------

find_package(Git QUIET)
execute_process(COMMAND bash -c "echo \${BASH_VERSINFO[0]}"
  OUTPUT_VARIABLE _salt_bash_major OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
set(_salt_pre_commit_disabled FALSE)
if(NOT GIT_FOUND OR NOT _salt_bash_major MATCHES "^[0-9]+$" OR _salt_bash_major LESS 4)
  message(STATUS "Disabling the pre-commit hook tests: they need git, and bash 4 or later")
  set(_salt_pre_commit_disabled TRUE)
endif()

# Adds test githook_pre_commit_<name>, which runs the hook in a new
# repository. ARGN is the line that the staged file adds, and maybe the
# line that the file already has in the last commit.
function(_salt_add_pre_commit_test name status regex)
  _salt_add_hook_test(pre_commit_${name} ${status} "${regex}"
    ${_salt_hooks_dir}/tests/run-pre-commit ${CMAKE_SOURCE_DIR}
    ${SALT_TEST_OUTPUT_DIR}/githooks/${name} ${ARGN})
  set_tests_properties(githook_pre_commit_${name} PROPERTIES
    DISABLED ${_salt_pre_commit_disabled})
endfunction()

# In two parts, so that the hook does not find a marker in this file
string(CONCAT _salt_marker "// short" "cut: ignores the exclude list, fix with the list merge")

_salt_add_pre_commit_test(rejects_added_marker 1 "comment in a[.]cpp" "${_salt_marker}")
_salt_add_pre_commit_test(accepts_plain_comment 0 "^$" "// The exclude list does not apply.")
_salt_add_pre_commit_test(accepts_untouched_marker 0 "^$"
  "// The exclude list does not apply." "${_salt_marker}")

_salt_add_pre_commit_test(allows_marker_with_escape_hatch 0 "allowing it" "${_salt_marker}")
set_tests_properties(githook_pre_commit_allows_marker_with_escape_hatch PROPERTIES
  ENVIRONMENT "SALT_HOOK_ALLOW_COMMIT_MSG=;SALT_HOOK_ALLOW_SHORTCUT=1")
_salt_add_pre_commit_test(rejects_marker_with_escape_hatch_off 1 "to commit anyway, run:"
  "${_salt_marker}")
set_tests_properties(githook_pre_commit_rejects_marker_with_escape_hatch_off PROPERTIES
  ENVIRONMENT "SALT_HOOK_ALLOW_COMMIT_MSG=;SALT_HOOK_ALLOW_SHORTCUT=0")
