#include "prefix_tree.h"
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <sys/param.h>
#include <stdio.h>

struct tree_edge_node {
    // Stupid trick: If prefix is NULL, the prefix is 1 char and is in prefix_len
    char *prefix;
    int prefix_len;
    struct tree_value_head vhead;
    struct tree_edge_node_chunk *inner;
};

// NOTE: All chunk handling code assumes that it is not possible to have a fully empty chunk. All chunks
// have at least one node.
struct tree_edge_node_chunk {
    short int node_count;
    short int next_free;
    struct tree_edge_node_chunk *next;
    struct tree_edge_node nodes[];
};

struct node_chunk_iter {
    struct tree_edge_node_chunk *chunk;
    int chunk_idx;
};

#define tree_chunk_iter(chunko, node) for \
            (struct node_chunk_iter nci = {chunko, 0}; \
             (nci.chunk != NULL && nci.chunk_idx < nci.chunk->next_free) && \
             ((node) = &nci.chunk->nodes[nci.chunk_idx]); \
             (nci.chunk_idx + 1 == nci.chunk->next_free && nci.chunk->next != NULL ? ((nci.chunk_idx = 0) || (nci.chunk = nci.chunk->next)) : (nci.chunk_idx += 1)))



void node_chunk_iter_init(struct node_chunk_iter *nci, struct tree_edge_node_chunk *chunk) {
    nci->chunk = chunk;
    nci->chunk_idx = 0;
}

struct tree_edge_node *node_chunk_iter_get(struct node_chunk_iter *nci) {
    return &nci->chunk->nodes[nci->chunk_idx];
}

struct tree_edge_node *node_chunk_iter_next(struct node_chunk_iter *nci) {
    if (nci->chunk_idx < nci->chunk->next_free - 1 /* next_free points to a FREE node, not a readable one */) {
        nci->chunk_idx += 1;
    } else {
        if (nci->chunk->next == NULL) {
            return NULL;
        } else {
            nci->chunk = nci->chunk->next;
            nci->chunk_idx = 0;
        }
    }
    return node_chunk_iter_get(nci);
}

struct tree_root {
    struct tree_edge_node_chunk *head;
};

void tree_node_set_prefix(struct tree_edge_node *node, char *prefix, int prefix_len) {
    if (prefix_len == 1) {
        node->prefix = NULL;
        node->prefix_len = (int)(*prefix);
    } else {
        node->prefix = malloc(prefix_len);
        memcpy(node->prefix, prefix, prefix_len);
        node->prefix_len = prefix_len;
    }
}

void tree_node_replace_prefix(struct tree_edge_node *node, char *prefix, int prefix_len) {
    char *old_prefix = node->prefix;
    tree_node_set_prefix(node, prefix, prefix_len);
    if (old_prefix != NULL)
        free(old_prefix);
}

int tree_node_prefix_len(struct tree_edge_node *node) {
    return node->prefix == NULL ? 1 : node->prefix_len;
}

char *tree_node_prefix(struct tree_edge_node *node) {
    return node->prefix == NULL ? (char*)&node->prefix_len : node->prefix;
}


void tree_value_head_init(struct tree_value_head *tvh, struct tree_value *value) {
    if (value == NULL) {
        tvh->value_count = 0;
        tvh->content.value = NULL;
    } else {
        tvh->value_count = -value->value_len;
        tvh->content.value = value->value;
    }
}

void tree_value_head_add(struct tree_value_head *tvh, struct tree_value *value) {
    if (tvh->value_count == 0) {
        tvh->value_count = -value->value_len;
        tvh->content.value = value->value;
    } else if (tvh->value_count < 0) {
        struct tree_value old;
        old.value = tvh->content.value;
        old.value_len = -tvh->value_count;
        tvh->value_count = 2;
        tvh->content.values = malloc(sizeof(struct tree_value) * tvh->value_count);
        tvh->content.values[0] = old;
        tvh->content.values[1] = *value;
    } else {
        tvh->value_count += 1;
        tvh->content.values = realloc(tvh->content.values, sizeof(struct tree_value) * tvh->value_count);
        tvh->content.values[tvh->value_count - 1] = *value;
    }
}

struct tree_root *tree_init(void) {
    struct tree_root *root = malloc(sizeof(struct tree_root));
    root->head = NULL;
    return root;
}

void tree_free_inner(struct tree_edge_node_chunk *chunk) {
    struct tree_edge_node *node;
    tree_chunk_iter(chunk, node) {
        if (node->prefix != NULL)
            free(node->prefix);

        struct tree_value elem;
        tree_head_iter(&node->vhead, elem, i, value_count) {
            if (elem.value != NULL)
                free(elem.value);
        }
        if (node->vhead.value_count != 0 && node->vhead.value_count > 0) {
            free(node->vhead.content.values);
        }

        if (node->inner != NULL) {
            tree_free_inner(node->inner);
        }
    }
    while (chunk != NULL) {
        struct tree_edge_node_chunk *prev = chunk;
        chunk = chunk->next;
        free(prev);
    }
}

void tree_free(struct tree_root *root) {
    tree_free_inner(root->head);
    free(root);
}

void tree_print_inner(struct tree_edge_node_chunk *chunk, int depth) {
    struct tree_edge_node *node;
    tree_chunk_iter(chunk, node) {
        printf("%*s", depth, "");
        if (tree_node_prefix(node) != NULL) {
            printf("%.*s =", tree_node_prefix_len(node), tree_node_prefix(node));
        } else {
            printf(". =");
        }
        struct tree_value elem;
        tree_head_iter(&node->vhead, elem, i, value_count) {
            printf(" %.*s", elem.value_len, elem.value);
            if (i < value_count - 1) {
                printf(",");
            }
        }
        printf("\n");
        if (node->inner != NULL) {
            tree_print_inner(node->inner, depth + tree_node_prefix_len(node));
        }
    }
}

void tree_print(struct tree_root *root) {
    if (root->head == NULL)
        return;
    tree_print_inner(root->head, 0);
}

int tree_node_count_inner(struct tree_edge_node_chunk *chunk, int *value_count) {
    int key_count = 0;
    struct tree_edge_node *node;
    tree_chunk_iter(chunk, node) {
        key_count += 1;
        if (value_count != NULL) {
            struct tree_value elem;
            tree_head_iter(&node->vhead, elem, _i, _vc) {
                *value_count += 1;
            }
        }
        key_count += tree_node_count_inner(node->inner, value_count);
    }
    return key_count;
}

int tree_node_count(struct tree_root *root, int *value_count) {
    return tree_node_count_inner(root->head, value_count);
}

struct tree_edge_node *init_node(struct tree_edge_node *new_node, char *key, int key_len, struct tree_value *value) {
    tree_node_set_prefix(new_node, key, key_len);
    tree_value_head_init(&new_node->vhead, value);
    new_node->inner = NULL;
    return new_node;
}

int chunk_size_predictor(int depth, char *prefix, int prefix_len, int key_depth) {
    if (depth == 0)
        return 32;
    if (depth == 1)
        return 12;
    if (depth < 4)
        return 6;
    return 2;
    if (prefix != NULL) {
        if (prefix[0] == '\'')
            return 3;
        if (prefix[0] == '}')
            return 1;
        if (prefix[0] >= 'a' && prefix[0] <= 'z') {
            if (depth > 1)
                depth -= 1;
        } else {
            depth += 1;
        }
    }
    return depth > 3 ? 1 : (int[]){30, 12, 6, 2}[depth];
}

struct tree_edge_node_chunk *init_chunk(int size) {
    int node_bytes = sizeof(struct tree_edge_node) * size;
    struct tree_edge_node_chunk *chunk = malloc(sizeof(struct tree_edge_node_chunk) + node_bytes);
    // printf("Allocating new chunk %p (%ld + %d)\n", chunk, sizeof(struct tree_edge_node_chunk), node_bytes);
    chunk->next_free = 0;
    chunk->next = NULL;
    chunk->node_count = size;
    return chunk;
}

struct tree_edge_node *chunk_next(struct tree_edge_node_chunk *chunk) {
    // printf("Getting next chunk\n");
    while (true) {
        // printf("I looking at %d/%d (%p)\n", chunk->next_free, chunk->node_count, chunk);
        if (chunk->next_free < chunk->node_count) {
            // printf("A returning %d/%d (%p)\n", chunk->next_free, chunk->node_count, chunk);
            struct tree_edge_node *v = chunk->nodes + chunk->next_free;
            chunk->next_free += 1;
            return v;
        } else if (chunk->next != NULL) {
            // printf("B stepping %p -> %p\n", chunk, chunk->next);
            chunk = chunk->next;
        } else {
            // printf("C updating %d/%d (%p), returning fresh\n", chunk->next_free, chunk->node_count, chunk);
            chunk->next = init_chunk(MAX(1, chunk->node_count / 2));
            chunk->next->next_free += 1;
            return &chunk->next->nodes[0];
        }
    }
}

int memcmp_depth(char *s1, char *s2, int n) {
    int match_depth = 0;
    while (match_depth < n && s1[match_depth] == s2[match_depth]) {
        match_depth += 1;
    }
    return match_depth;
}

int tree_insert(struct tree_root *root, char *key, int key_len, struct tree_value *value) {
    // Special case: Normally NULL prefix means prefix_len is overloaded BUT it can also mean
    // fully empty tree. We cannot use the helpers here because the helpers don't handle the fully
    // empty tree case
    // tree_print(root);
    // printf("Starting insert %.*s\n", key_len, key);
    if (root->head == NULL) {
        root->head = init_chunk(chunk_size_predictor(0, NULL, 0, 0));
        init_node(chunk_next(root->head), key, key_len, value);
        return 0;
    }

    int key_idx = 0;
    int depth = 0;
    struct node_chunk_iter nci;
    node_chunk_iter_init(&nci, root->head);
    struct tree_edge_node *node = node_chunk_iter_get(&nci);
    while (key_idx < key_len) {
        if (tree_node_prefix(node)[0] == key[key_idx]) {
            // Cases:
            // key = abcde node->prefix = abc (go to inner, if null add)
            // key = abc node->prefix = abcde (break node into 'abc' with a 'de' child)
            // key = abc node->prefix = abc (yay!)
            int cmp_depth = MIN(tree_node_prefix_len(node), key_len - key_idx);
            int match_depth = memcmp_depth(tree_node_prefix(node), key + key_idx, cmp_depth);
            // memcmp doesn't work like this :/
            // int match_depth = abs(memcmp(node->prefix, key + key_idx, cmp_depth));
            // if (match_depth == 0)
            //     match_depth = cmp_depth;

            if (match_depth == tree_node_prefix_len(node) && match_depth == key_len - key_idx) {
                // Key is already taken
                tree_value_head_add(&node->vhead, value);
                return 1;
            } else if (match_depth == tree_node_prefix_len(node)) {
                // Key is longer than prefix
                if (node->inner != NULL) {
                    key_idx += tree_node_prefix_len(node);
                    depth += 1;
                    node_chunk_iter_init(&nci, node->inner);
                    node = node_chunk_iter_get(&nci);
                } else {
                    // Split on the end of the node (i.e. add inner)
                    if (node->inner != NULL)
                        return -3;
                    key_idx += tree_node_prefix_len(node);
                    node->inner = init_chunk(chunk_size_predictor(depth, tree_node_prefix(node), tree_node_prefix_len(node), key_idx));
                    node = chunk_next(node->inner);
                    init_node(node, key + key_idx, key_len - key_idx, value);
                    return 2;
                }
            } else {
                // Matching subset of prefix is longer than or same length as key
                // Ex:
                // 1. prefix = abcde key = abc
                // 2. prefix = abcde key = abcef
                // 3. prefix = abcde key = abcdefgh
                // Split at match_depth (this could also be the end of the key) (i.e. break this node and add 2 inners

                // Allocate new child nodes
                struct tree_edge_node_chunk *children = init_chunk(chunk_size_predictor(depth, tree_node_prefix(node), match_depth, key_idx));
                struct tree_edge_node *child = chunk_next(children);

                // Reorganize prefixes
                tree_node_set_prefix(child, tree_node_prefix(node) + match_depth, tree_node_prefix_len(node) - match_depth);
                tree_node_replace_prefix(node, tree_node_prefix(node), match_depth);

                // Move children to grandchildren
                child->inner = node->inner;
                node->inner = children;

                bool key_perfect_match = key_len - key_idx == match_depth;

                // Move old value to child
                child->vhead = node->vhead;
                // Clear new value (or set it, if `node` is an exact match for `key`)
                tree_value_head_init(&node->vhead, key_perfect_match ? value : NULL);

                // Add the new value as a child
                if (!key_perfect_match) {
                    key_idx += match_depth; // Bump index since now we've stepped deeper in to the tree
                    init_node(chunk_next(children), key + key_idx, key_len - key_idx, value);
                }

                return 3;
            }
        } else if ((node = node_chunk_iter_next(&nci)) == NULL) {
            // Nothing matches the prefix, add a fresh node to the end
            node = chunk_next(nci.chunk);
            init_node(node, key + key_idx, key_len - key_idx, value);
            return 4;
        }
    }
    return -1;
}

struct tree_value_head *tree_lookup(struct tree_root *root, char *value, int value_len) {
    if (root->head == NULL)
        return NULL;

    int value_idx = 0;
    struct node_chunk_iter nci;
    node_chunk_iter_init(&nci, root->head);
    struct tree_edge_node *node = node_chunk_iter_get(&nci);
    while (node != NULL) {
        if (tree_node_prefix_len(node) <= value_len - value_idx && memcmp(tree_node_prefix(node), value + value_idx, tree_node_prefix_len(node)) == 0) {
            if (tree_node_prefix_len(node) < value_len - value_idx) {
                value_idx += tree_node_prefix_len(node);
                node_chunk_iter_init(&nci, node->inner); // Reset on node->inner to step in
                node = node_chunk_iter_get(&nci);
            } else if (tree_node_prefix_len(node) == value_len - value_idx) {
                return &node->vhead;
            }
        } else {
            node = node_chunk_iter_next(&nci);
        }
    }
    return NULL;
}

void tree_node_count2_inner(struct tree_edge_node_chunk *chunk, int depth) {
    struct tree_edge_node *node;
    int k = 0;
    tree_chunk_iter(chunk, node) {
        k += 1;
        if (depth < 2) {
            int c = 0;
            struct tree_edge_node *nodei;
            tree_chunk_iter(node->inner, nodei) {
                c += 1;
            }
            // struct tree_value elem;
            // tree_head_iter(&node->vhead, elem, _i, _vc) {
            //     *value_count += 1;
            // }
            printf("%*s%.*s has %d values\n", depth * 2, "", tree_node_prefix_len(node), tree_node_prefix(node), c);
            tree_node_count2_inner(node->inner, depth + 1);
        }
    }
}

void tree_node_count2(struct tree_root *root, int depth) {
    tree_node_count2_inner(root->head, depth);
}

