#include <assert.h>

#include <algorithm>

#include "sudoku.h"

static int arity(int cell) {
    bool occupied[10] = {false};
    for (int i = 0; i < NEIGHBOR; ++i) {
        int neighbor = neighbors[cell][i];
        occupied[g_board[neighbor]] = true;
    }
    return std::count(occupied + 1, occupied + 10, false);
}

static void find_min_arity(int space) {
    int cell = g_spaces[space];
    int min_space = space;
    int min_arity = arity(cell);

    for (int sp = space + 1; sp < g_nspaces && min_arity > 1; ++sp) {
        int cur_arity = arity(g_spaces[sp]);
        if (cur_arity < min_arity) {
            min_arity = cur_arity;
            min_space = sp;
        }
    }

    if (space != min_space) {
        std::swap(g_spaces[min_space], g_spaces[space]);
    }
}

bool solve_sudoku_min_arity(int which_space) {
    if (which_space >= g_nspaces) {
        return true;
    }

    find_min_arity(which_space);
    int cell = g_spaces[which_space];

    for (int guess = 1; guess <= NUM; ++guess) {
        if (available(guess, cell)) {
            // hold
            assert(g_board[cell] == 0);
            g_board[cell] = guess;

            // try
            if (solve_sudoku_min_arity(which_space + 1)) {
                return true;
            }

            // unhold
            assert(g_board[cell] == guess);
            g_board[cell] = 0;
        }
    }
    return false;
}
