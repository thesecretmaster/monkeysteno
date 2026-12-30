.PHONY : clean test runs runi run

main.o: main.c dict_mgmt.h
	clang -c -g -O3 -Wall -o $@ $<

main: main.o dict_mgmt.o prefix_tree.o json_parser.o monkeytype.o util.o
	clang -g -Wall -lm -lncursesw -lpanel -O3 -o $@ $^

main_o0: main.o dict_mgmt.o prefix_tree_o0.o json_parser_o0.o monkeytype.o util.o
	clang -g -Wall -lm -lncursesw -lpanel -o $@ $^

vg: main
	valgrind --log-file=vg.out ./$<

dict_mgmt.o: dict_mgmt.c dict_mgmt.h prefix_tree.h
	clang -c -g -O3 -Wall -o $@ $<

english.json:
	wget https://github.com/monkeytypegame/monkeytype/raw/refs/heads/master/frontend/static/quotes/english.json

serial: serial.c
	clang -g -Wall -o $@ $<

inotify: inotify.c
	clang -g -Wall -o $@ $<

monkeytype.o: monkeytype.c monkeytype.h english.json
	clang -c -g -Wall -O3 -o $@ $<

prefix_tree.o: prefix_tree.c prefix_tree.h
	clang -c -g -Wall -O3 -o $@ $<

prefix_tree_o0.o: prefix_tree.c prefix_tree.h
	clang -c -g -Wall -o $@ $<

util.o: util.c util.h
	clang -c -g -Wall -O3 -o $@ $<

json_parser.o: json_parser.c json_parser.h prefix_tree.h
	clang -c -g -Wall -O3 -o $@ $<

json_parser_o0.o: json_parser.c json_parser.h prefix_tree.h
	clang -c -g -Wall -o $@ $<

munit/munit.o: munit/munit.c munit/munit.h
	clang -c -o $@ $<

test.o: test.c json_parser.h prefix_tree.h
	clang -c -g -Wall -o $@ $<

test_exe: test.o json_parser.o prefix_tree_o0.o munit/munit.o util.o
	clang -g -lm -Wall -o $@ $^

test: test_exe
	valgrind -q --leak-check=full --suppressions=munit_suppressions.txt --errors-for-leak-kinds=all --error-exitcode=1 ./$<

runs: serial
	./$<

runi: inotify
	./$<

run: main
	./$<
