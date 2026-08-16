#include <assert.h>
#include <strings.h>

#include <algorithm>

#include "sudoku.h"

static bool g_occupied[N][NUM + 1];
static int g_arity[N];

static void find_min_arity(int space) {
    int cell = g_spaces[space];
    int min_space = space;
    int min_arity = g_arity[cell];

    for (int sp = space + 1; sp < g_nspaces && min_arity > 1; ++sp) {
        int cur_arity = g_arity[g_spaces[sp]];
        if (cur_arity < min_arity) {
            min_arity = cur_arity;
            min_space = sp;
        }
    }

    if (space != min_space) {
        std::swap(g_spaces[min_space], g_spaces[space]);
    }
}

void init_cache() {
    bzero(g_occupied, sizeof(g_occupied));
    std::fill(g_arity, g_arity + N, NUM);
    for (int cell = 0; cell < N; ++cell) {
        g_occupied[cell][0] = true;
        int val = g_board[cell];
        if (val > 0) {
            g_occupied[cell][val] = true;
            for (int n = 0; n < NEIGHBOR; ++n) {
                int neighbor = neighbors[cell][n];
                if (!g_occupied[neighbor][val]) {
                    g_occupied[neighbor][val] = true;
                    --g_arity[neighbor];
                }
            }
        }
    }
}

bool solve_sudoku_min_arity_cache(int which_space) {
    if (which_space >= g_nspaces) {
        return true;
    }

    find_min_arity(which_space);
    int cell = g_spaces[which_space];

    for (int guess = 1; guess <= NUM; ++guess) {
        if (!g_occupied[cell][guess]) {
            // hold
            assert(g_board[cell] == 0);
            g_board[cell] = guess;
            g_occupied[cell][guess] = true;

            // remember changes
            int modified[NEIGHBOR];
            int nmodified = 0;
            for (int n = 0; n < NEIGHBOR; ++n) {
                int neighbor = neighbors[cell][n];
                if (!g_occupied[neighbor][guess]) {
                    g_occupied[neighbor][guess] = true;
                    --g_arity[neighbor];
                    modified[nmodified++] = neighbor;
                }
            }

            // try
            if (solve_sudoku_min_arity_cache(which_space + 1)) {
                return true;
            }

            // unhold
            g_occupied[cell][guess] = false;
            assert(g_board[cell] == guess);
            g_board[cell] = 0;

            // undo changes
            for (int i = 0; i < nmodified; ++i) {
                int neighbor = modified[i];
                assert(g_occupied[neighbor][guess]);
                g_occupied[neighbor][guess] = false;
                ++g_arity[neighbor];
            }
        }
    }
    return false;
}
