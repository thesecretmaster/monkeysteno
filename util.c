#include <stdlib.h>
#include <string.h>
#include <sys/param.h>

char *expand_tilde(const char *path, int pathlen) {
    char *tildepos = memmem(path, pathlen, "~", 1);
    if (tildepos == NULL) {
        char *out = malloc(pathlen + 1);
        memcpy(out, path, pathlen);
        out[pathlen] = '\0';
        return out;
    }

    char *home = getenv("HOME");
    int home_len = strlen(home);
    char *out = malloc(home_len + pathlen); // +1 for nul byte, -1 for removed tilde
    memcpy(out, path, tildepos - path);
    memcpy(out + (tildepos - path), home, home_len);
    memcpy(out + (tildepos - path) + home_len, tildepos + 1, pathlen - ((tildepos + 1) - path));
    out[home_len + pathlen - 1] = '\0';
    return out;
}

const char conf_base[] = "/.config";
const char plover_base[] = "/plover";

#define CFG_MAX_SIZE 1024

char *plover_cfg_path(const char *path, int pathlen) {
    char *conf_dir = malloc(CFG_MAX_SIZE);
    char *xdg_conf_dir = getenv("XDG_CONFIG_HOME");
    int conf_prefix_len;
    if (xdg_conf_dir == NULL) {
        char *home = getenv("HOME");
        conf_prefix_len = strlen(home);
        memcpy(conf_dir, home, MIN(conf_prefix_len, CFG_MAX_SIZE));
        memcpy(conf_dir + conf_prefix_len, conf_base, sizeof(conf_base) - 1);
        conf_prefix_len += sizeof(conf_base) - 1;
    } else {
        conf_prefix_len = strlen(xdg_conf_dir);
        memcpy(conf_dir, xdg_conf_dir, MIN(conf_prefix_len, CFG_MAX_SIZE));
    }
    memcpy(conf_dir + conf_prefix_len, plover_base, sizeof(plover_base) - 1);
    conf_prefix_len += sizeof(plover_base) - 1;
    if (path != NULL) {
        if (path[0] != '/') {
            conf_dir[conf_prefix_len] = '/';
            conf_prefix_len += 1;
        }
        memcpy(conf_dir + conf_prefix_len, path, pathlen);
        conf_prefix_len += pathlen;
    }
    conf_dir[conf_prefix_len] = '\0';
    return conf_dir;
}
