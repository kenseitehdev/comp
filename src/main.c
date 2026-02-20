#include "../include/diff.h"
#include "../include/patch.h"
#include "../include/merge.h"
#include "../include/file_utils.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static void usage(const char *prog)
{
    fprintf(stderr,
        "Usage:\n"
        "  %s diff  <file1|dir1> <file2|dir2>\n"
        "  %s patch <file> [patchfile|-] [output|-]\n"
        "  %s patch <dir>  [patchfile|-]\n"
        "       - default patchfile: stdin\n"
        "       - default output (file): in-place\n"
        "  %s merge <base> <ours> <theirs> [output|-]\n"
        "       - args can all be files or all be directories\n"
        "       - default output: stdout (file) or <ours>-merged/ (dir)\n"
        "\n"
        "Exit codes:\n"
        "  diff:  0 same, 1 different, 2 error\n"
        "  patch: 0 ok,   1 error\n"
        "  merge: 0 clean, 1 conflicts, 2 error\n",
        prog, prog, prog, prog);
}

int main(int argc, char *argv[])
{
    if (argc < 2) { usage(argv[0]); return 2; }

    const char *cmd = argv[1];

    /* ------------------------------------------------------------------ */
    if (strcmp(cmd, "diff") == 0) {
        if (argc < 4) { usage(argv[0]); return 2; }

        int a_is_dir = path_is_dir(argv[2]);
        int b_is_dir = path_is_dir(argv[3]);

        if (a_is_dir < 0 || b_is_dir < 0) {
            fprintf(stderr, "diff: cannot stat arguments\n");
            return 2;
        }

        if (a_is_dir != b_is_dir) {
            fprintf(stderr, "diff: cannot diff a file against a directory\n");
            return 2;
        }

        if (a_is_dir) {
            int rc = diff_trees(argv[2], argv[3]);
            if (rc < 0) return 2;
            return rc ? 1 : 0;
        }

        /* Single-file diff */
        FileLines *a = file_lines_read(argv[2]);
        FileLines *b = file_lines_read(argv[3]);
        if (!a || !b) { file_lines_free(a); file_lines_free(b); return 2; }

        EditScript *es = diff_myers(a, b);
        if (!es) { file_lines_free(a); file_lines_free(b); return 2; }

        diff_print_unified(a, b, es, argv[2], argv[3]);

        int different = 0;
        for (int i = 0; i < es->count; i++)
            if (es->edits[i].type != EDIT_KEEP) { different = 1; break; }

        edit_script_free(es);
        file_lines_free(a);
        file_lines_free(b);
        return different ? 1 : 0;
    }

    /* ------------------------------------------------------------------ */
    if (strcmp(cmd, "patch") == 0) {
        if (argc < 3) { usage(argv[0]); return 1; }

        int is_dir = path_is_dir(argv[2]);

        if (is_dir == 1) {
            /* Tree patch: comp patch <dir> [patchfile|-] */
            const char *root  = argv[2];
            const char *patch = (argc >= 4) ? argv[3] : "-";
            int rc = patch_apply_tree(patch, root);
            if (rc != 0) fprintf(stderr, "patch: one or more files failed\n");
            return rc == 0 ? 0 : 1;
        }

        /* Single-file patch */
        const char *input  = argv[2];
        const char *patch  = (argc >= 4) ? argv[3] : "-";
        const char *output = (argc >= 5) ? argv[4] : input; /* default: in-place */

        int rc = patch_apply(input, patch, output);
        if (rc != 0) fprintf(stderr, "patch: failed\n");
        return rc == 0 ? 0 : 1;
    }

    /* ------------------------------------------------------------------ */
    if (strcmp(cmd, "merge") == 0) {
        if (argc < 5) { usage(argv[0]); return 2; }

        int base_is_dir = path_is_dir(argv[2]);

        if (base_is_dir == 1) {
            /* Tree merge */
            const char *base   = argv[2];
            const char *ours   = argv[3];
            const char *theirs = argv[4];
            const char *out    = (argc >= 6) ? argv[5] : NULL;

            /* Default output dir: ours-merged */
            char default_out[4096];
            if (!out) {
                snprintf(default_out, sizeof(default_out), "%s-merged", ours);
                out = default_out;
            }

            int rc = merge_trees(base, ours, theirs, out);
            if (rc == -1) { fprintf(stderr, "merge: error\n"); return 2; }
            if (rc ==  1) { fprintf(stderr, "merge: conflicts detected\n"); return 1; }
            return 0;
        }

        /* Single-file merge */
        const char *base   = argv[2];
        const char *ours   = argv[3];
        const char *theirs = argv[4];
        const char *out    = (argc >= 6) ? argv[5] : "-";

        int rc = merge_three_way(base, ours, theirs, out);
        if (rc == -1) { fprintf(stderr, "merge: error\n"); return 2; }
        if (rc ==  1) { fprintf(stderr, "merge: conflicts detected\n"); return 1; }
        return 0;
    }

    fprintf(stderr, "Unknown command: %s\n", cmd);
    usage(argv[0]);
    return 2;
}