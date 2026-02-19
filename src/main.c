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
        "  %s diff  <file1> <file2>\n"
        "  %s patch <file> [patchfile|-] [output|-]\n"
        "       - default patchfile: stdin\n"
        "       - default output: in-place (same as <file>)\n"
        "  %s merge <base> <ours> <theirs> [output|-]\n"
        "       - default output: stdout\n"
        "\n"
        "Exit codes:\n"
        "  diff:  0 same, 1 different, 2 error\n"
        "  patch: 0 ok,   1 error\n"
        "  merge: 0 clean, 1 conflicts, 2 error\n",
        prog, prog, prog);
}

int main(int argc, char *argv[])
{
    if (argc < 2) { usage(argv[0]); return 2; }

    const char *cmd = argv[1];

    /* -------------------------------------------------------------- */
    if (strcmp(cmd, "diff") == 0) {
        if (argc < 4) { usage(argv[0]); return 2; }

        FileLines *a = file_lines_read(argv[2]);
        FileLines *b = file_lines_read(argv[3]);
        if (!a || !b) return 2;

        EditScript *es = diff_myers(a, b);
        if (!es) { file_lines_free(a); file_lines_free(b); return 2; }

        diff_print_unified(a, b, es, argv[2], argv[3]);

        int different = 0;
        for (int i = 0; i < es->count; i++) {
            if (es->edits[i].type != EDIT_KEEP) { different = 1; break; }
        }

        edit_script_free(es);
        file_lines_free(a);
        file_lines_free(b);
        return different ? 1 : 0;
    }

    /* -------------------------------------------------------------- */
    if (strcmp(cmd, "patch") == 0) {
        if (argc < 3) { usage(argv[0]); return 1; }

        const char *input  = argv[2];
        const char *patch  = (argc >= 4) ? argv[3] : "-";
        const char *output = (argc >= 5) ? argv[4] : input; /* default: in-place */

        int rc = patch_apply(input, patch, output);
        if (rc != 0) fprintf(stderr, "patch: failed\n");
        return rc == 0 ? 0 : 1;
    }

    /* -------------------------------------------------------------- */
    if (strcmp(cmd, "merge") == 0) {
        if (argc < 5) { usage(argv[0]); return 2; }

        const char *base   = argv[2];
        const char *ours   = argv[3];
        const char *theirs = argv[4];
        const char *out    = (argc >= 6) ? argv[5] : "-";

        int rc = merge_three_way(base, ours, theirs, out);

        if (rc == -1) {
            fprintf(stderr, "merge: error\n");
            return 2;
        }
        if (rc == 1) {
            fprintf(stderr, "merge: conflicts detected\n");
            return 1;
        }
        return 0;
    }

    fprintf(stderr, "Unknown command: %s\n", cmd);
    usage(argv[0]);
    return 2;
}