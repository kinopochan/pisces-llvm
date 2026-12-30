/* file.h -- FILE の中身。fd: 0〜2 = 標準の3つ。put: 書く口 (ファイルのある機械では、ここに足す) */
struct FILE { int fd, eof, err, un; void *f; size_t (*put)(struct FILE *, const void *, size_t); unsigned char *wb; unsigned wn, app; struct FILE *next; char *del; };
