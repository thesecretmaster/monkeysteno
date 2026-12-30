#include "munit/munit.h"
#include "json_parser.h"
#include "prefix_tree.h"
#include "util.h"
#include <stdlib.h>
#include <strings.h>

MunitParameterEnum json_string_tests[] = {
    {"string", (char*[]){
        "\"normal string\"|normal string",
        "\"\\\"starting quote escape\"|\"starting quote escape",
        "\"ending quote escape\\\"\"|ending quote escape\"",
        "\"\\\"both quote escape\\\"\"|\"both quote escape\"",
        "\"\\\"middle \\\"quote escape\\\"\"|\"middle \"quote escape\"",
    }},
    {NULL, NULL}
};

MunitResult json_string_parser_test(const MunitParameter params[], void* user_data_or_fixture) {
    const char *param = munit_parameters_get(params, "string");
    int paramlen = strlen(param);
    char *splitpos = memchr(param, '|', paramlen);
    if (splitpos == NULL) {
        munit_logf(MUNIT_LOG_ERROR, "Invalid param %s", param);
        return MUNIT_FAIL;
    }
    int json_len = splitpos - param;
    char *json = malloc(json_len + 1);
    memcpy(json, param, json_len);
    json[json_len] = '\0';

    splitpos += 1;
    int expected_len = paramlen - (splitpos - param);
    char *expected = malloc(expected_len + 1);
    memcpy(expected, splitpos, expected_len);
    expected[expected_len] = '\0';

    struct json_parser *jp = json_parser_init(json, json_len);
    struct json_string *s = json_try_parse_string(jp);
    munit_assert_ptr_not_null(s);
    munit_assert_int(s->len, ==, expected_len);
    munit_assert_memory_equal(s->len, expected, s->s);
    // munit_assert_string_equal(expected, s->s);
    free(expected);
    free(json);
    json_string_free(s);
    json_parser_free(jp);
    return MUNIT_OK;
}

MunitResult tree_lookup_deleted_value(const MunitParameter params[], void* user_data_or_fixture) {
    struct tree_root *t = tree_init();
    struct tree_value tv;
    tv.value = strdup("bar");
    tv.value_len = 3;
    tree_insert(t, "foo", 3, &tv);
    tv.value = strdup("baz");
    tv.value_len = 3;
    tree_insert(t, "fot", 3, &tv);
    munit_assert_null(tree_lookup(t, "foe", 3));
    tree_free(t);
    return MUNIT_OK;
}

MunitResult plover_conf_dir(const MunitParameter params[], void* user_data_or_fixture) {
    char *old_home = getenv("HOME");
    char *old_xdg_conf = getenv("XDG_CONFIG_HOME");
    unsetenv("XDG_CONFIG_HOME");
    setenv("HOME", "/home/foobar", 1);
    char *from_home = plover_cfg_path(NULL, 0);
    munit_assert_string_equal("/home/foobar/.config/plover", from_home);
    free(from_home);
    setenv("XDG_CONFIG_HOME", "/home/foobar/.config", 1);
    unsetenv("HOME");
    char *from_xdg = plover_cfg_path(NULL, 0);
    munit_assert_string_equal("/home/foobar/.config/plover", from_xdg);
    free(from_xdg);

    char testpath[] = "abcde";
    char *with_path = plover_cfg_path(testpath, sizeof(testpath) - 1);
    munit_assert_string_equal("/home/foobar/.config/plover/abcde", with_path);
    free(with_path);

    char testpath_with_slash[] = "/abcde";
    char *with_path_slash = plover_cfg_path(testpath_with_slash, sizeof(testpath_with_slash) - 1);
    munit_assert_string_equal("/home/foobar/.config/plover/abcde", with_path_slash);
    free(with_path_slash);
    setenv("HOME", old_home, 1);
    setenv("XDG_CONFIG_HOME", old_xdg_conf, 1);
    return MUNIT_OK;
}


MunitTest tests[] = {
  {
    "/json-string-parser", /* name */
    json_string_parser_test, /* test */
    NULL, /* setup */
    NULL, /* tear_down */
    MUNIT_TEST_OPTION_NONE, /* options */
    json_string_tests /* parameters */
  },
  {
    "/tree-lookup-deleted", /* name */
    tree_lookup_deleted_value, /* test */
    NULL, /* setup */
    NULL, /* tear_down */
    MUNIT_TEST_OPTION_NONE, /* options */
    NULL /* parameters */
  },
  {
    "/plover-conf-dir", /* name */
    plover_conf_dir, /* test */
    NULL, /* setup */
    NULL, /* tear_down */
    MUNIT_TEST_OPTION_NONE, /* options */
    NULL /* parameters */
  },
  /* Mark the end of the array with an entry where the test
   * function is NULL */
  { NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL }
};

static const MunitSuite suite = {
  "/my-tests", /* name */
  tests, /* tests */
  NULL, /* suites */
  1, /* iterations */
  MUNIT_SUITE_OPTION_NONE /* options */
};

int main(int argc, char *argv[]) {
  return munit_suite_main(&suite, NULL, argc, argv);
}

