#ifndef DISABLE_STDIO_H_
#define DISABLE_STDIO_H_
/* disable_stdio.h =============================================================

This file replaces calls to standard I/O functions with functions returning
constant values. Intended to remove these function calls and their arguments
(e.g. string literals stored in memory) from release builds via use of a compile
flag/macro to control 'stdio.h' header includes.

Note that this does not affect usage of pointers to I/O functions, as that
would need separate definitions for each function, require arguments to
be left intact, and potentially affect inline expansion.

============================================================================= */
#include <stdio.h>

#define STDIO_DEFAULT_VALUE 0

static inline void	 STDIO_RETURN_VOID(void) { return; }
static inline int	  STDIO_RETURN_INT(void) { return STDIO_DEFAULT_VALUE; }
static inline char *  STDIO_RETURN_STR(void) { return STDIO_DEFAULT_VALUE; }
static inline FILE * STDIO_RETURN_FILE(void) { return STDIO_DEFAULT_VALUE; }
static inline long	 STDIO_RETURN_LONG(void) { return STDIO_DEFAULT_VALUE; }
static inline size_t STDIO_RETURN_SIZE(void) { return STDIO_DEFAULT_VALUE; }

// Operations on files
#undef	remove
#define	remove(...)		 STDIO_RETURN_INT( )
#undef	rename
#define	rename(...)		 STDIO_RETURN_INT( )
#undef	tmpfile
#define	tmpfile(...)	STDIO_RETURN_FILE( )
#undef	tmpnam
#define	tmpnam(...)		 STDIO_RETURN_STR( )

// File access functions
#undef	fclose
#define	fclose(...)		 STDIO_RETURN_INT( )
#undef	fflush
#define	fflush(...)		 STDIO_RETURN_INT( )
#undef	fopen
#define	fopen(...)		STDIO_RETURN_FILE( )
#undef	freopen
#define	freopen(...)	STDIO_RETURN_FILE( )
#undef	setbuf
#define	setbuf(...)		STDIO_RETURN_VOID( )
#undef	setvbuf
#define	setvbuf(...)	 STDIO_RETURN_INT( )

// Formatted input/output functions
#undef	fprintf
#define	fprintf(...)	 STDIO_RETURN_INT( )
#undef	fscanf
#define	fscanf(...)		 STDIO_RETURN_INT( )
#undef	printf
#define	printf(...)		 STDIO_RETURN_INT( )
#undef	scanf
#define	scanf(...)		 STDIO_RETURN_INT( )
#undef	snprintf
#define	snprintf(...)	 STDIO_RETURN_INT( )
#undef	sprintf
#define	sprintf(...)	 STDIO_RETURN_INT( )
#undef	sscanf
#define	sscanf(...)		 STDIO_RETURN_INT( )
#undef	vfprintf
#define	vfprintf(...)	 STDIO_RETURN_INT( )
#undef	vfscanf
#define	vfscanf(...)	 STDIO_RETURN_INT( )
#undef	vprintf
#define	vprintf(...)	 STDIO_RETURN_INT( )
#undef	vscanf
#define	vscanf(...)		 STDIO_RETURN_INT( )
#undef	vsnprintf
#define	vsnprintf(...)	 STDIO_RETURN_INT( )
#undef	vsprintf
#define	vsprintf(...)	 STDIO_RETURN_INT( )
#undef	vsscanf
#define	vsscanf(...)	 STDIO_RETURN_INT( )

// Character input/output functions
#undef	fgetc
#define	fgetc(...)		 STDIO_RETURN_INT( )
#undef	fgets
#define	fgets(...)		 STDIO_RETURN_INT( )
#undef	fputc
#define	fputc(...)		 STDIO_RETURN_INT( )
#undef	fputs
#define	fputs(...)		 STDIO_RETURN_INT( )
#undef	getc
#define	getc(...)		 STDIO_RETURN_INT( )
#undef	getchar
#define	getchar(...)	 STDIO_RETURN_INT( )
#undef	gets
#define	gets(...)		 STDIO_RETURN_STR( )
#undef	putc
#define	putc(...)		 STDIO_RETURN_INT( )
#undef	putchar
#define	putchar(...)	 STDIO_RETURN_INT( )
#undef	puts
#define	puts(...)		 STDIO_RETURN_INT( )
#undef	ungetc
#define	ungetc(...)		 STDIO_RETURN_INT( )

// Direct input/output functions
#undef	fread
#define	fread(...)		STDIO_RETURN_SIZE( )
#undef	fwrite
#define	fwrite(...)		STDIO_RETURN_SIZE( )

// File positioning functions
#undef	fgetpos
#define	fgetpos(...)	 STDIO_RETURN_INT( )
#undef	fseek
#define	fseek(...)		 STDIO_RETURN_INT( )
#undef	fsetpos
#define	fsetpos(...)	 STDIO_RETURN_INT( )
#undef	ftell
#define	ftell(...)		STDIO_RETURN_LONG( )
#undef	rewind
#define	rewind(...)		STDIO_RETURN_VOID( )

// Error-handling functions
#undef	clearerr
#define	clearerr(...)	STDIO_RETURN_VOID( )
#undef	feof
#define	feof(...)		 STDIO_RETURN_INT( )
#undef	ferror
#define	ferror(...)		 STDIO_RETURN_INT( )
#undef	perror
#define	perror(...)		STDIO_RETURN_VOID( )

#endif /* #ifndef DISABLE_STDIO_H_ */
