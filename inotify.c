#include <stdlib.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <fcntl.h>

int main() {
    char *filename = realpath("testfile", NULL);
    int f = open(filename, O_RDONLY);
    struct stat fs;
    fstat(f, &fs);
    int size = fs.st_size;
    lseek(f, size, SEEK_SET);

    int fd = inotify_init();
    int wfd = inotify_add_watch(fd, filename, IN_MODIFY | IN_DELETE_SELF | IN_MOVE_SELF);
    char buf[4096];

    char scrap[4096];
    struct inotify_event ev;
    while (1) {
        read(fd, &ev, sizeof(struct inotify_event));
        if (ev.len > 0) {
            read(fd, scrap, ev.len);
        }

        if (ev.mask & (IN_DELETE_SELF | IN_MOVE_SELF)) {
            printf("Delete and rewatch!\n");
            inotify_rm_watch(fd, wfd);
            wfd = inotify_add_watch(fd, filename, IN_MODIFY | IN_DELETE_SELF | IN_MOVE_SELF);

            close(f);
            f = open(filename, O_RDONLY);
            fstat(f, &fs);

            printf("Size change: %d -> %ld\n", size, fs.st_size);
            if (size < fs.st_size) {
                memset(buf, 0, sizeof(buf));
                lseek(f, size, SEEK_SET);
                read(f, buf, fs.st_size - size);
                printf("Got data (rw): %s\n", buf);
            }
            size = fs.st_size;
            lseek(f, size, SEEK_SET);
        }

        if (ev.mask & IN_MODIFY) {
            printf("Got mod\n");
            fstat(f, &fs);
            printf("Size change: %d -> %ld\n", size, fs.st_size);
            if (fs.st_size > size) {
                memset(buf, 0, sizeof(buf));
                read(f, buf, fs.st_size - size);
                printf("Got data: %s\n", buf);
            }
            size = fs.st_size;
        }
    }
    return 0;
}
