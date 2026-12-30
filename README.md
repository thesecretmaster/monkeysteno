# monkeysteno

A TUI for practicing stenography using Monkeytype quotes! Not much more to it :)

## Installation

### Prereqs

1. Install the clang C compiler (or update the Makefile to use gcc)
2. Install wget (or download `english.json` from Monkeytype and place it in the project)
3. Install the ncurses library (you probably already have this, but if not it should be pretty easy to find in most package managers search functions)

### Running

```
$ make run
```

Simple as that!

## Usage

Once you launch the program, you will be presented with a monkeytype quote of medium to long length. Complete the quote, and you will see a results screen. To begin a new quote, simply hit your enter/newline stroke (or key).

### Lookup Tool

To look up the word under the cursor (or immediate next word), add an entry for F5 to your dictionary and use that stroke. All the outlines for that stroke will appear in the paper tape panel on the right.

## Contributing / Reporting Bugs

I'm happy to review any human contributions, especially in the following areas:

- Extended steno support
- MacOS / Windows support (I develop on Linux)
- Addition of a configuration file
- Support for window resizing
- CI + release GitHub actions workflows
- Improved test coverage
- Bug-fixes of any variety

### Tests

To run the tests, you will need to set up the `munit` git submodule and then run `make test`.

### AI

I've created this project by hand without using AI because I enjoy writing code. Do not send AI assisted contributions to this repository as I do not want to review them. If I wanted to use AI to implement a feature or fix a bug, I would do it myself :)
