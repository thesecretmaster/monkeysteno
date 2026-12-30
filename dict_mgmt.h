#include "prefix_tree.h"

struct dict_mgmt;

struct dict_mgmt *dict_mgmt_init(int inotify_fd);
struct tree_value_head *dict_mgmt_lookup(struct dict_mgmt *dict, char *key, int key_len);
void dict_mgmt_inotify(struct dict_mgmt *dict, int inotify_fd, int inotify_wfd);
