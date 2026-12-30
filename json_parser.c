/* GOALS:
 * 1. Efficient steno dict parsing
 * 2. Parsing the JSON in the plover cfg
 * 3. Parsing monkeytype definition JSON
 *
 * Idea: A parser that can sort-of incrementally parse JSON, i.e. allows
 *
 * A parser that allows you to make parsing more efficient by declaring your intentions more explicitly:
 *   - I want the value at this key (or these keys)
 *     - Takes in a list of key specifiers and returns a list of values that index in to the original
 *       memory block
 */

/* Operations:
 *   Object:
 *     - Get key (skip / consume)
 *     - Get value (skip / consume)
 *   Array:
 *     - Get next (skip / consume)
 */

#include <stdlib.h>
#include <stdbool.h>
#include <math.h>
#include <strings.h>
#include <string.h>
#include <stdio.h>
#include "json_parser.h"

struct json_parser {
    char *buf;
    int offs;
    size_t limit;
    enum json_state state;
};

struct json_parser *json_parser_init(char *buf, size_t limit) {
    struct json_parser *p = malloc(sizeof(struct json_parser));
    p->buf = buf;
    p->offs = 0;
    p->limit = limit;
    p->state = TOP;
    return p;
}

bool json_skip_space(struct json_parser *p) {
    while ((
                p->buf[p->offs] == ' ' ||
                p->buf[p->offs] == '\t' ||
                p->buf[p->offs] == '\n' ||
                p->buf[p->offs] == '\r'
            ) && p->offs < p->limit)
        p->offs += 1;
    return !(p->offs == p->limit);
}

// TODO: Switch to bool
enum json_state json_step(struct json_parser *p) {
    json_skip_space(p);
    if (p->buf[p->offs] == '{') {
        p->state = OBJECT;
        p->offs += 1;
    } else if (p->buf[p->offs] == '[') {
        p->state = ARRAY;
        p->offs += 1;
    } else {
        p->state = ERROR;
    }
    return p->state;
}

// Probably possible to optimize but ehhhh idc rn
struct json_string *json_try_parse_string(struct json_parser *p) {
    if (p->buf[p->offs] != '"')
        return NULL;
    p->offs += 1;
    int start = p->offs;
    struct json_string *js = malloc(sizeof(struct json_string));
    int alloc_size = 1024;
    js->s = malloc(alloc_size);
    js->len = 0;
    while (true) {
        if (p->buf[p->offs] == '"') {
            if (p->offs - start > alloc_size) {
                alloc_size += (p->offs - start) + 1024;
                js->s = realloc(js->s, alloc_size);
            }
            memcpy(&js->s[js->len], &p->buf[start], p->offs - start);
            js->len += p->offs - start;
            break;
        } else if (p->buf[p->offs] == '\\') {
            if (p->offs - start > alloc_size) {
                alloc_size += (p->offs - start) + 1024;
                js->s = realloc(js->s, alloc_size);
            }
            memcpy(&js->s[js->len], &p->buf[start], p->offs - start);
            js->len += p->offs - start;
            p->offs += 1;
            if (p->buf[p->offs] == 't') {
                js->s[js->len] = '\t';
            } else if (p->buf[p->offs] == 'n') {
                js->s[js->len] = '\n';
            } else if (p->buf[p->offs] == 'r') {
                js->s[js->len] = '\r';
            } else {
                js->s[js->len] = p->buf[p->offs];
            }
            start = p->offs;
        }
        p->offs += 1;
    }
    p->offs += 1;
    js->s = realloc(js->s, js->len);
    return js;
}

bool json_try_skip_string(struct json_parser *p) {
    if (p->buf[p->offs] != '"')
        return false;
    p->offs += 1;
    while (true) {
        if (p->offs >= p->limit)
            return false;
        if (p->buf[p->offs] == '"' && p->buf[p->offs - 1] != '\\')
            break;
        p->offs += 1;
    }
    p->offs += 1;
    return true;
}

#define return_unless(f) if (!f) { return false; }

bool json_try_skip_object(struct json_parser *p) {
    if (p->buf[p->offs] != '{')
        return false;
    p->offs += 1;
    while (p->buf[p->offs] != '}') {
        return_unless(json_skip_space(p));
        return_unless(json_try_skip_string(p))
        return_unless(json_skip_space(p));

        if (p->buf[p->offs] != ':') {
            p->state = ERROR;
            return false;
        }
        p->offs += 1;

        return_unless(json_skip_space(p));
        return_unless(json_value_skip(p));
        return_unless(json_skip_space(p));

        if (p->buf[p->offs] == '}') {
            p->offs += 1;
            return true;
        } else if (p->buf[p->offs] != ',') {
            p->state = ERROR;
            return false;
        }
        p->offs += 1;
    }
    return true;
}

bool json_parse_object_kv(struct json_parser *p, struct json_string **s) {
    if (s == NULL) {
        return_unless(json_try_skip_string(p));
    } else {
        *s = json_try_parse_string(p);
        if (*s == NULL)
            return false;
    }
    return_unless(json_skip_space(p));
    if (p->buf[p->offs] != ':')
        return false;
    p->offs += 1;
    json_skip_space(p);
    return true;
}

bool json_continue(struct json_parser *p, bool *ended) {
    if (p->buf[p->offs] == ',') {
        p->offs += 1;
        return true;
    } else if (p->buf[p->offs] == '}' || p->buf[p->offs] == ']') {
        p->offs += 1;
        if (ended != NULL)
            *ended = true;
        return true;
    }
    return false;
}


bool json_try_skip_array(struct json_parser *p) {
    if (p->buf[p->offs] != '[')
        return false;
    p->offs += 1;
    while (p->buf[p->offs] != ']') {
        return_unless(json_skip_space(p));
        return_unless(json_value_skip(p));
        return_unless(json_skip_space(p));

        if (p->buf[p->offs] == ']') {
            p->offs += 1;
            return true;
        } else if (p->buf[p->offs] != ',') {
            p->state = ERROR;
            return false;
        }
        p->offs += 1;
    }
    p->offs += 1;
    return true;
}

bool json_try_parse_number(struct json_parser *p, double *n) {
    int mult = 1;
    if (p->buf[p->offs] == '-') {
        if (n != NULL)
            mult = -1;
        p->offs += 1;
    }
    if (!(p->buf[p->offs] >= '0' && p->buf[p->offs] <= '9') && p->buf[p->offs] != '.')
        return false;
    int i = 0;
    while (p->buf[p->offs] >= '0' && p->buf[p->offs] <= '9') {
        if (n != NULL) {
            i *= 10;
            i += p->buf[p->offs] - '0';
        }
        p->offs += 1;
    }
    if (p->buf[p->offs] == '.') {
        p->offs += 1;
    }
    int d = 0;
    int depth = 0;
    while (p->buf[p->offs] >= '0' && p->buf[p->offs] <= '9') {
        if (n != NULL) {
            d *= 10;
            d += p->buf[p->offs] - '0';
            depth += 1;
        }
        p->offs += 1;
    }
    if (n != NULL)
        *n = (i + (d * pow(10.0, -depth))) * mult;
    return true;
}

const char true_str[] = "true";
const char false_str[] = "false";

bool json_try_parse_bool(struct json_parser *p, bool *b) {
    if (strncasecmp(&p->buf[p->offs], true_str, sizeof(true_str) - 1) == 0) {
        p->offs += sizeof(true_str) - 1;
        if (b != NULL)
            *b = true;
        return true;
    } else if (strncasecmp(&p->buf[p->offs], false_str, sizeof(false_str) - 1) == 0) {
        p->offs += sizeof(false_str) - 1;
        if (b != NULL)
            *b = false;
        return true;
    } else {
        return false;
    }
}

const char null_str[] = "null";

bool json_try_parse_null(struct json_parser *p) {
    if (strncasecmp(&p->buf[p->offs], null_str, sizeof(null_str) - 1) == 0) {
        p->offs += sizeof(null_str) - 1;
        return true;
    } else {
        return false;
    }
}

const char undefined_str[] = "undefined";

bool json_try_parse_undefined(struct json_parser *p) {
    if (strncasecmp(&p->buf[p->offs], undefined_str, sizeof(undefined_str) - 1) == 0) {
        p->offs += sizeof(undefined_str) - 1;
        return true;
    } else {
        return false;
    }
}

bool json_value_skip(struct json_parser *p) {
    return (json_try_skip_string(p) ||
            json_try_skip_object(p) ||
            json_try_skip_array(p) ||
            json_try_parse_number(p, NULL) ||
            json_try_parse_bool(p, NULL) ||
            json_try_parse_null(p) ||
            json_try_parse_undefined(p));
};

bool json_array_next(struct json_parser *p) {
    if (p->state != ARRAY)
        return false;
    return json_value_skip(p);
}

int json_bookmark(struct json_parser *p) {
    return p->offs;
}

void json_restore(struct json_parser *p, int offs) {
    p->offs = offs;
}

void json_string_free(struct json_string *s) {
    free(s->s);
    free(s);
}

void json_parser_free(struct json_parser *s) {
    free(s);
}

void json_parser_print_state(struct json_parser *p) {
    printf("Current parser buffer: %d %.*s\n", p->buf[p->offs], 20, p->buf + p->offs);
}
