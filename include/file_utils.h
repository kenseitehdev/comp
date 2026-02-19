#ifndef FILE_UTILS_H
#define FILE_UTILS_H

/* Represents file content as an array of lines (without newlines). */
typedef struct {
    char **lines;
    int    count;
} FileLines;

/* Read a file into a FileLines struct. Returns NULL on error.
   Caller must free with file_lines_free(). */
FileLines *file_lines_read(const char *path);

/* Free a FileLines struct. */
void file_lines_free(FileLines *fl);

#endif /* FILE_UTILS_H */