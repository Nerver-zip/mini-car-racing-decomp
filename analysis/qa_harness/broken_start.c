/* A stand-in for a release that installs but does not work. It answers
 * --build-info with the text appended to its own file and otherwise fails. */
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    static char data[1 << 20];
    if (argc < 2 || strcmp(argv[1], "--build-info") != 0) return 7;
    FILE *self = fopen(argv[0], "rb");
    if (!self) return 8;
    size_t size = fread(data, 1, sizeof data - 1, self), at = size;
    while (at > 0 && data[at - 1] != '\1') --at; /* the last mark */
    fwrite(data + at, 1, size - at, stdout);
    return 0;
}
