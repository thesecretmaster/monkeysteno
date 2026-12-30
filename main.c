#include "prefix_tree.h"
#define _GNU_SOURCE // For memrchr
#include <stdio.h>
#include <time.h>
#define NCURSES_WIDECHAR true
#include <ncurses.h>
#include <panel.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/param.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <sys/timerfd.h>
#include <fcntl.h>
#include <unistd.h>
#include <locale.h>
#include <ctype.h>
#include "dict_mgmt.h"
#include "monkeytype.h"
#include "util.h"

static void finish(int sig);

char stroke_log_file[] = "strokes.log";
char clippy_file[] = "clippy_2.org";

const char steno_order[] = "#STKPWHRAO*EUFRPBLGTSDZ";
const wchar_t wsteno_order[] = L"#STKPWHRAO*EUFRPBLGTSDZ";

#define PAPER_TAPE_WIDTH (sizeof(steno_order) - 1)
#define CLIPPY_HEIGHT 8
#define LIVE_HEIGHT 4

void mvwaddstr_wrap(WINDOW *win, char *str) {
    int len = strlen(str);
    int x, y;
    getyx(win, y, x);
    int cols = getmaxx(win) - 1;
    int offs = MIN(len, cols - x);
    int padding_required = 0;
    while (str[offs] != ' ' && offs < len) {
        padding_required += 1;
        offs -= 1;
    }
    if (offs > 0)
        waddnstr(win, str, offs);
    while (padding_required > 0) {
        waddstr(win, " ");
        padding_required -= 1;
    }
    while (offs < len) {
        y += 1;
        while (str[offs] == ' ' && offs < len)
            offs += 1;
        int next_step = MIN(cols, len - offs);
        if (next_step < len - offs) {
            while (str[offs + next_step] != ' ' && next_step > 0) {
                padding_required += 1;
                next_step -= 1;
            }
        }
        mvwaddnstr(win, y, 0, str + offs, next_step);
        while (padding_required > 0) {
            waddstr(win, " ");
            padding_required -= 1;
        }
        offs += next_step;
    }
}

int prev_line_len(WINDOW *win, char *str, int line_nr) {
    int len = strlen(str);
    int x = 0, y = 0;
    int cols, rows;
    getmaxyx(win, rows, cols);
    cols -= 1;
    int offs = 0;
    while (offs < len) {
        while (str[offs] == ' ' && offs < len)
            offs += 1;
        int next_step = MIN(cols, len - offs);
        if (next_step < len - offs) {
            while (str[offs + next_step] != ' ' && next_step > 0) {
                next_step -= 1;
            }
        }
        offs += next_step;
        y += 1;
        if (y >= line_nr) {
            return next_step;
        }
    }
    return 0; // ERROR
}

#define STENO_KEYBOARD_BLOCKS true
#define STENO_KEYBOARD_DIMMING true

#define IS_BM(A) ((bm << idx & 0x80000000) || STENO_KEYBOARD_DIMMING ? (STENO_KEYBOARD_BLOCKS ? A : &wsteno_order[idx]) : L" ")
#define SET_BM_ATTR (STENO_KEYBOARD_DIMMING ? wattrset(live, bm << idx & 0x80000000 ? (A_NORMAL | COLOR_PAIR(3)) : (A_DIM | COLOR_PAIR(0))) : 0)
void render_kb(WINDOW *live, uint32_t bm) {
    int idx = 0;
    SET_BM_ATTR;
    for (int j = 0; j <= 18; j += 1) {
        mvwaddnwstr(live, 0, j, IS_BM(L"\u2584"), 1);
    }
    idx += 1;
    for (int j = 0; j <= 18; j += 2) {
        for (int i = 1; i <= 2; i++) {
            if ((j == 8 || j == 0) && i == 2) {
                idx -= 1;
                SET_BM_ATTR;
                mvwaddnwstr(live, i, j, IS_BM(L"\u2588"), 1);
                idx += 1;
            } else {
                SET_BM_ATTR;
                mvwaddnwstr(live, i, j, IS_BM(L"\u2587"), 1);
                idx += 1;
            }
        }
        if (j == 6) {
            SET_BM_ATTR;
            mvwaddnwstr(live, 3, j - 2, IS_BM(L"\u2585"), 1);
            idx += 1;
            SET_BM_ATTR;
            mvwaddnwstr(live, 3, j, IS_BM(L"\u2585"), 1);
            idx += 1;
        } else if (j == 8) {
            SET_BM_ATTR;
            mvwaddnwstr(live, 3, j + 2, IS_BM(L"\u2585"), 1);
            idx += 1;
            SET_BM_ATTR;
            mvwaddnwstr(live, 3, j + 4, IS_BM(L"\u2585"), 1);
            idx += 1;
        }
    }
}

enum test_status {
    PRE_START,
    RUNNING,
    FINISHED
};

struct test_state {
    char *textblock;
    int textblock_len;

    int pos;
    int last_space;
    int last_correct;
    int offset;
};

struct test_stats {
    int word_count;
    int stroke_count;
    int undo_count;
    struct timespec test_start;
};

void init_test_stats(struct test_stats *stats) {
    stats->word_count = 0;
    stats->stroke_count = 0;
    stats->undo_count = 0;
    stats->test_start.tv_sec = 0;
    stats->test_start.tv_nsec = 0;
}

// Return: Loose "should i refresh or not" signal
bool render_wpm_string(struct test_stats *stats, WINDOW* wpm) {
    char wpm_string[] = " WPM:     | SPM:     ";
    if (stats->test_start.tv_sec == 0 && stats->test_start.tv_nsec == 0) {
        mvwaddstr(wpm, 0, 0, wpm_string);
        return false;
    } else {
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        int time_diff = now.tv_sec - stats->test_start.tv_sec;
        if (time_diff > 3) {
            int wpm_strlen = snprintf(wpm_string, sizeof(wpm_string), " WPM: %3.0f | SPM: %3.0f", (double)(stats->word_count * 60) / (double)time_diff, (double)(stats->stroke_count * 60) / (double)time_diff);
            mvwaddnstr(wpm, 0, 0, wpm_string, wpm_strlen);
        }
        return true;
    }
}

void start_test(struct test_state *state, WINDOW *main) {
    state->textblock = mt_random(&state->textblock_len);
    // char textblock[] = "So, the gods don't hand out all their gifts at once, not build and brains and flowing speech to all. One man may fail to impress us with his looks but a god can crown words with beauty, charm, and men look on with delight when he speaks out. Never faltering, filled with winning self-control, he shines forth at assembly grounds and people gaze at him like a god when he walks through the streets.";

    // state->textblock = "I ate a cat.";
    // state->textblock_len = strlen(state->textblock);

    wattrset(main, A_DIM);
    mvwaddstr_wrap(main, state->textblock);
    wmove(main, 0, 0);

    state->pos = 0;
    state->last_space = 0;
    state->last_correct = 0;
    state->offset = 0;
}

enum test_status input_test(struct test_state *state, struct test_stats *stats, WINDOW *main, int c) {
    if (c == ' ' && state->pos == 0) {
        return PRE_START;
    }
    if (c == KEY_BACKSPACE) {
        if (state->pos == 0) {
            return RUNNING;
        }
        state->pos -= 1;
        int x, y;
        getyx(main, y, x);
        if (x > 0) {
            x -= 1;
        } else if (y > 0) {
            y -= 1;
            x = MIN(prev_line_len(main, state->textblock, y) + state->offset, getmaxx(main) - 1);
        }
        if (state->offset > 0) {
            state->offset -= 1;
            wmove(main, y, x);
            wechochar(main, state->textblock[state->pos - state->offset]);
            wattrset(main, A_DIM | COLOR_PAIR(0));
            mvwaddstr_wrap(main, state->textblock + state->pos - state->offset + 1);
            mvwaddstr_wrap(main, "                                                                         ");
            wmove(main, y, x);
        } else {
            wmove(main, y, x);
            wattrset(main, A_DIM | COLOR_PAIR(0));
            wechochar(main, state->textblock[state->pos]);
            wattrset(main, A_BOLD);
            wmove(main, y, x);
        }

        if (state->textblock[state->pos] == ' ' || state->pos == 0) {
            stats->word_count -= 1;
            state->last_space = state->pos;
        }

        if (state->last_correct > state->pos) {
            state->last_correct = state->pos;
        }
        return RUNNING;
    }

    state->pos += 1;


    if (c == state->textblock[state->pos - 1] && state->last_correct == state->pos - 1) {
        state->last_correct = state->pos;
        if (c == ' ') {
            state->last_space = state->pos;
            char *next_space = memchr(state->textblock + state->pos, ' ', state->textblock_len - state->pos);
            if (next_space != NULL && getcurx(main) + (next_space - (state->textblock + state->pos)) >= getmaxx(main) - 1) {
                wechochar(main, '\n');
                return RUNNING;
            }
        }
        if (state->textblock[state->pos] == ' ') {
            stats->word_count += 1;
        }
    }

    if (c == state->textblock[state->pos - 1] && state->last_correct == state->pos) {
        wattrset(main, COLOR_PAIR(0) | A_BOLD);
        wechochar(main, c);
        state->last_correct = state->pos;
    } else {
        wattrset(main, COLOR_PAIR(1) | A_UNDERLINE);
        wechochar(main, c);
    }

    if (state->offset > 0 || (state->textblock[state->pos - 1] == ' ' && state->last_correct != state->pos)) {
        state->offset += 1;
        int x, y;
        getyx(main, y, x);
        wattrset(main, A_DIM | COLOR_PAIR(0));
        mvwaddstr_wrap(main, state->textblock + state->pos - state->offset);
        mvwaddstr_wrap(main, "                                                                         ");
        wmove(main, y, x);
    }

    if (state->last_correct == state->textblock_len) {
        return FINISHED;
    }

    wrefresh(main);
    return RUNNING;
}

int main(int argc, char *argv[]) {
    setlocale(LC_ALL, ""); // required for ncursesw
    signal(SIGINT, finish);
    initscr();
    noecho();
    keypad(stdscr, TRUE);
    cbreak();
    nonl();
    use_default_colors();
    curs_set(2); // Blinking

    if (has_colors()) {
        start_color();

        /*
         * Simple color assignment, often all we need.  Color pair 0 cannot
         * be redefined.  This example uses the same value for the color
         * pair as for the foreground color, though of course that is not
         * necessary:
         */
        init_pair(1, COLOR_RED,     -1);
        init_pair(2, COLOR_GREEN,   -1);
        init_pair(3, COLOR_YELLOW,  -1);
        init_pair(4, COLOR_BLUE,    -1);
        init_pair(5, COLOR_CYAN,    -1);
        init_pair(6, COLOR_MAGENTA, -1);
        init_pair(7, COLOR_WHITE,   -1);
    }

    refresh();
    WINDOW *ptbor = newwin(LINES - CLIPPY_HEIGHT - LIVE_HEIGHT, PAPER_TAPE_WIDTH + 2, LIVE_HEIGHT, COLS - (PAPER_TAPE_WIDTH + 2));
    wborder(ptbor, ACS_VLINE, ACS_VLINE, ACS_HLINE, ACS_HLINE, ACS_ULCORNER, ACS_URCORNER, ACS_LLCORNER, ACS_LRCORNER);
    wmove(ptbor, 0, 1);
    waddstr(ptbor, steno_order);
    wrefresh(ptbor);
    delwin(ptbor);

    bool lookup_visible = false;
    WINDOW *lookup = newwin(LINES - CLIPPY_HEIGHT - LIVE_HEIGHT - 2, PAPER_TAPE_WIDTH, LIVE_HEIGHT + 1, COLS - PAPER_TAPE_WIDTH - 1);

    WINDOW *pt     = newwin(LINES - CLIPPY_HEIGHT - LIVE_HEIGHT - 2, PAPER_TAPE_WIDTH, LIVE_HEIGHT + 1, COLS - PAPER_TAPE_WIDTH - 1);

    PANEL *pt_pan = new_panel(pt);
    PANEL *lookup_pan = new_panel(lookup);

    update_panels();

    WINDOW *live = newwin(LIVE_HEIGHT, PAPER_TAPE_WIDTH, 0, COLS - PAPER_TAPE_WIDTH + 1);
    render_kb(live, 0x00000000);
    wrefresh(live);

    WINDOW *clippybor = newwin(CLIPPY_HEIGHT, COLS, LINES - CLIPPY_HEIGHT, 0);
    wborder(clippybor, ACS_VLINE, ACS_VLINE, ACS_HLINE, ACS_HLINE, ACS_ULCORNER, ACS_URCORNER, ACS_LLCORNER, ACS_LRCORNER);
    wrefresh(clippybor);
    delwin(clippybor);

    WINDOW *clippywin = newwin(CLIPPY_HEIGHT - 2, COLS - 2, LINES - CLIPPY_HEIGHT + 1, 1);
    scrollok(clippywin, TRUE);

    WINDOW *mainbor = newwin(LINES - CLIPPY_HEIGHT, COLS - (PAPER_TAPE_WIDTH + 2), 0, 0);
    wborder(mainbor, ACS_VLINE, ACS_VLINE, ACS_HLINE, ACS_HLINE, ACS_ULCORNER, ACS_URCORNER, ACS_LLCORNER, ACS_LRCORNER);
    wrefresh(mainbor);
    delwin(mainbor);

    int main_width = COLS - (PAPER_TAPE_WIDTH + 2) - 4;
    int main_height = LINES - 2 - CLIPPY_HEIGHT;
    WINDOW *main = newwin(main_height, main_width + 1, 1, 2);

    WINDOW *wpm = newwin(1, 21, main_height + 1, main_width + 3 - 21);

    int epollfd = epoll_create(2);
    struct epoll_event ev;
    ev.events = EPOLLIN;
    ev.data.fd = 0;
    epoll_ctl(epollfd, EPOLL_CTL_ADD, 0, &ev);

    int inotify_fd = inotify_init();
    char *stroke_log_path = plover_cfg_path(stroke_log_file, sizeof(stroke_log_file) - 1);
    char *clippy_path = plover_cfg_path(clippy_file, sizeof(clippy_file) - 1);
    int stroke_log_wd = inotify_add_watch(inotify_fd, stroke_log_path, IN_MODIFY);
    int clippy_wd = inotify_add_watch(inotify_fd, clippy_path, IN_MODIFY);
    ev.data.fd = inotify_fd;
    epoll_ctl(epollfd, EPOLL_CTL_ADD, inotify_fd, &ev);

    int stats_updater_fd = timerfd_create(CLOCK_MONOTONIC, 0x0);
    ev.data.fd = stats_updater_fd;
    epoll_ctl(epollfd, EPOLL_CTL_ADD, stats_updater_fd, &ev);

    const char stroke_canary[] = "Stroke(";
    struct stat fs;
    int stroke_log = open(stroke_log_path, O_RDONLY);
    free(stroke_log_path);
    fstat(stroke_log, &fs);
    int stroke_log_size = fs.st_size;
    lseek(stroke_log, stroke_log_size, SEEK_SET);

    int clippy = open(clippy_path, O_RDONLY);
    free(clippy_path);
    int first_clippy = true;
    fstat(clippy, &fs);
    int clippy_size = fs.st_size;
    lseek(clippy, clippy_size, SEEK_SET);

    struct dict_mgmt *dict_manager = dict_mgmt_init(inotify_fd);

    char buf[4096];
    char scrap[4096];
    char lookup_buf[1024];
    struct inotify_event in_ev;
    struct itimerspec timerfd_time;
    struct test_state state;
    struct test_stats stats;
    init_test_stats(&stats);
    render_wpm_string(&stats, wpm);
    wnoutrefresh(wpm);
    start_test(&state, main);
    wnoutrefresh(main);
    doupdate();
    enum test_status status = PRE_START;
    for (;;) {
        epoll_wait(epollfd, &ev, 1, -1);
        if (ev.data.fd == 0) {
            int c = getch();     /* refresh, accept single keystroke of input */
            if (status == FINISHED) {
                if (c == '\r') {
                    init_test_stats(&stats);
                    render_wpm_string(&stats, wpm);
                    wnoutrefresh(wpm);
                    wclear(main);
                    start_test(&state, main);
                    wnoutrefresh(main);
                    wclear(clippywin);
                    wnoutrefresh(clippywin);
                    wclear(pt);
                    wnoutrefresh(pt);
                    render_kb(live, 0x0);
                    wnoutrefresh(live);
                    wnoutrefresh(main);
                    doupdate();
                    fstat(stroke_log, &fs);
                    stroke_log_size = fs.st_size;
                    lseek(stroke_log, stroke_log_size, SEEK_SET);
                    fstat(clippy, &fs);
                    clippy_size = fs.st_size;
                    lseek(clippy, clippy_size, SEEK_SET);

                    status = PRE_START;
                }
                continue;
            }
            if (c == KEY_F(5)) {
                lookup_visible = !lookup_visible;
                if (lookup_visible) {
                    wclear(lookup);
                    char *tbl;
                    if (state.pos == 0) {
                        tbl = state.textblock;
                    } else if (state.textblock[state.pos] == ' ') {
                        tbl = state.textblock + state.pos + 1;
                    } else {
                        tbl = memrchr(state.textblock, ' ', state.pos) + 1;
                    }
                    int tbl_len = (char*)memchr(tbl, ' ', state.textblock_len - (tbl - state.textblock)) - tbl;
                    memcpy(lookup_buf, tbl, MIN(tbl_len, sizeof(lookup_buf)));
                    lookup_buf[tbl_len] = '\0';
                    waddstr(lookup, "Lookup: \"");
                    waddnstr(lookup, lookup_buf, tbl_len);
                    waddstr(lookup, "\"\n");
                    struct tree_value_head *values;
                    values = dict_mgmt_lookup(dict_manager, lookup_buf, tbl_len);
                    bool diff_lower = false;
                    for (int i = 0; i < tbl_len; i++) {
                        char l = tolower(lookup_buf[i]);
                        if (l != lookup_buf[i]) {
                            diff_lower = true;
                            lookup_buf[i] = l;
                        }
                    }
                    int added = 0;
                    struct tree_value v;
                    if (values != NULL) {
                        tree_head_iter(values, v, i, total) {
                            added += 1;
                            waddnstr(lookup, v.value, v.value_len);
                            waddstr(lookup, "\n");
                        }
                    }
                    if (diff_lower && (values = dict_mgmt_lookup(dict_manager, lookup_buf, tbl_len)) != NULL) {
                        tree_head_iter(values, v, i, total) {
                            added += 1;
                            waddnstr(lookup, v.value, v.value_len);
                            waddstr(lookup, "\n");
                        }
                    }
                    if (added == 0) {
                        waddstr(lookup, "No entries found :(");
                    }
                    top_panel(lookup_pan);
                    wrefresh(lookup);
                } else {
                    stats.stroke_count -= 1;
                    top_panel(pt_pan);
                    wrefresh(pt);
                }
                update_panels();
                continue;
            }
            if (lookup_visible) {
                top_panel(pt_pan);
                wrefresh(pt);
                lookup_visible = false;
                update_panels();
            }
            status = input_test(&state, &stats, main, c);
            if (status == FINISHED) {
                wclear(main);
                struct timespec now;
                clock_gettime(CLOCK_MONOTONIC, &now);
                int time_diff = now.tv_sec - stats.test_start.tv_sec;
                wprintw(main, "Yay! Nice job buster! Fishished with %.1f WPM (%.1f 5char wpm) and %.1f SPM (%d strokes, %d undo %.1f%%). Total seconds: %d", (double)(stats.word_count * 60) / (double)time_diff, (double)((state.textblock_len / 5) * 60) / (double)time_diff, (double)(stats.stroke_count * 60) / (double)time_diff, stats.stroke_count, stats.undo_count, (double)(stats.undo_count * 100) / stats.stroke_count, time_diff);

                timerfd_time.it_interval.tv_sec = 0;
                timerfd_time.it_interval.tv_nsec = 0;
                timerfd_time.it_value.tv_sec = 0;
                timerfd_time.it_value.tv_nsec = 0;
                timerfd_settime(stats_updater_fd, 0x0, &timerfd_time, NULL);
            } else if (status == RUNNING && stats.test_start.tv_sec == 0 && stats.test_start.tv_nsec == 0) {
                clock_gettime(CLOCK_MONOTONIC, &stats.test_start);
            }

            if (status == RUNNING) {
                timerfd_time.it_interval.tv_sec = 1;
                timerfd_time.it_interval.tv_nsec = 0;
                timerfd_time.it_value.tv_sec = 1;
                timerfd_time.it_value.tv_nsec = 0;
                timerfd_settime(stats_updater_fd, 0x0, &timerfd_time, NULL);
            }
        } else if (ev.data.fd == inotify_fd) {
            read(inotify_fd, &in_ev, sizeof(struct inotify_event));
            if (in_ev.len > 0)
                read(inotify_fd, scrap, in_ev.len);

            if (in_ev.wd == stroke_log_wd) {
                memset(buf, 0, sizeof(buf));
                fstat(stroke_log, &fs);
                read(stroke_log, buf, fs.st_size - stroke_log_size);
                char *stroke_start = strstr(buf, stroke_canary);
                uint32_t live_bm = 0x00000000;
                if (stroke_start != NULL) {
                    stats.stroke_count += 1;
                    stroke_start += sizeof(stroke_canary) - 1;
                    char stroke[sizeof(steno_order)];
                    memset(stroke, ' ', sizeof(stroke) - 1);
                    int i = 0;
                    int j = 0;
                    while (i < sizeof(steno_order) - 1 && *(stroke_start + j) != ' ') {
                        if (*(stroke_start + j) == '-' && i < 9) {
                            i = 9;
                            j += 1;
                        }
                        if (steno_order[i] == *(stroke_start + j)) {
                            stroke[i] = steno_order[i];
                            live_bm |= (0x80000000 >> i);
                            j += 1;
                        }
                        i += 1;
                    }
                    waddnstr(pt, stroke, sizeof(stroke) - 1);
                    if (!lookup_visible) {
                        wrefresh(pt);
                    }
                    render_kb(live, live_bm);
                    wrefresh(live);
                    if (live_bm == 0x00200000) {
                        stats.undo_count += 1;
                    }
                }
            } else if (in_ev.wd == clippy_wd) {
                memset(buf, 0, sizeof(buf));
                fstat(clippy, &fs);
                int buflen = read(clippy, buf, fs.st_size - clippy_size);
                int i = 0;
                int esc_start = 0;
                bool esc_live = false;
                while (i < buflen && buf[i] != 0 && buf[i] != '\n') {
                    if (buf[i] == 033) {
                        esc_start = i;
                        esc_live = true;
                        i += 1;
                    } else if(buf[i] == 'm' && esc_live) {
                        i += 1;
                        memcpy(buf + esc_start, buf + i, sizeof(buf) - i);
                        i = esc_start;
                        esc_live = false;
                    } else {
                        i += 1;
                    }
                }
                if (!first_clippy)
                    waddch(clippywin, '\n');
                first_clippy = false;
                waddnstr(clippywin, buf, i);
                wrefresh(clippywin);
            } else {
                dict_mgmt_inotify(dict_manager, inotify_fd, in_ev.wd);
            }
            wrefresh(main); // Reset cursor back where it should be :]
        } else if (ev.data.fd == stats_updater_fd) {
            read(stats_updater_fd, scrap, 8);
        }

        if (render_wpm_string(&stats, wpm)) {
            wnoutrefresh(wpm);
            wnoutrefresh(main);
            doupdate();
        }
    }

    finish(0);               /* we're done */
}

static void finish(int sig)
{
    endwin();
    exit(0);
}
