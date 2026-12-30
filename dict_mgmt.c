#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <errno.h>
#include <unistd.h>
#include <sys/inotify.h>
#include "json_parser.h"
#include "prefix_tree.h"
#include "dict_mgmt.h"
#include "util.h"

const char dict_key[] = "dictionaries =";
const char cfg_file[] = "plover.cfg";
const char enabled_key[] = "enabled";
const char path_key[] = "path";
const char true_value[] = "true";
const char false_value[] = "false";

#define MAX_PATHS 64

int parse_plover_cfg(int fd, struct stat *fs, struct json_string (*paths)[MAX_PATHS], int *path_count) {
    fstat(fd, fs);
    char *base = mmap(NULL, fs->st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    char *dict_config_base = memmem(base, fs->st_size, dict_key, sizeof(dict_key) - 1) + sizeof(dict_key) - 1;

    struct json_parser *jp = json_parser_init(dict_config_base, fs->st_size - (dict_config_base - base));
    json_step(jp);

    struct json_string *s, *path = NULL;
    bool ended_ary = false;
    *path_count = 0;
    int logfd = open("dict_mgmt.log", O_CREAT | O_APPEND, S_IRUSR);
    while (!ended_ary) {
        json_step(jp);
        json_skip_space(jp);
        bool ended_obj = false;
        bool enabled = false;
        while (!ended_obj && json_parse_object_kv(jp, &s)) {
            if (s->len == sizeof(enabled_key) - 1 && memcmp(s->s, enabled_key, s->len) == 0) {
                if (!json_try_parse_bool(jp, &enabled)) {
                    // printf("ERROR READING ENABLED %.*s\n", 20, jp->buf + jp->offs);
                    json_string_free(s);
                    break;
                }
            } else if (s->len == sizeof(path_key) - 1 && memcmp(s->s, path_key, s->len) == 0) {
                path = json_try_parse_string(jp);
                if (path == NULL) {
                    // printf("ERROR READING PATH %.*s\n", 20, jp->buf + jp->offs);
                    json_string_free(s);
                    break;
                }
            } else {
                if (!json_value_skip(jp)) {
                    fprintf(stderr, "VALUE SKIP FAILED\n");
                    json_string_free(s);
                    break;
                }
            }
            json_string_free(s);
            if (!json_continue(jp, &ended_obj)) {
                fprintf(stderr, "Failed to locate next JSON object\n");
                break;
            }
            json_skip_space(jp);
        }
        if (path == NULL) {
            dprintf(logfd, "WARN: Element of dictionary list in plover.cfg with no file path. Skipping...\n");
        } else {
            if (enabled) {
                if (*path_count >= MAX_PATHS) {
                    dprintf(logfd, "Maximum 64 dictionaries can be loaded at a time. Skipping the rest... \n");
                    break;
                }
                (*paths)[*path_count] = *path;
                free(path);
                *path_count += 1;
            } else {
                dprintf(logfd, "Skipping disabled dictionary: %.*s\n", path->len, path->s);
                json_string_free(path);
            }
        }
        json_continue(jp, &ended_ary);
    }
    close(logfd);
    munmap(base, fs->st_size);
    free(jp);

    return fd;
}

#define FLIP_TREE true

struct tree_root *read_dict(int fd, struct stat *fs) {
    struct tree_root *root = tree_init();
    char *base = mmap(NULL, fs->st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    struct json_parser *jp = json_parser_init(base, fs->st_size);
    if (json_step(jp) == ERROR) {
        fprintf(stderr, "Failed to parse dictionary file\n");
        json_parser_print_state(jp);
        return root;
    }
    struct json_string *key;
    struct tree_value tv;
    bool ended = false;
    while (!ended) {
        json_skip_space(jp);
        if (!json_parse_object_kv(jp, &key)) {
            fprintf(stderr, "JSON parser error parsing dictionary file key\n");
            json_parser_print_state(jp);
            break;
        }
        struct json_string *value = json_try_parse_string(jp);
        if (value == NULL) {
            fprintf(stderr, "JSON parser error parsing dictionary file value\n");
            json_parser_print_state(jp);
            break;
        }
        tv.value = value->s;
        tv.value_len = value->len;
        if (FLIP_TREE) {
            tv.value = key->s;
            tv.value_len = key->len;
            tree_insert(root, value->s, value->len, &tv);
            json_string_free(value);
            free(key);
        } else {
            tv.value = value->s;
            tv.value_len = value->len;
            tree_insert(root, key->s, key->len, &tv);
            json_string_free(key);
            free(value);
        }
        json_skip_space(jp);
        json_continue(jp, &ended);
    }
    munmap(base, fs->st_size);
    json_parser_free(jp);
    return root;
}

const char plover_dir[] = "~/.config/plover";

struct dict_mgmt_node {
    char *path;
    int inotify_fd;
    struct tree_root *tree;
    struct dict_mgmt_node *next;
};

struct dict_mgmt {
    int plover_cfg_inotify_fd;
    struct dict_mgmt_node *nodes;
};

struct dict_mgmt *dict_mgmt_init(int inotify_fd) {
    struct stat fs;
    struct dict_mgmt *manager = malloc(sizeof(struct dict_mgmt));
    if (manager == NULL)
        return NULL;
    struct json_string paths[MAX_PATHS];
    int path_count;

    char *cfg_path_full = plover_cfg_path(cfg_file, sizeof(cfg_file) - 1);
    int plover_cfg_fd = open(cfg_path_full, O_RDONLY);
    fstat(plover_cfg_fd, &fs);
    parse_plover_cfg(plover_cfg_fd, &fs, &paths, &path_count);
    if (plover_cfg_fd < 0) {
        free(manager);
        return NULL;
    }
    manager->plover_cfg_inotify_fd = inotify_add_watch(inotify_fd, cfg_path_full, IN_MODIFY);
    free(cfg_path_full);
    close(plover_cfg_fd);

    char *plover_path = expand_tilde(plover_dir, sizeof(plover_dir) - 1);

    char oldcwd[128];
    getcwd(oldcwd, 127);
    oldcwd[127] = '\0';
    if (chdir(plover_path) != 0) {
        fprintf(stderr, "Failed chdir to %s: %s\n", plover_path, strerror(errno));
        return NULL;
    }
    free(plover_path);
    struct dict_mgmt_node *prev = NULL;
    struct dict_mgmt_node *root = NULL;
    int logfd = open("dict_mgmt.log", O_CREAT | O_APPEND, S_IRUSR);
    for (int i = 0; i < path_count; i++) {
        dprintf(logfd, "Loading dictionary %.*s\n", paths[i].len, paths[i].s);
        char *expanded_path = expand_tilde(paths[i].s, paths[i].len);
        char *full_path = realpath(expanded_path, NULL);
        if (full_path == NULL) {
            fprintf(stderr, "Failed to expand dictionary path \"%.*s\": %s\n", paths[i].len, paths[i].s, strerror(errno));
            goto loop_cleanup;
        }
        struct dict_mgmt_node *node = malloc(sizeof(struct dict_mgmt_node));
        int dict = open(full_path, O_RDONLY);
        fstat(dict, &fs);
        node->inotify_fd = inotify_add_watch(inotify_fd, full_path, IN_MODIFY);
        node->path = full_path;
        node->tree = read_dict(dict, &fs);
        close(dict);

        if (prev == NULL) {
            prev = node;
            manager->nodes = node;
        } else {
            prev->next = node;
            prev = node;
        }

        loop_cleanup:
            free(paths[i].s);
            free(expanded_path);
    }
    prev->next = NULL;

    if (chdir(oldcwd) != 0) {
        fprintf(stderr, "Failed returning chdir to %s: %s\n", oldcwd, strerror(errno));
        return manager;
    }

    return manager;
}

struct tree_value_head *dict_mgmt_lookup(struct dict_mgmt *dict, char *key, int key_len) {
    struct dict_mgmt_node *node = dict->nodes;
    int logfd = open("dict_mgmt.log", O_CREAT | O_APPEND, S_IRUSR);
    dprintf(logfd, "Looking up %.*s\n", key_len, key);
    fsync(logfd);
    close(logfd);
    while (node != NULL) {
        struct tree_value_head *v = tree_lookup(node->tree, key, key_len);
        if (v != NULL)
            return v;
        node = node->next;
    }
    return NULL;
}

void dict_mgmt_free(struct dict_mgmt *dict) {
    struct dict_mgmt_node *node = dict->nodes;
    while (node != NULL) {
        struct dict_mgmt_node *next = node->next;
        tree_free(node->tree);
        free(node->path);
        free(node);
        node = next;
    }
    free(dict);
}
void dict_mgmt_inotify(struct dict_mgmt *dict, int inotify_fd, int inotify_wfd) {
    struct stat fs;
    int logfd = open("dict_mgmt.log", O_CREAT | O_APPEND, S_IRUSR);
    if (dict->plover_cfg_inotify_fd == inotify_wfd) {
        dict_mgmt_free(dict);
        dict_mgmt_init(inotify_fd);

        struct json_string paths[MAX_PATHS];
        int path_count;
        char *cfg_path_full = plover_cfg_path(cfg_file, sizeof(cfg_file) - 1);
        int plover_cfg_fd = open(cfg_path_full, O_RDONLY);
        fstat(plover_cfg_fd, &fs);
        parse_plover_cfg(plover_cfg_fd, &fs, &paths, &path_count);
        if (plover_cfg_fd < 0) {
            return;
        }
        free(cfg_path_full);
        close(plover_cfg_fd);

        struct dict_mgmt_node *free_list_head = dict->nodes;
        struct dict_mgmt_node *new_list_head = NULL;
        struct dict_mgmt_node *new_list_tail = NULL;

        for (int i = 0; i < path_count; i++) {
            dprintf(logfd, "Reloading dictionary %.*s\n", paths[i].len, paths[i].s);
            char *expanded_path = expand_tilde(paths[i].s, paths[i].len);
            char *full_path = realpath(expanded_path, NULL);
            if (full_path == NULL) {
                fprintf(stderr, "Failed to expand dictionary path \"%.*s\": %s\n", paths[i].len, paths[i].s, strerror(errno));
                goto loop_cleanup;
            }
            int dictfd = open(full_path, O_RDONLY);
            fstat(dictfd, &fs);
            struct dict_mgmt_node *prev = NULL;
            struct dict_mgmt_node *node = free_list_head;
            bool found = false;
            while (node != NULL) {
                if (strcmp(node->path, paths[i].s) == 0) {
                    prev->next = node->next;
                    found = true;
                    if (new_list_head == NULL) {
                        new_list_head = node;
                        new_list_tail = node;
                    } else {
                        new_list_tail->next = node;
                        new_list_tail = node;
                    }
                    break;
                }
                prev = node;
                node = node->next;
            }
            if (!found) {
                struct dict_mgmt_node *node = malloc(sizeof(struct dict_mgmt_node));
                node->inotify_fd = inotify_add_watch(inotify_fd, full_path, IN_MODIFY);
                node->path = full_path;
                node->tree = read_dict(dictfd, &fs);
            }
            close(dictfd);

            loop_cleanup:
                free(paths[i].s);
                free(expanded_path);
        }

        dict->nodes = new_list_head;

        while (free_list_head != NULL) {
            inotify_rm_watch(inotify_fd, free_list_head->inotify_fd);
            tree_free(free_list_head->tree);
            struct dict_mgmt_node *next = free_list_head->next;
            free(free_list_head);
            free_list_head = next;
        }
    } else {
        struct dict_mgmt_node *node = dict->nodes;
        while (node != NULL) {
            if (node->inotify_fd == inotify_wfd) {
                dprintf(logfd, "Reloading dictionary %s\n", node->path);
                int dict = open(node->path, O_RDONLY);
                fstat(dict, &fs);
                struct tree_root *old_tree = node->tree;
                node->tree = read_dict(dict, &fs);
                free(old_tree);
                close(dict);
                break;
            }
            node = node->next;
        }
    }
    close(logfd);
}
