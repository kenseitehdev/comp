#ifndef PATCH_H
#define PATCH_H

/* Apply a unified diff patch to input_path, writing to output_path.
   Use "-" for patch_path to read patch from stdin.
   Use "-" for output_path to write to stdout.
   Returns 0 on success, -1 on failure. */
int patch_apply(const char *input_path,
                const char *patch_path,
                const char *output_path);

#endif /* PATCH_H */