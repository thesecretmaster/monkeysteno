#include <stddef.h>
#include <stdbool.h>

struct json_parser;

struct json_string {
    char *s;
    int len;
};

enum json_state {
    TOP,
    OBJECT,
    ARRAY,
    VALUE,
    ERROR
};

struct json_parser *json_parser_init(char *buf, size_t limit);
bool json_skip_space(struct json_parser *p);
enum json_state json_step(struct json_parser *p);
struct json_string *json_try_parse_string(struct json_parser *p);
bool json_try_skip_string(struct json_parser *p);
bool json_value_skip(struct json_parser *p);
bool json_try_skip_object(struct json_parser *p);
bool json_parse_object_kv(struct json_parser *p, struct json_string **s);
bool json_continue(struct json_parser *p, bool *ended);
bool json_try_skip_array(struct json_parser *p);
bool json_try_parse_number(struct json_parser *p, double *n);
bool json_try_parse_bool(struct json_parser *p, bool *b);
bool json_try_parse_null(struct json_parser *p);
bool json_try_parse_undefined(struct json_parser *p);
bool json_value_skip(struct json_parser *p);
bool json_array_next(struct json_parser *p);
void json_string_free(struct json_string *s);
void json_parser_free(struct json_parser *s);
void json_parser_print_state(struct json_parser *p);
int json_bookmark(struct json_parser *p);
void json_restore(struct json_parser *p, int offs);
