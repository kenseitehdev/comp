#ifndef DIFF_H
#define DIFF_H

#include "file_utils.h"

typedef enum {
    EDIT_KEEP,
    EDIT_INSERT,
    EDIT_DELETE
} EditType;

typedef struct {
    EditType type;
    int      line_a; /* index into original file (-1 if INSERT) */
    int      line_b; /* index into new file      (-1 if DELETE) */
} Edit;

typedef struct {
    Edit *edits;
    int   count;
} EditScript;

/* Compute the Myers diff between two FileLines.
   Caller must free result with edit_script_free(). */
EditScript *diff_myers(const FileLines *a, const FileLines *b);

/* Print a unified diff to stdout. */
void diff_print_unified(const FileLines *a, const FileLines *b,
                        const EditScript *es,
                        const char *label_a, const char *label_b);

/* Free an EditScript. */
void edit_script_free(EditScript *es);

#endif /* DIFF_H */