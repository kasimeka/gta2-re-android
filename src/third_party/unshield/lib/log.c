#include "libunshield.h"
#include "log.h"
#include <stdarg.h>
#include <stdio.h>

void _unshield_log(int level, const char* file, int line, const char* format, ...)
{
	va_list ap;
	(void)level;

	fprintf(stderr, "[%s:%i] ", file, line);

	va_start(ap, format);
	vfprintf(stderr, format, ap);
	va_end(ap);

	fprintf(stderr, "\n");
}
