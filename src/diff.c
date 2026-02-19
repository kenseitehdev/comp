#include "../include/diff.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --------------------------------------------------------------------------
 * Myers diff - O(ND) algorithm
 *
 * We use the "trace" approach: collect v[] for every depth d, then backtrack
 * by replaying each depth in reverse to recover the path through the edit graph.
 * -------------------------------------------------------------------------- */

EditScript *diff_myers(const FileLines *a, const FileLines *b)
{
    int n = a->count;
    int m = b->count;

    if (n == 0 && m == 0) {
        EditScript *es = malloc(sizeof(EditScript));
        es->edits = NULL; es->count = 0;
        return es;
    }

    int max_d  = n + m;
    int offset = max_d;   /* v[k + offset] handles negative k */

    /* Collect one v[] per depth d: trace[d][k+offset] = furthest x on diag k */
    int **trace = malloc((max_d + 1) * sizeof(int *));
    int found_d = max_d;

    /* Working frontier */
    int *v = calloc(2 * max_d + 1, sizeof(int));

    for (int d = 0; d <= max_d; d++) {
        for (int k = -d; k <= d; k += 2) {
            int x;
            if (k == -d || (k != d && v[k - 1 + offset] < v[k + 1 + offset]))
                x = v[k + 1 + offset];          /* insert (move down) */
            else
                x = v[k - 1 + offset] + 1;      /* delete (move right) */

            int y = x - k;
            while (x < n && y < m && strcmp(a->lines[x], b->lines[y]) == 0)
                x++, y++;

            v[k + offset] = x;
        }

        /* Save a copy of v for this depth */
        trace[d] = malloc((2 * max_d + 1) * sizeof(int));
        memcpy(trace[d], v, (2 * max_d + 1) * sizeof(int));

        /*
         * Termination: must reach (n, m). v[k] gives x; y = x - k.
         * For n==0 or m==0, x>=n is true immediately, so we must also
         * require y>=m.
         */
        {
            int k = n - m;
            int x = v[k + offset];
            int y = x - k;
            if (x >= n && y >= m) { found_d = d; break; }
        }
    }
    free(v);

    /* ------------------------------------------------------------------
     * Backtrack
     * ------------------------------------------------------------------ */
    Edit *edits      = malloc((n + m + 1) * sizeof(Edit));
    int   edit_count = 0;

    int x = n, y = m;
    for (int d = found_d; d > 0; d--) {
        int *pv = trace[d - 1];
        int  k  = x - y;

        int prev_k;
        if (k == -d || (k != d && pv[k - 1 + offset] < pv[k + 1 + offset]))
            prev_k = k + 1; /* insertion */
        else
            prev_k = k - 1; /* deletion */

        int prev_x = pv[prev_k + offset];
        int prev_y = prev_x - prev_k;

        /* Unwind matching "snake" */
        while (x > prev_x && y > prev_y) {
            edits[edit_count++] = (Edit){ EDIT_KEEP, x - 1, y - 1 };
            x--; y--;
        }

        if (prev_k == k + 1) {
            y--;
            edits[edit_count++] = (Edit){ EDIT_INSERT, -1, y };
        } else {
            x--;
            edits[edit_count++] = (Edit){ EDIT_DELETE, x, -1 };
        }
    }

    /* Remaining path back to origin */
    while (x > 0 && y > 0) {
        edits[edit_count++] = (Edit){ EDIT_KEEP, x - 1, y - 1 };
        x--; y--;
    }
    while (x > 0) {
        x--;
        edits[edit_count++] = (Edit){ EDIT_DELETE, x, -1 };
    }
    while (y > 0) {
        y--;
        edits[edit_count++] = (Edit){ EDIT_INSERT, -1, y };
    }

    /* Reverse to get forward order */
    for (int i = 0, j = edit_count - 1; i < j; i++, j--) {
        Edit tmp = edits[i]; edits[i] = edits[j]; edits[j] = tmp;
    }

    for (int d = 0; d <= found_d; d++) free(trace[d]);
    free(trace);

    EditScript *es = malloc(sizeof(EditScript));
    es->edits = edits;
    es->count = edit_count;
    return es;
}

/* --------------------------------------------------------------------------
 * Unified diff output
 * -------------------------------------------------------------------------- */

#define CONTEXT_LINES 3

void diff_print_unified(const FileLines *a, const FileLines *b,
                        const EditScript *es,
                        const char *label_a, const char *label_b)
{
    printf("--- %s\n", label_a);
    printf("+++ %s\n", label_b);

    int i = 0;
    while (i < es->count) {
        if (es->edits[i].type == EDIT_KEEP) {
            int has_nearby = 0;
            for (int j = i; j < es->count && j < i + CONTEXT_LINES; j++) {
                if (es->edits[j].type != EDIT_KEEP) { has_nearby = 1; break; }
            }
            if (!has_nearby) { i++; continue; }
        }

        int hunk_start = i, ctx = 0;
        while (hunk_start > 0 && ctx < CONTEXT_LINES &&
               es->edits[hunk_start - 1].type == EDIT_KEEP) {
            hunk_start--; ctx++;
        }

        int hunk_end = i;
        while (hunk_end < es->count) {
            if (es->edits[hunk_end].type != EDIT_KEEP) {
                hunk_end++;
            } else {
                int j = hunk_end, trail = 0;
                while (j < es->count && es->edits[j].type == EDIT_KEEP) { j++; trail++; }
                if (j < es->count && trail <= CONTEXT_LINES * 2)
                    hunk_end = j;
                else
                    break;
            }
        }
        int ctx_after = 0;
        while (hunk_end < es->count && ctx_after < CONTEXT_LINES &&
               es->edits[hunk_end].type == EDIT_KEEP) {
            hunk_end++; ctx_after++;
        }

        int a_start = 0, a_len = 0, b_start = 0, b_len = 0;
        for (int j = hunk_start; j < hunk_end; j++) {
            Edit e = es->edits[j];
            if (e.type == EDIT_KEEP || e.type == EDIT_DELETE) {
                if (a_len == 0) a_start = e.line_a + 1;
                a_len++;
            }
            if (e.type == EDIT_KEEP || e.type == EDIT_INSERT) {
                if (b_len == 0) b_start = e.line_b + 1;
                b_len++;
            }
        }
if (a_len == 0) a_start = 0;
        if (b_len == 0) b_start = 0;

        printf("@@ -%d,%d +%d,%d @@\n", a_start, a_len, b_start, b_len);
        for (int j = hunk_start; j < hunk_end; j++) {
            Edit e = es->edits[j];
            if      (e.type == EDIT_KEEP)   printf(" %s\n", a->lines[e.line_a]);
            else if (e.type == EDIT_DELETE) printf("-%s\n", a->lines[e.line_a]);
            else                            printf("+%s\n", b->lines[e.line_b]);
        }

        i = hunk_end;
    }
}

void edit_script_free(EditScript *es)
{
    if (!es) return;
    free(es->edits);
    free(es);
}