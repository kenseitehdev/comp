#define _POSIX_C_SOURCE 200809L

#include "../include/diff.h"
#include "../include/file_utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --------------------------------------------------------------------------
 * Myers diff - O(ND) algorithm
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
    int offset = max_d;

    int **trace = malloc((max_d + 1) * sizeof(int *));
    int found_d = max_d;

    int *v = calloc(2 * max_d + 1, sizeof(int));

    for (int d = 0; d <= max_d; d++) {
        for (int k = -d; k <= d; k += 2) {
            int x;
            if (k == -d || (k != d && v[k - 1 + offset] < v[k + 1 + offset]))
                x = v[k + 1 + offset];
            else
                x = v[k - 1 + offset] + 1;

            int y = x - k;
            while (x < n && y < m && strcmp(a->lines[x], b->lines[y]) == 0)
                x++, y++;

            v[k + offset] = x;
        }

        trace[d] = malloc((2 * max_d + 1) * sizeof(int));
        memcpy(trace[d], v, (2 * max_d + 1) * sizeof(int));

        {
            int k = n - m;
            int x = v[k + offset];
            int y = x - k;
            if (x >= n && y >= m) { found_d = d; break; }
        }
    }
    free(v);

    Edit *edits      = malloc((n + m + 1) * sizeof(Edit));
    int   edit_count = 0;

    int x = n, y = m;
    for (int d = found_d; d > 0; d--) {
        int *pv = trace[d - 1];
        int  k  = x - y;

        int prev_k;
        if (k == -d || (k != d && pv[k - 1 + offset] < pv[k + 1 + offset]))
            prev_k = k + 1;
        else
            prev_k = k - 1;

        int prev_x = pv[prev_k + offset];
        int prev_y = prev_x - prev_k;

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

    while (x > 0 && y > 0) {
        edits[edit_count++] = (Edit){ EDIT_KEEP, x - 1, y - 1 };
        x--; y--;
    }
    while (x > 0) { x--; edits[edit_count++] = (Edit){ EDIT_DELETE, x, -1 }; }
    while (y > 0) { y--; edits[edit_count++] = (Edit){ EDIT_INSERT, -1, y }; }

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

void diff_print_file_header(const char *rel_path)
{
    printf("diff --comp a/%s b/%s\n", rel_path, rel_path);
}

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

/* --------------------------------------------------------------------------
 * Tree diff
 * -------------------------------------------------------------------------- */

/*
 * Diff two file paths (one or both may be NULL meaning "doesn't exist").
 * Prints the git-style header + unified diff.
 * Returns 1 if different, 0 if identical, -1 on error.
 */
static int diff_files(const char *rel,
                      const char *path_a, /* NULL = file doesn't exist on side a */
                      const char *path_b)
{
    FileLines *a = path_a ? file_lines_read(path_a) : file_lines_empty();
    FileLines *b = path_b ? file_lines_read(path_b) : file_lines_empty();

    if (!a || !b) {
        file_lines_free(a);
        file_lines_free(b);
        return -1;
    }

    EditScript *es = diff_myers(a, b);
    if (!es) {
        file_lines_free(a); file_lines_free(b);
        return -1;
    }

    int different = 0;
    for (int i = 0; i < es->count; i++) {
        if (es->edits[i].type != EDIT_KEEP) { different = 1; break; }
    }

    if (different) {
        /* git-style header */
        diff_print_file_header(rel);

        /* Labels: /dev/null for missing side, a/rel or b/rel otherwise */
        char label_a[4096], label_b[4096];
        if (!path_a)
            snprintf(label_a, sizeof(label_a), "/dev/null");
        else
            snprintf(label_a, sizeof(label_a), "a/%s", rel);

        if (!path_b)
            snprintf(label_b, sizeof(label_b), "/dev/null");
        else
            snprintf(label_b, sizeof(label_b), "b/%s", rel);

        diff_print_unified(a, b, es, label_a, label_b);
    }

    edit_script_free(es);
    file_lines_free(a);
    file_lines_free(b);
    return different;
}

int diff_trees(const char *path_a, const char *path_b)
{
    DirEntries *da = dir_walk(path_a);
    DirEntries *db = dir_walk(path_b);

    if (!da || !db) {
        dir_entries_free(da);
        dir_entries_free(db);
        return -1;
    }

    int different = 0;
    int ia = 0, ib = 0;

    /* Merge-walk the two sorted lists */
    while (ia < da->count || ib < db->count) {
        const char *rel_a = (ia < da->count) ? da->paths[ia] : NULL;
        const char *rel_b = (ib < db->count) ? db->paths[ib] : NULL;

        int cmp;
        if      (!rel_a) cmp =  1;
        else if (!rel_b) cmp = -1;
        else             cmp = strcmp(rel_a, rel_b);

        const char *rel;
        char full_a[4096], full_b[4096];
        const char *pa = NULL, *pb = NULL;

        if (cmp < 0) {
            /* Only in a — deleted */
            rel = rel_a;
            snprintf(full_a, sizeof(full_a), "%s/%s", path_a, rel);
            pa = full_a;
            ia++;
        } else if (cmp > 0) {
            /* Only in b — added */
            rel = rel_b;
            snprintf(full_b, sizeof(full_b), "%s/%s", path_b, rel);
            pb = full_b;
            ib++;
        } else {
            /* In both */
            rel = rel_a;
            snprintf(full_a, sizeof(full_a), "%s/%s", path_a, rel);
            snprintf(full_b, sizeof(full_b), "%s/%s", path_b, rel);
            pa = full_a; pb = full_b;
            ia++; ib++;
        }

        int r = diff_files(rel, pa, pb);
        if (r == -1) {
            fprintf(stderr, "comp: error diffing %s\n", rel);
            /* continue with remaining files */
        } else if (r == 1) {
            different = 1;
        }
    }

    dir_entries_free(da);
    dir_entries_free(db);
    return different;
}

void edit_script_free(EditScript *es)
{
    if (!es) return;
    free(es->edits);
    free(es);
}