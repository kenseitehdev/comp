#ifndef MERGE_H
#define MERGE_H

/* 3-way merge: base, ours, theirs -> output.
   Returns 0 if clean, 1 if conflicts, -1 on error.
   Use "-" for output to write to stdout. */
int merge_three_way(const char *base_path,
                    const char *ours_path,
                    const char *theirs_path,
                    const char *output_path);

/* 2-way merge: no common ancestor (empty base).
   Lines unique to one side are accepted; lines that
   differ at the same position produce conflict markers.
   Returns 0 if clean, 1 if conflicts, -1 on error.
   Use "-" for output to write to stdout. */
int merge_two_way(const char *ours_path,
                  const char *theirs_path,
                  const char *output_path);

#endif /* MERGE_H */