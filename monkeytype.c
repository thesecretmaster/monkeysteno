#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <string.h>
#include <stdlib.h>
#include "monkeytype.h"
#include "json_parser.h"
#include <stdio.h>

// #define DEBUG_QUOTE_ID 6583

const char quotes_key[] = "quotes";
const char text_key[] = "text";
const char length_key[] = "length";
#ifdef DEBUG_QUOTE_ID
const char id_key[] = "id";
#endif

#define BOOKMARK_PAGE_SIZE 4096

struct bookmark_page {
    int idx;
    struct bookmark_page *next;
    int bookmarks[BOOKMARK_PAGE_SIZE];
};

char *mt_random(int *len) {
    int fd = open("english.json", O_RDONLY);
    struct stat fs;
    fstat(fd, &fs);
    char *base = mmap(NULL, fs.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    struct json_parser *jp = json_parser_init(base, fs.st_size);
    json_step(jp);
    struct json_string *s;
    bool found_key = false;
    json_skip_space(jp);
    bool ended_toplevel = false;
    while (!ended_toplevel && json_parse_object_kv(jp, &s)) {
        // printf("Checking key %.*s\n", s->len, s->s);
        if (s->len == sizeof(quotes_key) - 1 && memcmp(s->s, quotes_key, sizeof(quotes_key) - 1) == 0) {
            found_key = true;
            json_string_free(s);
            break;
        } else {
            json_string_free(s);
            json_value_skip(jp);
            json_continue(jp, &ended_toplevel);
            json_skip_space(jp);
        }
    }
    if (!found_key) {
        fprintf(stderr, "Failed to locate \"quote\" key in quotes JSON\n");
        return NULL;
    }

    bool ended_quotes = false;
    struct bookmark_page *page = malloc(sizeof(struct bookmark_page));
    page->idx = 0;
    page->next = NULL;
    struct bookmark_page *root = page;
    int total_bookmarks = 0;
    json_step(jp);
    int pending_bookmark;
#ifdef DEBUG_QUOTE_ID
    int target_offs = -1;
#endif
    while (!ended_quotes) {
        json_skip_space(jp);
        pending_bookmark = json_bookmark(jp);
        // if (page->idx == BOOKMARK_PAGE_SIZE) {
        //     struct bookmark_page *prev = page;
        //     page = malloc(sizeof(struct bookmark_page));
        //     page->next = NULL;
        //     page->idx = 0;
        //     prev->next = page;
        // }
        // page->bookmarks[page->idx] = pending_bookmark;
        // page->idx += 1;
        // total_bookmarks += 1;
        // if (!json_value_skip(jp))
        //     break;
        // if (!json_skip_space(jp))
        //     break;
        // json_continue(jp, &ended_quotes);
        json_step(jp);
        bool ended_quote = false;
        double n;
        int iters = 0;
        json_skip_space(jp);
        while (!ended_quote && json_parse_object_kv(jp, &s)) {
            // printf("Quote key %.*s\n", s->len, s->s);
#ifdef DEBUG_QUOTE_ID
            if (s->len == sizeof(id_key) - 1 && memcmp(s->s, id_key, sizeof(id_key) - 1) == 0) {
                if (!json_try_parse_number(jp, &n)) {
                    printf("Failed to parse number ");
                    json_parser_print_state(jp);
                } else {
                    if (n == DEBUG_QUOTE_ID) {
                        target_offs = pending_bookmark;
                    }
                }
            } else
#endif
            if (s->len == sizeof(length_key) - 1 && memcmp(s->s, length_key, sizeof(length_key) - 1) == 0) {
                json_try_parse_number(jp, &n);
                if (n > 300.0) {
                    if (page->idx == BOOKMARK_PAGE_SIZE) {
                        struct bookmark_page *prev = page;
                        page = malloc(sizeof(struct bookmark_page));
                        page->next = NULL;
                        page->idx = 0;
                        prev->next = page;
                    }
                    page->bookmarks[page->idx] = pending_bookmark;
                    page->idx += 1;
                    total_bookmarks += 1;
                }
            } else {
                json_value_skip(jp);
            }
            json_skip_space(jp);
            json_continue(jp, &ended_quote);
            json_skip_space(jp);
        }
        json_skip_space(jp);
        json_continue(jp, &ended_quotes);
    }
    page = root;
    // printf("Total bookmarks %d\n", total_bookmarks);
    int bookmark_idx = arc4random_uniform(total_bookmarks);
    while (bookmark_idx - BOOKMARK_PAGE_SIZE >= 0) {
        struct bookmark_page *prev = page;
        page = page->next;
        free(prev);
        bookmark_idx -= BOOKMARK_PAGE_SIZE;
    }
    json_restore(jp, page->bookmarks[bookmark_idx]);
#ifdef DEBUG_QUOTE_ID
    if (target_offs != -1)
        json_restore(jp, target_offs);
#endif
    json_step(jp);
    json_skip_space(jp);
    bool ended_quote = false;
    struct json_string *v = NULL;
    while (!ended_quote && json_parse_object_kv(jp, &s)) {
        // printf("Quote key %.*s\n", s->len, s->s);
        if (s->len == sizeof(text_key) - 1 && memcmp(s->s, text_key, sizeof(text_key) - 1) == 0) {
            v = json_try_parse_string(jp);
            // printf("Text key! %.*s\n", v->len, v->s);
        } else {
            json_value_skip(jp);
        }
        json_continue(jp, &ended_quote);
        json_skip_space(jp);
    }
    munmap(base, fs.st_size);
    if (v == NULL)
        return NULL;
    // TODO: Make uniform string type
    if (len != NULL)
        *len = v->len;
    return v->s;
}
