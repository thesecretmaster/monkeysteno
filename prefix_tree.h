#ifndef _PREFIX_TREE_H
#define _PREFIX_TREE_H
struct tree_root;

struct tree_value {
    char *value;
    int value_len;
};

/* ==========================================================
 * These values are not intended to be used in user code, but
 * they are included because they are required for the head
 * iteration macro
 */
union tree_value_u {
    struct tree_value *values;
    char *value;
};

struct tree_value_head {
    // The stupid trick: Save an allocation on the common case (single value) for no additional space.
    // If value_count < 0, content is content.value and points to a string of length -value_count (positive)
    // Otherwise, content is value.values and is a list of `struct tree_value` of length value_count
    int value_count;
    union tree_value_u content;
};

#define tree_head_iter(th, v, i, total) for \
    (int i = 0, total = ((th)->value_count < 0 ? 1 : (th)->value_count); \
     i < total && \
     (v.value_len = (th)->value_count < 0 ? -(th)->value_count  : (th)->content.values[i].value_len) && \
     (v.value     = (th)->value_count < 0 ? (th)->content.value : (th)->content.values[i].value); \
     i++)
/* ========================================================== */

struct tree_root *tree_init(void);

struct tree_value_head *tree_lookup(struct tree_root *root, char *value, int value_len);

int tree_insert(struct tree_root *root, char *key, int key_len, struct tree_value *value);

int tree_node_count(struct tree_root *chunk, int *value_count);

void tree_node_count2(struct tree_root *chunk, int depth);

void tree_print(struct tree_root *root);

void tree_free(struct tree_root *root);

#endif
