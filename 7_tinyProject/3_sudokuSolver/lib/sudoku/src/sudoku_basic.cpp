#include <assert.h>
#include <stdio.h>

#include <algorithm>

#include "sudoku.h"

int g_board[N];
int g_spaces[N];
int g_nspaces;
int (*g_chess)[COL] = (int (*)[COL])g_board;

static void find_spaces() {
    g_nspaces = 0;
    for (int cell = 0; cell < N; ++cell) {
        if (g_board[cell] == 0) g_spaces[g_nspaces++] = cell;
    }
}

void input(const char in[N]) {
    for (int cell = 0; cell < N; ++cell) {
        g_board[cell] = in[cell] - '0';
        assert(0 <= g_board[cell] && g_board[cell] <= NUM);
    }
    find_spaces();
}

bool available(int guess, int cell) {
    for (int i = 0; i < NEIGHBOR; ++i) {
        int neighbor = neighbors[cell][i];
        if (g_board[neighbor] == guess) {
            return false;
        }
    }
    return true;
}

bool solve_sudoku_basic(int which_space) {
    if (which_space >= g_nspaces) {
        return true;
    }

    // find_min_arity(which_space);
    int cell = g_spaces[which_space];

    for (int guess = 1; guess <= NUM; ++guess) {
        if (available(guess, cell)) {
            // hold
            assert(g_board[cell] == 0);
            g_board[cell] = guess;

            // try
            if (solve_sudoku_basic(which_space + 1)) {
                return true;
            }

            // unhold
            assert(g_board[cell] == guess);
            g_board[cell] = 0;
        }
    }
    return false;
}
